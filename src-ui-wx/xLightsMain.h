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

#ifdef _MSC_VER
    #include <stdlib.h>

    //#define VISUALSTUDIO_MEMORYLEAKDETECTIO
    #ifdef VISUALSTUDIO_MEMORYLEAKDETECTION
        #define _CRTDBG_MAP_ALLOC
        #include <crtdbg.h>
    #endif
#endif

#define ENABLE_SERVICES

// Every time this regenerates from code blocks you will need to remove wx/led.h

#include "settings/XLightsConfigAdapter.h"

//(*Headers(xLightsFrame)
#include <wx/aui/aui.h>
#include <wx/bmpbuttn.h>
#include <wx/button.h>
#include <wx/checkbox.h>
#include <wx/choice.h>
#include <wx/frame.h>
#include <wx/gauge.h>
#include <wx/gbsizer.h>
#include <wx/menu.h>
#include <wx/panel.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/timer.h>
//*)

#include <wx/preferences.h>
#include <wx/choicebk.h>
#include <wx/filename.h>
#include <wx/recguard.h>
#include <wx/xml/xml.h>
#include <wx/dir.h>

#include <pugixml.hpp>
#include <wx/treebase.h>
#include <wx/socket.h>
#include <wx/listctrl.h>
#include <wx/propgrid/propgrid.h>
#include <wx/propgrid/advprops.h>
#include <wx/appprogress.h>

#include <atomic>
#include <mutex>
#include <memory>
#include <unordered_map>
#include <map>
#include <optional>
#include <set>
#include <source_location>
#include <functional>
#include <list>
#include <string>
#include <vector>

#ifdef LINUX
#include <unistd.h>
#endif
//#ifdef WINDOWS
//#ifndef WIN32_LEAN_AND_MEAN
//#define WIN32_LEAN_AND_MEAN 1
//#endif
//#include <windows.h> //addeding this to the header is asking for trouble...
//#endif

#include "../common/xlBaseApp.h"
#include "controllers/ControllerConfigHash.h"
#include "controllers/ControllerReadback.h"
#include "outputs/OutputManager.h"
#include "utils/LayoutObjectId.h"
#include "render/PixelBuffer.h"
#include "render/SequenceData.h"
#include "import_export/SuperStarImporter.h"
#include "effects/EffectManager.h"
#include "effectpanels/EffectPanelManager.h"
#include "shared/utils/wxUtilities.h"
#include "models/ModelManager.h"
#include "models/ViewObjectManager.h"
#include "shared/utils/wxFilterQuery.h"
#include "shared/utils/xLightsTimer.h"
#include "JobPool.h"
#include "render/SequenceViewManager.h"
#include "color/ColorManager.h"
#include "effects/EffectPresetManager.h"
#include "render/ViewpointMgr.h"
#include "lyrics/PhonemeDictionary.h"
#include "render/SequenceFile.h"
#include "sequencer/EffectsGrid.h"
#include "render/RenderCache.h"
#include "render/EffectEditCoalescer.h"
#include "outputs/ZCPP.h"
#include "models/OutputModelManager.h"
#include "render/RenderContext.h"
#include "render/xLightsShowContext.h"
#include "render/RenderEngine.h"
#include "render/IRenderProgressSink.h"
#include "render/UICallbacks.h"
#include "models/Model.h"
#include "render/SequencePackage.h"
#include "automation/ScriptsDialog.h"
#include "app-shell/TipOfTheDayDialog.h"
#include "CommandPaletteDialog.h"
#include "diagnostics/CheckSequenceReport.h"

#include "ai/aiType.h"
#include "ai/ServiceManager.h"

class wxDebugReport;
namespace seqmedia { struct VideoConversionResult; }
namespace ShowSaveMerge { struct FileToSave; class Plan; struct SaveReport; }

class aiBase;
class BaseSerializingVisitor;
class ShowFileWatcher;
class DesktopCollab;
class DesktopAutomationConsent;
class AutomationAgentBar;
namespace ShowFileLiveMerge { class Incoming; struct LocalFile; struct Applied; }
namespace Collab { struct LayoutFiles; struct LayoutApplied; }
class CopyFormat1;
class Controller;
class ControllerCaps;
class Discovery;
class DiscoveryDelegate;
class EffectTreeDialog;
class BatchRenderProgressDialog;
class FPP;
class ConvertDialog;
class ConvertLogDialog;
class HousePreviewPanel;
struct HousePreviewExportOptions;
class SelectPanel;
class SearchPanel;
class SequenceVideoPanel;
class EffectIconPanel;
class ValueCurvesPanel;
class ColoursPanel;
class JukeboxPanel;
class FindDataPanel;
class BlendingPanel;
class ColorPanel;
class EffectsPanel;
class EffectAssist;
class LayoutGroup;
class xLightsImportChannelMapDialog;
class ViewsModelsPanel;
class PerspectivesPanel;
class TopEffectsPanel;
class MainSequencer;
class ModelPreview;
class IModelPreview;
class ZCPPOutput;
class UDControllerPort;
class Model;
class ControllerEthernet;
class HttpServer;
class HttpConnection;
class HttpRequest;
class wxTaskBarIcon;
class wxProgressDialog;
struct MediaCompatibilityIssue;

// max number of most recently used show directories on the File menu
#define MRUD_LENGTH 8
// max number of most recently used files on the File menu
#define MRUF_LENGTH 8

// notebook pages
#define LAYOUTTAB 0
#define NEWSEQUENCER 1

#define PLAY_TYPE_STOPPED 0
#define PLAY_TYPE_EFFECT 1
#define PLAY_TYPE_MODEL  2
#define PLAY_TYPE_EFFECT_PAUSED 3
#define PLAY_TYPE_MODEL_PAUSED  4

#define TEXT_ENTRY_TIMING           0
#define TEXT_ENTRY_EFFECT           1
#define TEXT_ENTRY_DIALOG           2

class RenderCommandEvent;
class SelectedEffectChangedEvent;

wxDECLARE_EVENT(EVT_ZOOM, wxCommandEvent);
wxDECLARE_EVENT(EVT_GSCROLL, wxCommandEvent);
wxDECLARE_EVENT(EVT_TIME_SELECTED, wxCommandEvent);
wxDECLARE_EVENT(EVT_MOUSE_POSITION, wxCommandEvent);
wxDECLARE_EVENT(EVT_ROW_HEADINGS_CHANGED, wxCommandEvent);
wxDECLARE_EVENT(EVT_WINDOW_RESIZED, wxCommandEvent);
wxDECLARE_EVENT(EVT_SELECTED_ROW_CHANGED, wxCommandEvent);
wxDECLARE_EVENT(EVT_EFFECT_CHANGED, wxCommandEvent);
wxDECLARE_EVENT(EVT_EFFECT_UPDATED, wxCommandEvent);
wxDECLARE_EVENT(EVT_UNSELECTED_EFFECT, wxCommandEvent);
wxDECLARE_EVENT(EVT_EFFECT_DROPPED, wxCommandEvent);
wxDECLARE_EVENT(EVT_EFFECTFILE_DROPPED, wxCommandEvent);
wxDECLARE_EVENT(EVT_PLAY_MODEL_EFFECT, wxCommandEvent);
wxDECLARE_EVENT(EVT_UPDATE_EFFECT, wxCommandEvent);
wxDECLARE_EVENT(EVT_FORCE_SEQUENCER_REFRESH, wxCommandEvent);
wxDECLARE_EVENT(EVT_LOAD_PERSPECTIVE, wxCommandEvent);
wxDECLARE_EVENT(EVT_SAVE_PERSPECTIVES, wxCommandEvent);
wxDECLARE_EVENT(EVT_PERSPECTIVES_CHANGED, wxCommandEvent);
wxDECLARE_EVENT(EVT_EXPORT_MODEL, wxCommandEvent);
wxDECLARE_EVENT(EVT_PLAY_MODEL, wxCommandEvent);
wxDECLARE_EVENT(EVT_CUT_MODEL_EFFECTS, wxCommandEvent);
wxDECLARE_EVENT(EVT_COPY_MODEL_EFFECTS, wxCommandEvent);
wxDECLARE_EVENT(EVT_COPY_MODEL_EFFECTS_TO_MODELS, wxCommandEvent);
wxDECLARE_EVENT(EVT_PASTE_MODEL_EFFECTS, wxCommandEvent);
wxDECLARE_EVENT(EVT_PASTE_MODEL_EFFECTS_WITH_SUB_LAYERS, wxCommandEvent);
wxDECLARE_EVENT(EVT_MODEL_SELECTED, wxCommandEvent);
wxDECLARE_EVENT(EVT_PLAY_SEQUENCE, wxCommandEvent);
wxDECLARE_EVENT(EVT_TOGGLE_PLAY, wxCommandEvent);
wxDECLARE_EVENT(EVT_PAUSE_SEQUENCE, wxCommandEvent);
wxDECLARE_EVENT(EVT_STOP_SEQUENCE, wxCommandEvent);
wxDECLARE_EVENT(EVT_SEQUENCE_FIRST_FRAME, wxCommandEvent);
wxDECLARE_EVENT(EVT_SEQUENCE_LAST_FRAME, wxCommandEvent);
wxDECLARE_EVENT(EVT_SEQUENCE_REWIND10, wxCommandEvent);
wxDECLARE_EVENT(EVT_SEQUENCE_FFORWARD10, wxCommandEvent);
wxDECLARE_EVENT(EVT_SEQUENCE_NEXT_TAG, wxCommandEvent);
wxDECLARE_EVENT(EVT_SEQUENCE_PRIOR_TAG, wxCommandEvent);
wxDECLARE_EVENT(EVT_SEQUENCE_SEEKTO, wxCommandEvent);
wxDECLARE_EVENT(EVT_SEQUENCE_REPLAY_SECTION, wxCommandEvent);
wxDECLARE_EVENT(EVT_SHOW_DISPLAY_ELEMENTS, wxCommandEvent);
wxDECLARE_EVENT(EVT_SHOW_SELECT_EFFECTS, wxCommandEvent);
wxDECLARE_EVENT(EVT_IMPORT_TIMING, wxCommandEvent);
wxDECLARE_EVENT(EVT_IMPORT_NOTES, wxCommandEvent);
wxDECLARE_EVENT(EVT_AI_LYRICS, wxCommandEvent);
wxDECLARE_EVENT(EVT_CONVERT_DATA_TO_EFFECTS, wxCommandEvent);
wxDECLARE_EVENT(EVT_PROMOTE_EFFECTS, wxCommandEvent);
wxDECLARE_EVENT(EVT_RGBEFFECTS_CHANGED, wxCommandEvent);
wxDECLARE_EVENT(EVT_TURNONOUTPUTTOLIGHTS, wxCommandEvent);
wxDECLARE_EVENT(EVT_PLAYJUKEBOXITEM, wxCommandEvent);
wxDECLARE_EVENT(EVT_EFFECT_PALETTE_UPDATED, wxCommandEvent);
wxDECLARE_EVENT(EVT_COLOUR_CHANGED, wxCommandEvent);
wxDECLARE_EVENT(EVT_SETEFFECTCHOICE, wxCommandEvent);
wxDECLARE_EVENT(EVT_TIPOFDAY_READY, wxCommandEvent);
wxDECLARE_EVENT(EVT_SET_EFFECT_DURATION, wxCommandEvent);

static const wxString xlights_base_name       = "xLights";
static const wxString strSupportedFileTypes = "LOR Music Sequences (*.lms)|*.lms|LOR Animation Sequences (*.las)|*.las|HLS hlsIdata Sequences(*.hlsIdata)|*.hlsIdata|Vixen Sequences (*.vix)|*.vix|Glediator Record File (*.gled)|*.gled|Lynx Conductor Sequences (*.seq)|*.seq|xLights/FPP Sequences(*.fseq)|*.fseq|xLights Imports(*.iseq)|*.iseq";
static const wxString strSequenceSaveAsFileTypes = "xLights Sequences(*.xsq)|*.xsq|Old xLights Sequences(*.xml)|*.xml";

#define PRESET_MODEL_NAME "PRESET_Matrix_XYZZY"

typedef SequenceData SeqDataType;

enum SeqPlayerStates
{
    NO_SEQ,
    STARTING_MEDIA,
    STARTING_SEQ,
    PLAYING_MEDIA,
    PLAYING_SEQ,
    STARTING_SEQ_ANIM,
    PLAYING_SEQ_ANIM,
    PAUSE_SEQ,
    PAUSE_SEQ_ANIM,
    DELAY_AFTER_PLAY,
    PLAYING_EFFECT
};

class wxDebugReportCompress;
class BufferPanel;
class LayoutPanel;
class RenderProgressInfo;

class xlAuiToolBar : public wxAuiToolBar {
public:
    xlAuiToolBar(wxWindow* parent,
        wxWindowID id = wxID_ANY,
        const wxPoint& pos = wxDefaultPosition,
        const wxSize& size = wxDefaultSize,
        long style = wxAUI_TB_DEFAULT_STYLE);
    virtual ~xlAuiToolBar() {}

    wxSize &GetAbsoluteMinSize() {return m_absoluteMinSize;}
    wxSize GetMinSize() const override {return m_absoluteMinSize;}

    // Takes all tools from index first on out of the toolbar, or puts them back as they were.
    // FindTool() does not find them in between. The pane needs its new best size after this.
    void ShowToolsFrom(size_t first, bool show);

private:
    std::vector<std::unique_ptr<wxAuiToolBarItem>> _hiddenTools;
};

class FPSEvent
{
public:
    wxDateTime when;
    int frame;

    FPSEvent(int f)
    {
        frame = f;
        when = wxDateTime::UNow();
    }
};

class SchedTreeData : public wxTreeItemData
{
protected:
    wxString eventString;

public:
    SchedTreeData(const wxString& EventData = wxT("")) {eventString = EventData;};
    wxString GetString() const {return eventString;};
};

#ifdef __WXOSX__
#define DOUBLE_BUFFER(a)
#else
#define DOUBLE_BUFFER(a) a->SetDoubleBuffered(true);
#endif

class wxAuiToolBar;
class AUIToolbarButtonWrapper {
public:
    AUIToolbarButtonWrapper(wxAuiToolBar *tb, int i) : toolbar(tb), id(i) {}

    bool IsChecked();
    void SetValue(bool b);
    void Enable(bool b);
    void SetBitmap(const wxBitmapBundle &bmp);
private:
    wxAuiToolBar *toolbar = nullptr;
    int id;
};

// A bool that logs every clean->dirty transition, so the log shows what turned
// the layout Save button red.
class xlUnsavedFlag {
public:
    struct Value {
        bool value;
        std::string reason;
        std::source_location loc;
        Value(bool v, std::source_location l = std::source_location::current()) :
            value(v), loc(l) {}
        Value(bool v, std::string r, std::source_location l = std::source_location::current()) :
            value(v), reason(std::move(r)), loc(l) {}
    };
    explicit xlUnsavedFlag(const char* name) :
        _name(name) {}
    xlUnsavedFlag(const xlUnsavedFlag&) = delete;
    xlUnsavedFlag& operator=(const xlUnsavedFlag&) = delete;
    xlUnsavedFlag& operator=(Value v) {
        if (v.value != _value) {
            LogChange(v);
        }
        _value = v.value;
        _reason.clear();
        _detail.clear();
        ++_generation;
        return *this;
    }
    operator bool() const { return _value; }
    // Moves on every assignment: each edit sets the flag again even when it
    // is already set, so this counts edits, not clean/dirty transitions.
    uint64_t Generation() const { return _generation; }
    // Used for the log if the next assignment dirties the flag and gives no reason of its own.
    void SetReason(const std::string& reason, const std::string& detail) {
        _reason = reason;
        _detail = detail;
    }

private:
    void LogChange(const Value& v) const;
    const char* _name;
    std::string _reason;
    std::string _detail;
    bool _value = false;
    uint64_t _generation = 0;
};

class xLightsFrame: public xlFrame, public xLightsShowContext, public UICallbacks
{
public:

    xLightsFrame(wxWindow* parent, int ab, wxWindowID id = -1, bool renderOnlyMode = false, bool unattended = false, bool checkSequenceMode = false);
    virtual ~xLightsFrame();

    static bool IsCheckSequenceOptionDisabledS(const std::string& option);
    bool IsCheckSequenceOptionDisabled(const std::string& option) const override { return IsCheckSequenceOptionDisabledS(option); }
    static void SetCheckSequenceOptionDisable(const std::string& option, bool value);

    enum PlayListIds
    {
        CHKBOX_AUDIO,
        CHKBOX_VIDEO,
        CHKBOX_XLIGHTS,
        CHKBOX_MOVIEMODE,
        UP_BUTTON,
        DOWN_BUTTON,
        INFO_BUTTON,
        PLAY_BUTTON,
        PLAY_ALL_BUTTON,
        DELAY_BUTTON,
        CREATE_SCRIPT,
        PLAYLIST_LISTBOX,
        PLAYLIST_FILES,
        PLAYLIST_ADD,
        PLAYLIST_ADD_ALL,
        PLAYLIST_DELETE,
        PLAYLIST_DELETE_ALL,
        SCRIPT_HELP,
        PLAYLIST_LOGIC,
        REMOVE_SCRIPT_BUTTON,

        PLAY_LIST_MAX
    };
    long SecondsRemaining = 0;
    long EndTimeSec = 0;
    int TxOverflowCnt = 0;
    int TxOverflowTotal = 0;
    std::mutex saveLock;
    std::atomic_bool _exiting;
    #ifdef __WXMSW__
    // windows has issues if we create it later
    TipOfTheDayDialog _tod;
    #else
    TipOfTheDayDialog* _tod = nullptr;
    #endif
    bool _fetchTips = false;       // Help > Tip of the Day needs the list even when no startup tip is due
    bool _showStartupTip = false;  // somebody launched xLights to use it, not a script
    bool _startupTipReady = false; // the tip content has arrived and no tip has been shown
    int _startupTipRetries = 0;
    wxTimer _startupTipTimer;
    wxTimer _postStartupTimer;
    bool _unattended = false;      // nobody is there to answer a startup prompt

    PhonemeDictionary dictionary;
    std::vector<std::string> GetPhonemeDictionaryDirs() const;
    void OnActivateApp(wxActivateEvent& event);
    // Languages the breakdown menus can offer besides English.
    std::vector<LyricLanguage> GetLyricLanguages();
    void LoadPhonemeDictionaries(bool interactive = true, const std::string& language = LYRIC_LANGUAGE_ENGLISH);

    bool IsExiting() const { return _exiting; }
    void SetEffectControls(const std::string &modelName, const std::string &name,
                           const SettingsMap &settings, const SettingsMap &palette,
                           int startTimeMs, int endTimeMs, bool setDefaults);
    void SetEffectControls(const SettingsMap &settings);
    bool ApplySetting(wxString name, const wxString &value, int count = 0);
    void LoadPerspectivesMenu();
    void SerializePerspectives(BaseSerializingVisitor &visitor);
    void SerializeSettings(BaseSerializingVisitor &visitor);
    void SerializeModelSets(BaseSerializingVisitor &visitor);
    struct Perspective {
        std::string name;
        std::string settings;
        std::string version;
        int gridSpacing = 0;
        // As 2026.24 and older saved it, in pixels of the screen it was saved on; gridSpacing is
        // worked out from it when loading. Written back as it is while it still gives the size in use.
        int gridSpacingPixels = 0;
        int iconSize = 0;
        // Permanent layout record id (utils/LayoutObjectId.h). A new
        // perspective gets one here; a loaded one takes the file's.
        std::string objectId = LayoutObjectId::Generate();
    };

    void ReadPerspectiveViewSettings(pugi::xml_node node, Perspective& p) const;
    void CapturePerspectiveViewSettings(Perspective& p) const;
    void ApplyPerspectiveViewSettings(const Perspective& p);
    void ViewSizePreferencesChanged();

    struct PerspectiveId {
        int id = 0;
        Perspective* p = nullptr;
    };

    PerspectiveId perspectives[10];
    void OnMenuItemLoadPerspectiveSelected(wxCommandEvent& event);
	bool SaveEffectsFile(bool backup = false);
    // Writes the perspectives into the layout file and leaves the rest of the
    // file, and any other unsaved layout changes, as they are.
    // replaceable: someone else's version that the user agreed to replace.
    bool SavePerspectives(const std::string& replaceable = {});
    void SavePresetsFile(bool backup = false);
    // Saves the shared show files (layout, controllers, presets). When someone
    // else changed one on disk since it was loaded or last saved here, asks
    // Merge / Overwrite / Save Mine as a Copy / Cancel; Merge lists the
    // conflicts to decide, writes the merged files and brings memory up to
    // them. writeCopy saves this session's version of a file to the path it
    // is given (nullptr: the file's text as given). Batch, command line and
    // automation saves never prompt: they merge when nothing conflicts and
    // otherwise save nothing.
    enum class ShowFileConflict { NoConflict, Merge, Overwrite, SavedCopy, Cancel };
    // LayoutHeld: a collaboration session kept the layout and controllers
    // files from being written; the rest of the save was written.
    enum class ShowSaveResult { Saved, SavedCopy, Cancelled, Failed, LayoutHeld };
    ShowSaveResult SaveShowFiles(const std::vector<ShowSaveMerge::FileToSave>& files,
                                 const std::function<bool(const ShowSaveMerge::FileToSave&, const std::string& copyPath)>& writeCopy,
                                 wxWindow* parent = nullptr);
    ShowFileConflict AskShowFileConflict(const std::vector<std::string>& paths, bool canMerge, wxWindow* parent);
    void ApplyMergedShowFiles(const ShowSaveMerge::Plan& plan, ShowSaveMerge::SaveReport& report);
    void ReloadMergedLayoutSections(pugi::xml_node root, const std::set<std::string>& sections);
    // Brings the previews up to the layout settings just reloaded into
    // _xmlSettings (canvas size, the Default background, and the 2D/3D mode
    // when it changed). Marks nothing unsaved.
    void ApplyLayoutSettingsToPreviews(bool modeChanged);
    // Writes the controllers file through SaveShowFiles.
    bool WriteNetworksFile(wxWindow* parent = nullptr);
    bool IsNonInteractiveSave() const;
    // Shared show folders: publishes what this install is doing and shows who
    // else is editing the layout or controllers. Runs on a timer.
    void UpdatePresence();
    void ShowPresenceHint(const std::string& hint);
    // Shared show folders: brings changes someone else saved to the layout,
    // controllers or presets into the open show as soon as they land
    // (ShowFileWatch.cpp). Runs on a timer.
    void CheckShowFilesOnDisk();
    void ReviewIncomingShowChanges();
    // Before opening sequencePath: when someone else sharing the show folder
    // has it open, asks whether to open it anyway. True to go ahead.
    bool ConfirmOpenSequenceOpenElsewhere(const wxString& sequencePath);
    // At load: offers an autosave of realPath back when this install wrote it
    // (or an older version did) and it holds changes the real file lacks.
    // backupFirst runs a forced backup of the show folder before replacing the
    // real file. True when the real file was replaced.
    bool OfferAutosaveRecovery(const std::string& realPath, const std::string& backupPath,
                               const wxString& what, bool backupFirst);
    // At load, before the show files are read: offers to merge each conflicted
    // copy a sync client left of them (ShowConflictedCopies) into the file.
    void OfferConflictedCopies(const std::string& showDir);
    void SaveModelsFile();
    void MarkEffectsFileDirty(std::source_location loc = std::source_location::current());
    void MarkPresetsDirty(std::source_location loc = std::source_location::current());
    void MarkModelsAsNeedingRender();
    void CheckUnsavedChanges();
    void SetStatusText(const wxString &msg, int filename = 0) override;
    void SetStatusTextWarning(const wxString& msg);
	std::string GetChannelToControllerMapping(int32_t channel);
    void GetControllerDetailsForChannel(int32_t channel, std::string& controllername, std::string& type, std::string& protocol, std::string& description, int32_t& channeloffset, std::string &ip, std::string& u, std::string& inactive, std::string& baud, int& start_universe, int& start_universe_channel);

    enum LAYER_OPTIONS_e
    {
        EFFECT1,
        EFFECT2,
        EFF1MASK,
        EFF2MASK,
        EFF1UNMASK,
        EFF2UNMASK,
        EFFLAYERED,
        EFFAVERAGED,
        LASTLAYER
    };

    enum EFFECT_ASSIST_MODES
    {
        EFFECT_ASSIST_ALWAYS_ON,
        EFFECT_ASSIST_ALWAYS_OFF,
        EFFECT_ASSIST_TOGGLE_MODE,
        EFFECT_ASSIST_NOT_IN_PERSPECTIVE
    };

    wxString _userEmail;
    wxString _linkedControllerUpload = "None";
    wxString _aliasRenameBehavior = "Always Prompt";
    wxString _keybindingsLocation = "Show Folder";
    wxString _layoutDoubleClickAction = "Faces/States/Submodels";
    static wxString CurrentDir; //expose current folder name -DJ
    static wxString FseqDir; //expose current fseq name
    static wxString PlaybackMarker; //keep track of where we are within grid -DJ
    static wxString xlightsFilename; //expose current path name -DJ
    static SequenceFile* CurrentSeqXmlFile; // global object for currently opened XML file
    AudioManager* GetCurrentMediaManager() const override;
    AudioManager* GetPlaybackAudio() const; // Returns active alt track audio if selected, else main media
    void ReleaseAudio(AudioManager* audio); // Call before the sequence deletes audio the UI may still hold
    void WatchSequenceAudio(SequenceFile* sf);
    void ReleaseAltAudioTrack(int altIndex, bool removing);
    const std::string& GetHeaderInfo(HEADER_INFO_TYPES type) const override;
    static wxString GetFilename() { return xlightsFilename; }
    void ConversionInit();
    void ConversionError(const wxString& msg);
    void SetMediaFilename(const wxString& filename);
    // For the bottom layers, returns whether the render that follows has to clear the
    // frames first (RenderGridToSeqData's clear); false when that is already done, or in
    // canvas mode, which keeps the frames.
    bool RenderIseqData(bool bottom_layers, ConvertLogDialog* plog);
    bool IsSequenceDataValid() const
    { return _seqData.IsValidData(); }
    std::string GetPresetIconFilename(const std::string& preset) const;
    std::string GetPresetIconFilename(const std::string& preset, const std::string& dir) const;
    void CreatePresetIcons();
    void ClearSequenceData();
    void LoadAudioData(SequenceFile& xml_file);
    virtual void CreateDebugReport(xlCrashHandler* crashHandler) override;
#ifdef __WXMSW__
    virtual WXLRESULT MSWWindowProc(WXUINT message, WXWPARAM wParam, WXLPARAM lParam) override;
#endif
    virtual std::string GetCurrentDir() const override { return CurrentDir.ToStdString(); }
    wxString GetThreadStatusReport();
    void PushTraceContext();
    void PopTraceContext();
    void AddTraceMessage(const std::string &msg);
    void ClearTraceMessages();
    // frameCount <= 0 = to the end of the sequence. Given `error`, a failure is
    // reported there instead of in a message box. `wholeLayout` ignores the
    // pane's zoom and pan, and leaves them as they are.
    bool ExportVideoPreview(wxString const& path, int desiredWidth = -1, int desiredHeight = -1,
                            int startFrame = 0, int frameCount = -1, std::string* error = nullptr,
                            bool wholeLayout = false, const HousePreviewExportOptions* options = nullptr);
    bool GrabHousePreviewFrame(int frame, double lightScale, int backgroundBrightness, std::vector<uint8_t>& rgb, int& width, int& height,
                               std::string& problem);

	void SetAudioControls();
    // Records the donor sequence into the current sequence's metadata when the
    // import dialog's opt-in is ticked. One call per import format.
    void RecordImportDonor(const xLightsImportChannelMapDialog& dlg);
    // Filled by an automation import, which must never open a dialog: warnings
    // are collected here instead of shown, unsupported imported videos are
    // converted without asking, and an import that cannot proceed sets `error`.
    struct ImportXLightsAutomation {
        seqmedia::VideoConversionResult* videos = nullptr; // required
        std::vector<std::string> warnings;
        std::string error;
    };
    // Returns false when nothing was imported.
    bool ImportXLights(const wxFileName &filename, std::string const& mapFile = std::string(), bool autoMap = false, bool importMedia = true,
        ImportXLightsAutomation* automation = nullptr);
    void ImportXLights(SequenceElements &se, const std::vector<Element *> &elements, const wxFileName &filename,
        bool modelBlendig = false, bool showModelBlending = false, bool allowAllModels = false, bool clearSrc = false);
    bool ImportXLights(SequenceElements &se, const std::vector<Element *> &elements, SequencePackage &xsqPkg,
        bool modelBlendig = false, bool showModelBlending = false, bool allowAllModels = false, bool clearSrc = false, std::string const& mapFile = std::string(), int sequenceDurationMS = 0, bool autoMap = false, bool importMedia = true,
        ImportXLightsAutomation* automation = nullptr);
    void ImportVix(const wxFileName &filename);
    void ImportHLS(const wxFileName &filename);
    void ImportLMS(const wxFileName &filename);
    void ImportLPE(const wxFileName &filename);
    void ImportS5(const wxFileName &filename);
    void ImportLSP(const wxFileName &filename);
    void ImportVsa(const wxFileName &filename);
    void ImportSuperStar(const wxFileName &filename);
    // Imports onto a model, submodel or strand (full name) without the
    // dialog. With no prompt the prefix comes from opt or the file name.
    bool ImportSuperStar(const wxFileName& filename, const std::string& modelName, SuperStar::Options opt,
                         const SuperStar::PrefixPromptCallback& prompt, std::string& err);
    // Deletes the unlocked effects on an element and drops its emptied
    // layers; returns the number of effects removed.
    int ClearElementEffects(Element* element, bool includeSubModels);
    Element* FindModelOrSubModelElement(const std::string& fullName);
    void CloneXLightsEffects(EffectLayer* target, EffectLayer* src, bool eraseExisting);
    bool CloneXLightsEffects(const std::string& target,
                             const std::string& source,
                             SequenceElements& seqEl,
                             bool eraseExisting);
    bool SaveWorking();
    void SaveWorkingLayout();
    void PlayerError(const wxString& msg);
    void AskCloseSequence();
    void SaveCurrentTab();
    void DoWork(uint32_t work, const std::string& type, BaseObject* model = nullptr, const std::string& selected = "");
    void DoASAPWork();
    void DoLayoutWork();
    bool DoAllWork();

    bool readOnlyMode = false;
    void SetReadOnlyMode(bool mode) {
    	readOnlyMode = mode;
        UpdateReadOnlyState();
	}
    bool IsReadOnlyMode() const {
		return readOnlyMode;
	}
    void UpdateReadOnlyState();

    // Collaboration-session layout lock (xLightsShowContext::SetCollaborationLock).
    void OnLayoutLockChanged() override;
    void UpdateLayoutLockState();
    // Shows the lock reason and returns true while the layout is locked.
    bool RefuseIfLayoutLocked(wxWindow* parent = nullptr);

    // Live collaboration (app-shell/Collaboration.cpp).
    DesktopCollab* GetCollab() { return _collab.get(); }
    DesktopAutomationConsent* GetAutomationConsent() { return _automationConsent.get(); }
    // Why the open sequence's settings can't be changed now; empty when they can.
    std::string SequenceSettingsFreezeReason() const;
    // Why `action` ("upload to controllers") is refused here: only the
    // session host may do it. Empty when allowed.
    std::string CollabHostOnlyReason(const std::string& action) const;
    // Shows CollabHostOnlyReason and returns true when it is not empty.
    bool RefuseIfCollabHostOnly(const std::string& action, wxWindow* parent = nullptr);
    // Before an upload: offers to save unsaved sequence changes, except for
    // scripted runs and a collaboration session's temporary copy.
    void OfferSaveBeforeUpload(wxWindow* parent);
    // Changes whenever the layout or controllers in memory may have changed.
    uint64_t LayoutGeneration() const;
    // A layout edit is under way: a drag, a model being created, a modal
    // dialog, typing not yet committed in a property grid.
    bool LayoutEditInProgress();
    // Brings memory from `current` to `target` (collaboration session
    // layout commit). False when it can't be done now (try again later).
    bool ApplySessionLayout(const Collab::LayoutFiles& current, const Collab::LayoutFiles& target, Collab::LayoutApplied& out);
    // Automation layout edits (SeqAutomationLayout): the same apply as a
    // collaboration commit, but as this user's own edit (marked unsaved, so a
    // live-layout session proposes it), and why the layout can't be changed now.
    bool ApplyAutomationLayout(const Collab::LayoutFiles& current, const Collab::LayoutFiles& target, std::string& why);
    std::string AutomationLayoutBusyReason();
    // Takes back an automation client's newest steps across its sessions (0: all); "" on success, else why not.
    std::string AutomationUndoClientSteps(const std::string& client, int count);
    bool SaveLayoutForAutomation(std::string& why);
    void PushAutomationLayoutUndo(const std::string& label, const Collab::LayoutFiles& before, const Collab::LayoutFiles& after);


    bool ImportLMS(pugi::xml_document &doc, const wxFileName &filename);
    bool ImportLPE(pugi::xml_document &doc, const wxFileName &filename);
    bool ImportVixen3(const wxFileName &filename);
    // mapFile / autoMap run the import without showing the mapping dialog
    bool ImportS5(pugi::xml_document &doc, const wxFileName &filename, const std::string& mapFile = std::string(),
                  bool autoMap = false, std::optional<int> timeAdjustMS = std::nullopt);

    void SuspendRender(bool suspend) { _suspendRender = suspend; }
    bool IsRenderSuspended() const { return _suspendRender; }
    void SetPlaySpeedTo(float speed);
    float GetPlaySpeed();

    //(*Handlers(xLightsFrame)
    void OnQuit(wxCommandEvent& event);
    void OnAbout(wxCommandEvent& event);
    void OnMenuOpenFolderSelected(wxCommandEvent& event);
    void OnOutputTimerTrigger(wxTimerEvent& event);
    void OnBitmapButtonTabInfoClick(wxCommandEvent& event);
    void OnCheckBoxLightOutputClick(wxCommandEvent& event);
    void OnBitmapButtonOpenSeqClick(wxCommandEvent& event);
    void OnBitmapButtonSaveSeqClick(wxCommandEvent& event);
    void OnClose(wxCloseEvent& event);
    void OnMenuItemBackupSelected(wxCommandEvent& event);
    void OnEffectsPanel1Paint(wxPaintEvent& event);
    void OnGrid1SetFocus(wxFocusEvent& event);
    void OnGrid1KillFocus(wxFocusEvent& event);
    void OntxtCtrlSparkleFreqText(wxCommandEvent& event);
    void OnPanelSequencerPaint(wxPaintEvent& event);
    void OnButtonNewSequenceClick(wxCommandEvent& event);
    void OnButtonClickSaveAs(wxCommandEvent& event);
    void OnNotebook1PageChanged1(wxAuiNotebookEvent& event);
    void ShowHideModelPreview(wxCommandEvent& event);
    void ShowHideHousePreview(wxCommandEvent& event);
    void OnAuiToolBarItemPlayButtonClick(wxCommandEvent& event);
    void OnAuiToolBarItemPauseButtonClick(wxCommandEvent& event);
    void OnAuiToolBarItemStopClick(wxCommandEvent& event);
    void OnAuiToolBarItemZoominClick(wxCommandEvent& event);
    void OnAuiToolBarItem_ZoomOutClick(wxCommandEvent& event);
    void OnMenuItemLoadEditPerspectiveSelected(wxCommandEvent& event);
    void OnMenuItemViewSavePerspectiveSelected(wxCommandEvent& event);
    void OnMenu_Settings_SequenceSelected(wxCommandEvent& event);
    void OnMenuItem_File_Open_SequenceSelected(wxCommandEvent& event);
    void OnAuiToolBarItemRenderAllClick(wxCommandEvent& event);
    void OnMenuItem_File_Close_SequenceSelected(wxCommandEvent& event);
    void OnMenuItem_File_Export_VideoSelected(wxCommandEvent& event);
    void OnMenuItem_File_NewXLightsInstance(wxCommandEvent& event);
    void OnAuiToolBarFirstFrameClick(wxCommandEvent& event);
    void OnAuiToolBarLastFrameClick(wxCommandEvent& event);
    void OnAuiToolBarItemReplaySectionClick(wxCommandEvent& event);
    void ShowHideEffectSettingsWindow(wxCommandEvent& event);
    void ShowHideColorWindow(wxCommandEvent& event);
    void ShowHideLayerBlendingWindow(wxCommandEvent& event);
    void ShowHideEffectDropper(wxCommandEvent& event);
    void ResetToolbarLocations(wxCommandEvent& event);
    void OnMenuItemImportEffects(wxCommandEvent& event);
    // Dispatches an import by file extension. Shared by the Import Effects file
    // picker and the "Open Original File" entry, which re-imports the donor
    // recorded in the current sequence.
    void ImportEffectsFromFile(const wxFileName& fn);
    void OnMenuItemImportFromOriginal(wxCommandEvent& event);
    void UpdateImportFromOriginalMenu();
    void SetPlaySpeed(wxCommandEvent& event);
    void OnNotebook1PageChanging(wxAuiNotebookEvent& event);
    void ShowHidePerspectivesWindow(wxCommandEvent& event);
    void ShowHideDisplayElementsWindow(wxCommandEvent& event);
    void ShowHideEffectAssistWindow(wxCommandEvent& event);
    void ShowHideEffectPresetsWindow(wxCommandEvent& event);
    void OnMenuItem_File_SaveAs_SequenceSelected(wxCommandEvent& event);
    void OnMenuDockAllSelected(wxCommandEvent& event);
    void ShowHideBufferSettingsWindow(wxCommandEvent& event);
    void ResetWindowsToDefaultPositions(wxCommandEvent& event);
    void OnActionTestMenuItemSelected(wxCommandEvent& event);
    void OnAuiToolBarItemShowHideEffects(wxCommandEvent& event);
    void OnAuiToolBarItemPasteByTimeClick(wxCommandEvent& event);
    void OnAuiToolBarItemPasteByCellClick(wxCommandEvent& event);
    void OnMenuItemConvertSelected(wxCommandEvent& event);
    void OnMenu_GenerateCustomModelSelected(wxCommandEvent& event);
    void OnPaneClose(wxAuiManagerEvent& event);
    void OnMenuItemPackageDebugFiles(wxCommandEvent& event);
    void OnTimer_AutoSaveTrigger(wxTimerEvent& event);
    void OnEffectSettingsTimerTrigger(wxTimerEvent& event);
    void OnRenderStatusTimerTrigger(wxTimerEvent& event);
    void OnMenuItemViewSaveAsPerspectiveSelected(wxCommandEvent& event);
    void OnmAltBackupMenuItemSelected(wxCommandEvent& event);
    void OnmExportModelsMenuItemSelected(wxCommandEvent& event);
    void OnMenuItem_ViewLogSelected(wxCommandEvent& event);
    void OnMenuItemCheckSequenceSelected(wxCommandEvent& event);
    void OnMenuItem_Help_ForumSelected(wxCommandEvent& event);
    void OnMenuItem_Help_DownloadSelected(wxCommandEvent& event);
    void OnMenuItem_Help_ReleaseNotesSelected(wxCommandEvent& event);
    void OnMenuItem_Help_Isue_TrackerSelected(wxCommandEvent& event);
    void OnMenuItem_Help_FacebookSelected(wxCommandEvent& event);
    void OnMenuItem_ExportEffectsSelected(wxCommandEvent& event);
    void OnMenuItem_FPP_ConnectSelected(wxCommandEvent& event);
    void OnMenuItemShiftEffectsSelected(wxCommandEvent& event);
    void OnMenuItem_PackageSequenceSelected(wxCommandEvent& event);
    void OnMenuItem_VideoTutorialsSelected(wxCommandEvent& event);
    void OnMenuItem_DonateSelected(wxCommandEvent& event);
    void OnAC_OnClick(wxCommandEvent& event);
    void OnAC_OffClick(wxCommandEvent& event);
    void OnAC_DisableClick(wxCommandEvent& event);
    void OnACToolbarDropdown(wxAuiToolBarEvent& event);
    void OnAC_ShimmerClick(wxCommandEvent& event);
    void OnAC_TwinkleClick(wxCommandEvent& event);
    void OnAC_BackgroundClick(wxCommandEvent& event);
    void OnAC_ForegroundClick(wxCommandEvent& event);
    void OnAC_CascadeClick(wxCommandEvent& event);
    void OnAC_FillClick(wxCommandEvent& event);
    void OnAC_RampUpDownClick(wxCommandEvent& event);
    void OnAC_RampDownClick(wxCommandEvent& event);
    void OnAC_RampUpClick(wxCommandEvent& event);
    void OnAC_IntensityClick(wxCommandEvent& event);
    void OnChoiceParm1Select(wxCommandEvent& event);
    void OnChoiceParm2Select(wxCommandEvent& event);
    void OnAC_SelectClick(wxCommandEvent& event);
    void OnMenuItem_ShowACRampsSelected(wxCommandEvent& event);
    void OnMenuItem_PerspectiveAutosaveSelected(wxCommandEvent& event);
    void OnMenuItem_GenerateLyricsSelected(wxCommandEvent& event);
    void OnMenuItem_GenerateMovingHeadSongSelected(wxCommandEvent& event);
    void OnMenuItem_CrashXLightsSelected(wxCommandEvent& event);
    void OnMenuItemBatchRenderSelected(wxCommandEvent& event);
    void OnMenuItem_UpdateSelected(wxCommandEvent& event);
    void OnMenuItem_LogRenderStateSelected(wxCommandEvent& event);
    void OnMenuItem_File_Save_Selected(wxCommandEvent& event);
    void OnMenuItem_PurgeVendorCacheSelected(wxCommandEvent& event);
    void OnMenuItem_LoudVolSelected(wxCommandEvent& event);
    void OnMenuItem_MedVolSelected(wxCommandEvent& event);
    void OnMenuItem_QuietVolSelected(wxCommandEvent& event);
    void OnMenuItem_VQuietVolSelected(wxCommandEvent& event);
    void TogglePresetsPanel();
    void ShowPresetsPanel();
    uint64_t BadDriveAccess(const std::list<std::string>& files, std::list<std::pair<std::string, uint64_t>>& slow, uint64_t thresholdUS);
    void OnMenuItemSelectEffectSelected(wxCommandEvent& event);
    void OnMenuItemShowHideVideoPreview(wxCommandEvent& event);
    void OnMenuItem_DownloadSequencesSelected(wxCommandEvent& event);
    void OnMenuItem_JukeboxSelected(wxCommandEvent& event);
    void OnMenuItemShiftSelectedEffectsSelected(wxCommandEvent& event);
    void OnMenuItemUserDictSelected(wxCommandEvent& event);
    void OnMenuItem_PurgeRenderCacheSelected(wxCommandEvent& event);
    void OnMenuItem_ShowKeyBindingsSelected(wxCommandEvent& event);
    void OnChar(wxKeyEvent& event);
    void OnMenuItem_ZoomSelected(wxCommandEvent& event);
    void OnMenuItem_CleanupFileLocationsSelected(wxCommandEvent& event);
    void OnMenuItem_Generate2DPathSelected(wxCommandEvent& event);
    void OnMenuItem_GenerateAIImage(wxCommandEvent& event);
    void OnMenuItem_PrepareAudioSelected(wxCommandEvent& event);
    void OnMenuItem_UserManualSelected(wxCommandEvent& event);
    void OnMenuItem_ValueCurvesSelected(wxCommandEvent& event);
    void OnMenuItem_ColourDropperSelected(wxCommandEvent& event);
    void OnMenuItemHinksPixExportSelected(wxCommandEvent& event);
    void OnMenuItemPreferencesSelected(wxCommandEvent& event);
    void ShowPreferencesDialog(const wxString& initialPage = wxEmptyString);
    void OnEffectsToolBarContextMenu(wxContextMenuEvent& event);
    void OnMenuItemBulkControllerUploadSelected(wxCommandEvent& event);
    void OnMenuItem_KeyBindingsSelected(wxCommandEvent& event);
    void OnSysColourChanged(wxSysColourChangedEvent& event);
    void OnMenuItem_ExportControllerConnectionsSelected(wxCommandEvent& event);
    void OnMenuItemRunScriptSelected(wxCommandEvent& event);
    void OnMenuItem_ColorReplaceSelected(wxCommandEvent& event);
    void OnMenuItemFindDataSelected(wxCommandEvent& event);
    void OnMenuItemSearchEffectsSelected(wxCommandEvent& event);
    void OnMenuItem_SilentVolSelected(wxCommandEvent& event);
    void OnMenuItem_TODSelected(wxCommandEvent& event);
    void OnMenuItem_RemapCustomSelected(wxCommandEvent& event);
    void OnMenuItem_EffectSymbolsSelected(wxCommandEvent& event);
    void OnMenuItem_ConvertSymbolsSelected(wxCommandEvent& event);
    void OnMenuItemRestoreBackupSelected(wxCommandEvent& event);
    void OnMenuItem_SuppressDock(wxCommandEvent& event);
    void ShowHideSelectEffectsWindow(wxCommandEvent& event);
    void OnMenuItemFindShowFolderSelected(wxCommandEvent& event);
    void OnMenuItemShiftEffectsAndTimingSelected(wxCommandEvent& event);
    void OnMenuItem_GenerateAIImageSelected(wxCommandEvent& event);
    //*)
    void OnCharHook(wxKeyEvent& event);
    void OnHelp(wxHelpEvent& event);

private :

    void DoMenuAction(wxMenuEvent &evt);
	void ShowHideAllSequencerWindows(bool show);
    void SyncFloatingPanePositions();
	void ResetAllSequencerWindows();
	void SetEffectAssistWindowState(bool show);
    void UpdateEffectAssistWindow(Effect* effect, RenderableEffect* ren_effect);
    void AddDebugFilesToReport(wxDebugReport &report);
    wxTimer* _pingTimer;
    std::atomic_bool _pingRefreshPending = false;

public:

    //(*Identifiers(xLightsFrame)
    static const wxWindowID ID_AUITOOLBAR_OPENSHOW;
    static const wxWindowID ID_AUITOOLBAR_NEWSEQUENCE;
    static const wxWindowID ID_AUITOOLBAR_OPEN;
    static const wxWindowID ID_AUITOOLBAR_SAVE;
    static const wxWindowID ID_AUITOOLBAR_SAVEAS;
    static const wxWindowID ID_AUITOOLBAR_RENDERALL;
    static const wxWindowID ID_AUITOOLBAR_MAIN;
    static const wxWindowID ID_AUITOOLBAR_PLAY_NOW;
    static const wxWindowID ID_AUITOOLBAR_PAUSE;
    static const wxWindowID ID_AUITOOLBAR_STOP;
    static const wxWindowID ID_AUITOOLBAR_FIRST_FRAME;
    static const wxWindowID ID_AUITOOLBAR_LAST_FRAME;
    static const wxWindowID ID_AUITOOLBAR_REPLAY_SECTION;
    static const wxWindowID ID_CHECKBOX_LIGHT_OUTPUT;
    static const wxWindowID ID_AUITOOLBAR_PLAY;
    static const wxWindowID ID_AUITOOLBARITEM2;
    static const wxWindowID ID_AUITOOLBARITEM5;
    static const wxWindowID ID_AUITOOLBARITEM7;
    static const wxWindowID ID_AUITOOLBARITEM3;
    static const wxWindowID ID_TOGGLE_MODEL_PREVIEW;
    static const wxWindowID ID_TOGGLE_HOUSE_PREVIEW;
    static const wxWindowID ID_AUITOOLBARITEM6;
    static const wxWindowID ID_AUITOOLBARITEM8;
    static const wxWindowID ID_AUITOOLBARITEM9;
    static const wxWindowID ID_AUITOOLBARITEM10;
    static const wxWindowID ID_AUIWINDOWTOOLBAR;
    static const wxWindowID ID_PASTE_BY_TIME;
    static const wxWindowID ID_PASTE_BY_CELL;
    static const wxWindowID ID_AUITOOLBAR_EDIT;
    static const wxWindowID ID_AUITOOLBARITEM_ACDISABLED;
    static const wxWindowID ID_AUITOOLBARITEM_ACSELECT;
    static const wxWindowID ID_AUITOOLBARITEM_ACOFF;
    static const wxWindowID ID_AUITOOLBARITEM_ACON;
    static const wxWindowID ID_AUITOOLBARITEM_ACSHIMMER;
    static const wxWindowID ID_AUITOOLBARITEM_ACTWINKLE;
    static const wxWindowID ID_AUITOOLBARITEM_ACINTENSITY;
    static const wxWindowID ID_AUITOOLBARITEM_ACRAMPUP;
    static const wxWindowID ID_AUITOOLBARITEM_ACRAMPDOWN;
    static const wxWindowID ID_AUITOOLBARITEM_ACRAMPUPDOWN;
    static const wxWindowID ID_CHOICE_PARM1;
    static const wxWindowID ID_CHOICE_PARM2;
    static const wxWindowID ID_AUITOOLBARITEM_ACFILL;
    static const wxWindowID ID_AUITOOLBARITEM_ACCASCADE;
    static const wxWindowID ID_AUITOOLBARITEM_ACFOREGROUND;
    static const wxWindowID ID_AUITOOLBARITEM_ACBACKGROUND;
    static const wxWindowID ID_AUITOOLBAR_AC;
    static const wxWindowID ID_AUITOOLBARITEM14;
    static const wxWindowID ID_AUITOOLBAR_VIEW;
    static const wxWindowID ID_AUIEFFECTSTOOLBAR;
    static const wxWindowID ID_AUITOOLBAR_TOOLS;
    static const wxWindowID ID_AUITOOLBAR_TOOLS_TEST;
    static const wxWindowID ID_AUITOOLBAR_TOOLS_CHECKSEQUENCE;
    static const wxWindowID ID_AUITOOLBAR_TOOLS_PACKAGESEQUENCE;
    static const wxWindowID ID_AUITOOLBAR_TOOLS_BATCHRENDER;
    static const wxWindowID ID_AUITOOLBAR_TOOLS_FPPCONNECT;
    static const wxWindowID ID_AUITOOLBAR_TOOLS_BULKUPLOAD;
    static const wxWindowID ID_AUITOOLBAR_TOOLS_VIEWLOG;
    static const wxWindowID ID_BUTTON3;
    static const wxWindowID ID_BUTTON6;
    static const wxWindowID ID_BUTTON10;
    static const wxWindowID ID_BUTTON5;
    static const wxWindowID ID_BUTTON18;
    static const wxWindowID ID_BITMAPBUTTON1;
    static const wxWindowID ID_BITMAPBUTTON2;
    static const wxWindowID ID_PANEL2;
    static const wxWindowID ID_BUTTON1;
    static const wxWindowID ID_BUTTON2;
    static const wxWindowID ID_BUTTON7;
    static const wxWindowID ID_STATICTEXT1;
    static const wxWindowID ID_BUTTON8;
    static const wxWindowID ID_BUTTON4;
    static const wxWindowID ID_BUTTON12;
    static const wxWindowID ID_PANEL3;
    static const wxWindowID ID_PANEL_PREVIEW;
    static const wxWindowID XLIGHTS_SEQUENCER_TAB;
    static const wxWindowID ID_NOTEBOOK1;
    static const wxWindowID ID_STATICTEXT6;
    static const wxWindowID ID_GAUGE1;
    static const wxWindowID ID_PANEL5;
    static const wxWindowID ID_STATICTEXT7;
    static const wxWindowID ID_PANEL1;
    static const wxWindowID ID_NEW_SEQUENCE;
    static const wxWindowID ID_OPEN_SEQUENCE;
    static const wxWindowID ID_MENUITEM4;
    static const wxWindowID ID_MENUITEM_OPENRECENTSEQUENCE;
    static const wxWindowID IS_SAVE_SEQ;
    static const wxWindowID ID_SAVE_AS_SEQUENCE;
    static const wxWindowID ID_CLOSE_SEQ;
    static const wxWindowID ID_SEQ_SETTINGS;
    static const wxWindowID ID_MNU_KEYBINDINGS;
    static const wxWindowID ID_EXPORT_VIDEO;
    static const wxWindowID ID_MENUITEM2;
    static const wxWindowID ID_MENUITEM8;
    static const wxWindowID ID_MENUITEM_RECENTFOLDERS;
    static const wxWindowID ID_MENUITEM_FAVFOLDERS;
    static const wxWindowID ID_FILE_BACKUP;
    static const wxWindowID ID_FILE_RESTOREBACKUP;
    static const wxWindowID ID_FILE_ALTBACKUP;
    static const wxWindowID ID_SHIFT_EFFECTS_AND_TIMING;
    static const wxWindowID ID_SHIFT_EFFECTS;
    static const wxWindowID ID_MNU_SHIFT_SELECTED_EFFECTS;
    static const wxWindowID ID_MNU_COLOURREPLACE;
    static const wxWindowID ID_MENUITEM13;
    static const wxWindowID ID_MNU_CHECKSEQ;
    static const wxWindowID ID_MNU_CLEANUPFILE;
    static const wxWindowID ID_MNU_PACKAGESEQUENCE;
    static const wxWindowID ID_MNU_DOWNLOADSEQUENCES;
    static const wxWindowID ID_MENU_BATCH_RENDER;
    static const wxWindowID ID_MENU_FPP_CONNECT;
    static const wxWindowID ID_MNU_BULKUPLOAD;
    static const wxWindowID ID_MENU_HINKSPIX_EXPORT;
    static const wxWindowID ID_MENU_RUN_SCRIPT;
    static const wxWindowID ID_EXPORT_MODELS;
    static const wxWindowID ID_MNU_EXPORT_EFFECTS;
    static const wxWindowID ID_MNU_EXPORT_CONTROLLER_CONNECTIONS;
    static const wxWindowID ID_MENU_VIEW_LOG;
    static const wxWindowID ID_MENUITEM18;
    static const wxWindowID iD_MNU_VENDORCACHEPURGE;
    static const wxWindowID ID_MNU_PURGERENDERCACHE;
    static const wxWindowID ID_MNU_CRASH;
    static const wxWindowID ID_MNU_DUMPRENDERSTATE;
    static const wxWindowID ID_MENU_GENERATE2DPATH;
    static const wxWindowID ID_MENUITEM_GenerateCustomModel;
    static const wxWindowID ID_MNU_REMAPCUSTOM;
    static const wxWindowID ID_MENUITEM_GenerateAIImage;
    static const wxWindowID ID_MNU_GENERATELYRICS;
    static const wxWindowID ID_MNU_GENERATEMOVINGHEADSONG;
    static const wxWindowID ID_MENUITEM_CONVERT;
    static const wxWindowID ID_MNU_PREPAREAUDIO;
    static const wxWindowID ID_MENU_USER_DICT;
    static const wxWindowID ID_MENU_FIND_SHOW_FOLDER;
    static const wxWindowID ID_MENUITEM5;
    static const wxWindowID ID_MNU_SHOWRAMPS;
    static const wxWindowID ID_MENUITEM_TOOLBARS;
    static const wxWindowID ID_MENUITEM_SAVE_PERSPECTIVE;
    static const wxWindowID ID_MENUITEM_SAVE_AS_PERSPECTIVE;
    static const wxWindowID ID_MENUITEM_LOAD_PERSPECTIVE;
    static const wxWindowID ID_MNU_PERSPECTIVES_AUTOSAVE;
    static const wxWindowID ID_MENUITEM7;
    static const wxWindowID ID_MENUITEM_DISPLAY_ELEMENTS;
    static const wxWindowID ID_MENU_TOGGLE_MODEL_PREVIEW;
    static const wxWindowID ID_MENU_TOGGLE_HOUSE_PREVIEW;
    static const wxWindowID ID_MENUITEM14;
    static const wxWindowID ID_MENUITEM15;
    static const wxWindowID ID_MENUITEM16;
    static const wxWindowID ID_MENUITEM9;
    static const wxWindowID ID_MENUITEM17;
    static const wxWindowID ID_MNU_VALUECURVES;
    static const wxWindowID ID_MNU_COLOURDROPPER;
    static const wxWindowID ID_MENUITEM_EFFECT_ASSIST_WINDOW;
    static const wxWindowID ID_MENUITEM_EFFECT_PRESETS;
    static const wxWindowID ID_MENUITEM_SELECT_EFFECT;
    static const wxWindowID ID_MENUITEM_SEARCH_EFFECTS;
    static const wxWindowID ID_MNU_EFFECTSYMBOLS;
    static const wxWindowID ID_MNU_CONVERTSYMBOLS;
    static const wxWindowID ID_MENUITEM_VIDEOPREVIEW;
    static const wxWindowID ID_MNU_JUKEBOX;
    static const wxWindowID ID_MNU_FINDDATA;
    static const wxWindowID ID_MNU_SUPPRESSDOCK_HP;
    static const wxWindowID ID_MNU_SUPPRESSDOCK_MP;
    static const wxWindowID ID_MENUITEM3;
    static const wxWindowID ID_MENUITEM_WINDOWS_PERSPECTIVE;
    static const wxWindowID ID_MENUITEM_WINDOWS_DOCKALL;
    static const wxWindowID ID_MENUITEM11;
    static const wxWindowID ID_MENUITEM10;
    static const wxWindowID ID_PLAY_FULL;
    static const wxWindowID ID_MNU_1POINT5SPEED;
    static const wxWindowID ID_MN_2SPEED;
    static const wxWindowID ID_MNU_3SPEED;
    static const wxWindowID ID_MNU_4SPEED;
    static const wxWindowID ID_PLAY_3_4;
    static const wxWindowID ID_PLAY_1_2;
    static const wxWindowID ID_PLAY_1_4;
    static const wxWindowID ID_MNU_LOUDVOLUME;
    static const wxWindowID ID_MNU_MEDVOLUME;
    static const wxWindowID ID_MNU_QUIET;
    static const wxWindowID ID_MNU_SUPERQUIET;
    static const wxWindowID ID_MNU_SILENT;
    static const wxWindowID ID_IMPORT_EFFECTS;
    static const wxWindowID ID_IMPORT_FROM_ORIGINAL;
    static const wxWindowID ID_MNU_FIND_COMMAND;
    static const wxWindowID ID_MNU_TOD;
    static const wxWindowID ID_MNU_MANUAL;
    static const wxWindowID ID_MNU_ZOOM;
    static const wxWindowID ID_MENUITEM1;
    static const wxWindowID idMenuHelpContent;
    static const wxWindowID ID_MENU_HELP_FORMUM;
    static const wxWindowID ID_MNU_VIDEOS;
    static const wxWindowID ID_MENU_HELP_DOWNLOAD;
    static const wxWindowID ID_MNU_HELP_RELEASE_NOTES;
    static const wxWindowID ID_MENU_HELP_ISSUE;
    static const wxWindowID ID_MENU_HELP_FACEBOOK;
    static const wxWindowID ID_MNU_DONATE;
    static const wxWindowID ID_MNU_UPDATE;
    static const wxWindowID ID_TIMER_OutputTimer;
    static const wxWindowID ID_TIMER_AutoSave;
    static const wxWindowID ID_TIMER_EFFECT_SETTINGS;
    static const wxWindowID ID_TIMER_RENDERSTATUS;
    //*)

    static const long ID_PANEL_EFFECTS1;
    static const long ID_PANEL_EFFECTS;
    static const long ID_NOTEBOOK_EFFECTS;
    static const long ID_MENUITEM_REVERTTO;
    static const long ID_XFADESOCKET;
    static const long ID_XFADESERVER;

    static const long ID_PLAYER_DIALOG;
    static const long ID_DELETE_EFFECT;
    static const long ID_IGNORE_CLICK;
    static const long ID_PROTECT_EFFECT;
    static const long ID_UNPROTECT_EFFECT;
    static const long ID_RANDOM_EFFECT;
    static const long ID_COPYROW_EFFECT; //copy random effect across row -DJ
    static const long ID_CLEARROW_EFFECT; //clear all effects on this row -DJ

    //(*Declarations(xLightsFrame)
    wxAuiManager* MainAuiManager;
    wxAuiManager* m_mgr;
    wxAuiNotebook* Notebook1;
    wxChoice* ChoiceParm1;
    wxChoice* ChoiceParm2;
    wxFlexGridSizer* GaugeSizer;
    wxGauge* ProgressBar;
    wxGridBagSizer* StatusBarSizer;
    wxMenu* AudioMenu;
    wxMenu* FavoriteShowFoldersMenu;
    wxMenu* Menu1;
    wxMenu* Menu3;
    wxMenu* MenuFile;
    wxMenu* MenuItem18;
    wxMenu* MenuItem1;
    wxMenu* MenuItemPerspectives;
    wxMenu* MenuItemToolbars;
    wxMenu* MenuView;
    wxMenu* RecentSequencesMenu;
    wxMenu* RecentShowFoldersMenu;
    wxMenuBar* MenuBar;
    wxMenuItem* ActionTestMenuItem;
    wxMenuItem* MenuItem33;
    wxMenuItem* MenuItem34;
    wxMenuItem* MenuItem35;
    wxMenuItem* MenuItem36;
    wxMenuItem* MenuItem37;
    wxMenuItem* MenuItem38;
    wxMenuItem* MenuItem39;
    wxMenuItem* MenuItem3;
    wxMenuItem* MenuItem49;
    wxMenuItem* MenuItem50;
    wxMenuItem* MenuItem51;
    wxMenuItem* MenuItemBackup;
    wxMenuItem* MenuItemBulkControllerUpload;
    wxMenuItem* MenuItemCheckSequence;
    wxMenuItem* MenuItemColourDropper;
    wxMenuItem* MenuItemColours;
    wxMenuItem* MenuItemConvert;
    wxMenuItem* MenuItemDisplayElements;
    wxMenuItem* MenuItemEffectAssist;
    wxMenuItem* MenuItemEffectDropper;
    wxMenuItem* MenuItemEffectPresets;
    wxMenuItem* MenuItemEffectSettings;
    wxMenuItem* MenuItemFindData;
    wxMenuItem* MenuItemFindShowFolder;
    wxMenuItem* MenuItemHinksPixExport;
    wxMenuItem* MenuItemHousePreview;
    wxMenuItem* MenuItemJukebox;
    wxMenuItem* MenuItemLayerBlending;
    wxMenuItem* MenuItemLayerSettings;
    wxMenuItem* MenuItemLoadEditPerspective;
    wxMenuItem* MenuItemModelPreview;
    wxMenuItem* MenuItemRestoreBackup;
    wxMenuItem* MenuItemRunScript;
    wxMenuItem* MenuItemSearchEffects;
    wxMenuItem* MenuItemSelectEffect;
    wxMenuItem* MenuItemShiftEffects;
    wxMenuItem* MenuItemShiftEffectsAndTiming;
    wxMenuItem* MenuItemShiftSelectedEffects;
    wxMenuItem* MenuItemUserDict;
    wxMenuItem* MenuItemValueCurves;
    wxMenuItem* MenuItemVideoPreview;
    wxMenuItem* MenuItemViewSaveAsPerspective;
    wxMenuItem* MenuItemViewSavePerspective;
    wxMenuItem* MenuItem_CleanupFileLocations;
    wxMenuItem* MenuItem_ColorReplace;
    wxMenuItem* MenuItem_CrashXLights;
    wxMenuItem* MenuItem_Donate;
    wxMenuItem* MenuItem_DownloadSequences;
    wxMenuItem* MenuItem_ExportControllerConnections;
    wxMenuItem* MenuItem_ExportEffects;
    wxMenuItem* MenuItem_FPP_Connect;
    wxMenuItem* MenuItem_File_Close_Sequence;
    wxMenuItem* MenuItem_File_Export_Video;
    wxMenuItem* MenuItem_File_Open_Sequence;
    wxMenuItem* MenuItem_File_Save;
    wxMenuItem* MenuItem_File_SaveAs_Sequence;
    wxMenuItem* MenuItem_FindCommand;
    wxMenuItem* MenuItem_Generate2DPath;
    wxMenuItem* MenuItem_GenerateLyrics;
    wxMenuItem* MenuItem_GenerateMovingHeadSong;
    wxMenuItem* MenuItem_Help_Download;
    wxMenuItem* MenuItem_Help_Facebook;
    wxMenuItem* MenuItem_Help_Forum;
    wxMenuItem* MenuItem_Help_Isue_Tracker;
    wxMenuItem* MenuItem_Help_ReleaseNotes;
    wxMenuItem* MenuItem_ImportEffects;
    wxMenu* ImportFromOriginalMenu = nullptr;
    // Menu id -> the donor sequence that entry re-opens.
    std::map<int, std::string> _importFromOriginalDonors;
    wxMenuItem* MenuItem_KeyBindings;
    wxMenuItem* MenuItem_LogRenderState;
    wxMenuItem* MenuItem_LoudVol;
    wxMenuItem* MenuItem_MedVol;
    wxMenuItem* MenuItem_PackageSequence;
    wxMenuItem* MenuItem_PerspectiveAutosave;
    wxMenuItem* MenuItem_PrepareAudio;
    wxMenuItem* MenuItem_PurgeRenderCache;
    wxMenuItem* MenuItem_PurgeVendorCache;
    wxMenuItem* MenuItem_QuietVol;
    wxMenuItem* MenuItem_REDO;
    wxMenuItem* MenuItem_RemapCustom;
    wxMenuItem* MenuItem_EffectSymbols;
    wxMenuItem* MenuItem_ConvertSymbols;
    wxMenuItem* MenuItem_SD_HP;
    wxMenuItem* MenuItem_SD_MP;
    wxMenuItem* MenuItem_ShowACRamps;
    wxMenuItem* MenuItem_ShowKeyBindings;
    wxMenuItem* MenuItem_SilentVol;
    wxMenuItem* MenuItem_TOD;
    wxMenuItem* MenuItem_Update;
    wxMenuItem* MenuItem_UserManual;
    wxMenuItem* MenuItem_VQuietVol;
    wxMenuItem* MenuItem_VideoTutorials;
    wxMenuItem* MenuItem_ViewLog;
    wxMenuItem* MenuItem_ViewZoomIn;
    wxMenuItem* MenuItem_ViewZoomOut;
    wxMenuItem* MenuItem_Zoom;
    wxMenuItem* Menu_GenerateAIImage;
    wxMenuItem* Menu_GenerateCustomModel;
    wxMenuItem* Menu_Settings_Sequence;
    wxMenuItem* QuitMenuItem;
    wxMenuItem* mAltBackupMenuItem;
    wxMenuItem* mExportModelsMenuItem;
    wxPanel* AUIStatusBar;
    wxPanel* PanelPreview;
    wxPanel* PanelSequencer;
    wxStaticText* FileNameText;
    wxStaticText* StatusText;
    wxTimer AutoSaveTimer;
    wxTimer EffectSettingsTimer;
    wxTimer RenderStatusTimer;
    xLightsTimer OutputTimer;
    xlAuiToolBar* ACToolbar;
    xlAuiToolBar* EditToolBar;
    xlAuiToolBar* EffectsToolBar;
    xlAuiToolBar* MainToolBar;
    xlAuiToolBar* PlayToolBar;
    xlAuiToolBar* ToolsToolBar;
    xlAuiToolBar* ViewToolBar;
    xlAuiToolBar* WindowMgmtToolbar;
    //*)

    AUIToolbarButtonWrapper *CheckBoxLightOutput;
    AUIToolbarButtonWrapper *ButtonPasteByTime;
    AUIToolbarButtonWrapper *ButtonPasteByCell;

    AUIToolbarButtonWrapper *Button_ACDisabled;
    AUIToolbarButtonWrapper *Button_ACSelect;
    AUIToolbarButtonWrapper *Button_ACOn;
    AUIToolbarButtonWrapper *Button_ACOff;
    AUIToolbarButtonWrapper *Button_ACShimmer;
    AUIToolbarButtonWrapper *Button_ACTwinkle;
    AUIToolbarButtonWrapper *Button_ACIntensity;
    AUIToolbarButtonWrapper *Button_ACRampUp;
    AUIToolbarButtonWrapper *Button_ACRampDown;
    AUIToolbarButtonWrapper *Button_ACRampUpDown;
    AUIToolbarButtonWrapper *Button_ACFill;
    AUIToolbarButtonWrapper *Button_ACCascade;
    AUIToolbarButtonWrapper *Button_ACForeground;
    AUIToolbarButtonWrapper *Button_ACBackground;

    wxBitmap pauseIcon;
    wxBitmap playIcon;
    bool previewLoaded = false;
    bool previewPlaying = false;
    wxFileName networkFile;

    wxArrayString mruDirectories;  // most recently used directories
    wxMenuItem* mrud_MenuItem[MRUD_LENGTH];
    wxArrayString mruFiles;  // most recently used directories
    wxMenuItem* mruf_MenuItem[MRUF_LENGTH];
    wxMenu *revertToMenu = nullptr;
    wxMenuItem* revertToMenuItem = nullptr;

    xlUnsavedFlag UnsavedNetworkChanges{ "Network Setup" };
    unsigned int mSavedChangeCount = 0;
    unsigned int mLastAutosaveCount = 0;
    // The change count once the opening sequence was matched to the layout.
    unsigned int _matchedChangeCount = 0;
    // The change count after the last change nobody made: rows added while
    // opening, or a write that came only from selecting an effect. Only for the
    // dot on the tab: saving goes by mSavedChangeCount.
    unsigned int _selectionChangeCount = 0;
    bool _layoutMarkedUnsaved = false;
    bool _sequenceMarkedUnsaved = false;
    wxDateTime starttime;
    ModelPreview* modelPreview = nullptr;
    EffectPanelManager effectPanelManager{&effectManager};
    int effGridPrevX;
    int effGridPrevY;
    bool _backupSubfolders = true;
    bool _excludeVideosFromPackagedSequences = false;
    bool _excludeAudioFromPackagedSequences = true;
    bool _promptBatchRenderIssues = true;
    bool _disablePromptBatchRenderIssues = false;
    bool _hwVideoAccleration = true;
    int _hwVideoRenderer = 0;
    bool _showACRamps = false;
    std::vector<std::pair<wxString, wxMenuItem*>> _toolbarMenuItems;
    wxString _enableRenderCache;
    size_t _renderCacheMaximumSizeMB = 0;
    bool _playControlsOnPreview = true;
    bool _showBaseShowFolder = false;
    bool _autoShowHousePreview = false;
    bool _housePreviewKeepOnTop = false;
    bool _zoomMethodToCursor = true;
    int _navigation3DStyle = 0;
    bool _hidePresetPreview = false;
    bool _disableKeyAcceleration = false;
    bool _smallWaveform = false;
    bool _modelBlendDefaultOff = true;
    bool _lowDefinitionRender = false;
    bool _saveLowDefinitionRender = false; // saves the value of the low definition render during batch render when it may be temporarily overridden
    bool _batchRenderStarted = false;
    std::vector<std::string> _batchRenderFailures; // "file: reason" for each sequence the running batch could not open or render
    struct IncompleteBatchFile {
        std::string sequence;
        std::vector<std::string> skippedRows;
        std::string problem;
    };
    std::vector<IncompleteBatchFile> _batchRenderIncomplete; // saved with models, frames or a data layer missing
    bool _lastFullRenderIncomplete = false;
    // The frames were made anew, a whole render of them was stopped, or their fseq could not
    // be loaded, and since then none was rendered to the end or loaded.
    bool _framesIncomplete = false;
    void OnSequenceDataReinitialized() override { _framesIncomplete = true; }
    wxRecursionGuardFlag _inUpdateRenderStatus = 0;
    std::string _fseqLoadProblem; // why the fseq could not be loaded; empty once a render has replaced its frames
    // The fseq that holds this sequence's saved render: under the old name after a Save As.
    wxString _savedRenderFile;
    bool _savedRenderHasOldName = false;
    bool _savedRenderIncomplete = false; // it was written from incomplete frames, so it is not worth keeping
    bool _savedRenderLacksLayer = false; // it was written without a data layer: another one without it may replace it
    // A whole render finished and is only in the frames: starting from the saved one again,
    // as canvas mode does, loses it.
    bool _wholeRenderUnsaved = false;
    unsigned int _wholeRenders = 0; // started so far
    bool _wholeRenderPending = false; // the last of them has yet to finish and run its callback
    // Why a data layer below or above the effects is missing from the frames; empty once a render has loaded them all.
    std::string _bottomLayerProblem;
    std::string _topLayerProblem;
    std::string DataLayerProblem() const { return _bottomLayerProblem.empty() ? _topLayerProblem : _bottomLayerProblem; }
    void NoteSavedRender();
    // Incomplete frames must not replace the saved render, in canvas mode the only copy of what is drawn on.
    // Nor frames without one of their data layers, unless the saved render lacks one too.
    bool KeepSavedRender() const;
    // For a save that leaves the fseq as it was: gives a sequence saved under a new name a copy
    // of its saved render. Returns what to add to the message when that can't be done.
    std::string CarryOverSavedRender();
    // Sets _fseqProblem when nothing was written or the frames it wrote are incomplete. Shows a
    // message only when the write itself failed.
    bool WriteSavedRender();
    // Waits for the edits that are being rendered: their frames are blank until they are done.
    // Not to be called while _wholeRenderPending: that can take minutes, and its frames count as
    // incomplete until its callback has run, which this doesn't do.
    bool WaitForRenderedEdits(int maxTimeMS);
    // What render threads need done on the main thread. Runs from the event loop, or from
    // RunMainThreadCalls() where the main thread waits for renders without one.
    std::mutex _mainThreadCallsLock;
    std::vector<std::function<void()>> _mainThreadCalls;
    void RunMainThreadCalls();
    // For a canvas mode sequence with incomplete frames: loads what its effects draw on from
    // its saved render again. Returns why that failed and what to do, or nothing.
    std::string ReloadCanvas();
    void ShowProblem(const std::string& problem);
    // Why the last SaveSequence left the fseq as it was, or what the one it wrote lacks; otherwise empty.
    std::string _fseqProblem;
    bool _fseqProblemShown = false; // in a dialog, not only in the status bar
#ifdef __APPLE__
    // A render gives memory back when macOS runs short of it.
    void StartMemoryPressureMonitor();
    void StopMemoryPressureMonitor();
    void OnMemoryPressure(unsigned long level);
    void* _memoryPressureSource = nullptr; // a dispatch_source_t
#endif
    int _savesRendering = 0; // Render on Save renders that have yet to finish and write the fseq
    bool IsCanvasMode() const; // a whole render draws on the frames instead of clearing them
    SequenceFile* _openingSequence = nullptr;          // the sequence the latest OpenSequence created, for CloseHalfOpenedSequence
    wxStopWatch _batchRenderStopWatch;
    BatchRenderProgressDialog* _batchRenderDialog = nullptr;
    bool _batchRenderStopRequested = false;
    // Set by the Batch Render menu; scripted and command-line batches get no progress window.
    bool _batchRenderShowProgress = false;
    // Batch Render dialog's "Check for Missing/Relocated Files" option. Only
    // cleared for the duration of a menu-started batch; scripted and
    // command-line renders keep the default and always validate.
    bool _batchRenderValidateAssets = true;
    bool _snapToTimingMarks = true;
    bool _autoSavePerspecive = true;
    bool _renderBellEnabled = false;
    bool _pasteAsLayers = false;
    bool _ignoreVendorModelRecommendations = false;
    bool _purgeDownloadCacheOnStart = false;
    bool _enablePositionZones = true;
    bool _showZoneIndicator = false;
    int _controllerPingInterval = 0;
    int _fseqVersion;
    int _timelineZooming;
    int _playheadMode = 0;
    bool _wasMaximised = false;
    bool _suspendRender = false;
    wxArrayString _randomEffectsToUse;
    Model* _presetModel = nullptr;
    ModelManager* _presetModelManager = nullptr;
    SequenceData _presetSequenceData; // we create our own sequence data to render into
    SequenceElements _presetSequenceElements;
    bool _presetRendering = false;
    std::string _defaultSeqView;
    wxString _videoExportCodec;
    int _videoExportBitrate;

    std::unique_ptr< wxAppProgressIndicator> _appProgress;
    std::unique_ptr< wxTaskBarIcon > _taskBarIcon;

    HttpServer* _automationServer = nullptr;
    std::atomic<int> _automationRequestsInFlight{ 0 };      // requests being served; the listener isn't replaced meanwhile
    bool _automationRestartPending = false;   // a listener change arrived during one
    int _xFadePort = 0; // what the user chose, 0 is off, 1 is A, 2 is B
    int _xFadePortInUse = 0; // another one, or 0, when that could not be opened
    int _automationApproval = 0; // AutomationApproval
    bool _automationAllowNetwork = false; // listen on every interface, not just this computer

    [[nodiscard]] bool IsRenderBell() const { return _renderBellEnabled; }
    void SetRenderBell(bool b) { _renderBellEnabled = b; }
    [[nodiscard]] bool IsPasteAsLayers() const { return _pasteAsLayers; }
    void SetPasteAsLayers(bool b) { _pasteAsLayers = b; }
	[[nodiscard]] bool IsIgnoreVendorModelRecommendations() const { return _ignoreVendorModelRecommendations; }
    void StartAutomationListener();
    bool OpenAutomationListener(int xfp);
    void ShowAutomationPortProblem();
    void BeginAutomationRequest();
    void EndAutomationRequest();
    [[nodiscard]] bool ProcessHttpRequest(HttpConnection& connection, HttpRequest& request);
    [[nodiscard]] bool ProcessMCPRequest(HttpConnection& connection, HttpRequest& request);
    bool AutomationSaveSequence(const std::string& path, std::string& why);
    bool AutomationRenderAll(bool highDefinition, std::string& why);
    bool LastFullRenderIncomplete() const { return _lastFullRenderIncomplete; }
    [[nodiscard]] bool ProcessAutomation(std::vector<std::string>& paths,
                           std::map<std::string, std::string> &params,
                           const std::function<bool(const std::string &msg,
                                                    const std::string &jsonKey,
                                                    int responseCode,
                                                    bool msgIsJSON)> &sendResponse);
    [[nodiscard]] std::string ProcessxlDoAutomation(const std::string& msg);
    // The access-control-allow-origin value for a reply to the caller marked in
    // `params` (see MarkAutomationCaller), or "" for none.
    [[nodiscard]] std::string AutomationCorsOrigin(const std::map<std::string, std::string>& params, const std::string& cmd);
    [[nodiscard]] std::string FindSequence(const std::string& seq);

    void CollectUserEmail();
    void UpdateLayoutSave();
    bool HasUnsavedLayoutChanges() const { return UnsavedRgbEffectsChanges || UnsavedNetworkChanges || UnsavedPresetChanges; }
    bool HasSequenceEdits() const;
    void UpdateUnsavedMarks();
    void BuildToolbarsMenu();
    void ToggleToolbarPane(const wxString& paneName);
    void UpdateToolbarsMenu();
    bool IsACToolbarVisible() const { return MainAuiManager->GetPane("ACToolbar").IsShown(); }

    void DoBackup(bool prompt = true, bool startup = false, bool forceallfiles = false);
    void DoBackupPurge();

    // File > Git - only added to the menu bar when GitUtils reports git is
    // installed (see SetupGitMenu's own check). Operates on whatever folder
    // GitUtils::Instance() is currently pointed at (TabSetup.cpp points it
    // at CurrentDir on every show open).
    void SetupGitMenu();
    void OnGitCommit(wxCommandEvent& event);
    void OnGitPush(wxCommandEvent& event);
    void OnGitPull(wxCommandEvent& event);
    void SetBackupPurgeDays(int i);
    [[nodiscard]] int GetBackupPugeDays() const {
        return BackupPurgeDays;
    }
    void DoAltBackup(bool prompt = true);

    void SetMediaFolders(const std::list<std::string> &folders);
    void GetFSEQFolder(bool& useShow, std::string& folder);
    void SetFSEQFolder(bool useShow, const std::string& folder);
    void GetRenderCacheFolder(bool& useShow, std::string& folder);
    void SetRenderCacheFolder(bool useShow, const std::string& folder);
    void UpdateViewMenu();
    // Show/hide one AUI pane by name, then Update() + UpdateViewMenu(). Every
    // View-menu toggle goes through here so the guards live in one place - see
    // the implementation for what goes wrong without them. Pass initSequencer
    // only where the caller already did: InitSequencer() can reallocate
    // sequence data and abort a render, so it is not free to add.
    // Returns false when there was no usable pane to toggle; `nowShown` takes
    // the pane's new state when it did toggle.
    bool TogglePaneVisibility(const wxString& name, bool initSequencer = false, bool* nowShown = nullptr);

    // Same guard, for the callers that want an explicit state rather than a
    // toggle. Returns false when there was no usable pane to change.
    bool SetPaneVisibility(const wxString& name, bool show, bool initSequencer = false);

    void GetBackupFolder(bool& useShow, std::string& folder);
    void SetBackupFolder(bool useShow, const std::string& folder);
    void GetAltBackupFolder(std::string& folder);
    void SetAltBackupFolder(const std::string& folder);
    [[nodiscard]] bool BackupOnSave() const {
        return mBackupOnSave;
    }
    void SetBackupOnSave(bool b) { mBackupOnSave = b;}
    [[nodiscard]] bool BackupOnLaunch() const {
        return mBackupOnLaunch;
    }
    void SetBackupOnLaunch(bool b) { mBackupOnLaunch = b;}
    [[nodiscard]] bool BackupSubFolders() const {
        return _backupSubfolders;
    }
    void SetBackupSubFolders(bool b) { _backupSubfolders = b;}

    [[nodiscard]] bool GridNodeValues() const {
        return mGridNodeValues;
    }
    void SetGridNodeValues(bool b);

    bool GridIconBackgrounds() const { return mGridIconBackgrounds;}
    void SetGridIconBackgrounds(bool b);

    bool ShowAlternateTimingFormat() const { return mShowAlternateTimingFormat;}
    void SetShowAlternateTimingFormat(bool b);

    bool ShowGroupEffectIndicator() const { return mShowGroupEffectIndicator;}
    void SetShowGroupEffectIndicator(bool b);

    bool SmallWaveform() const { return _smallWaveform; }
    void SetSmallWaveform(bool b);

    // The step chosen in the preferences, in DIPs; the rows follow the screen scaling.
    int GridSpacing() const { return mGridSpacing; }
    void SetGridSpacing(int i);
    int GridSpacingFromPixels(int pixels) const;

    bool TimingPlayOnDClick() const { return mTimingPlayOnDClick;}
    void SetTimingPlayOnDClick(bool b);

    int ToolIconSize() const { return mIconSize; }
    void SetToolIconSize(int size);

    const std::vector<std::pair<std::string, bool>>& GetEffectsToolbarLayout() const { return _effectsToolbarLayout; }
    void SetEffectsToolbarLayout(std::vector<std::pair<std::string, bool>> layout);

    bool GetSnapToTimingMarks() const { return _snapToTimingMarks; }
    bool SnapToTimingMarks() const { return _snapToTimingMarks; }
    void SetSnapToTimingMarks(bool b);

    int XFadePort() const { return _xFadePort; }
    void SetXFadePort(int i);
    int XFadePortInUse() const { return _automationRestartPending ? _xFadePort : _xFadePortInUse; }
    int AutomationApprovalMode() const { return _automationApproval; }
    void SetAutomationApprovalMode(int mode);
    bool AutomationAllowNetwork() const { return _automationAllowNetwork; }
    void SetAutomationAllowNetwork(bool allow);

    bool E131Sync() const {return me131Sync;}
    void SetE131Sync(bool b);

    int SuppressDuplicateFrames() const;
    void SetSuppressDuplicateFrames(int i);

    bool HardwareVideoAccelerated() const { return _hwVideoAccleration; }
    void SetHardwareVideoAccelerated(bool b);

    int HardwareVideoRenderer() const { return _hwVideoRenderer; }
    void SetHardwareVideoRenderer(int type);

    bool ShadersOnBackgroundThreads() const;
    void SetShadersOnBackgroundThreads(bool b);

    bool UseGPURendering() const;
    void SetUseGPURendering(bool b);

    const wxString& UserEMAIL() const { return _userEmail; }
    void SetUserEMAIL(const wxString &e);

    const wxString& GetLinkedControllerUpload() const { return _linkedControllerUpload; }
    void SetLinkedControllerUpload(const wxString& e);
    
    std::string GetRenameModelAliasPromptBehavior() const override { return _aliasRenameBehavior.ToStdString(); }
    void SetRenameModelAliasPromptBehavior(const wxString& e);

    const wxString& GetKeybindingsLocation() const { return _keybindingsLocation; }
    void SetKeybindingsLocation(const wxString& e);

    const wxString& GetLayoutDoubleClickAction() const { return _layoutDoubleClickAction; }
    void SetLayoutDoubleClickAction(const wxString& e);

    int SaveFSEQVersion() const { return _fseqVersion; }
    void SetSaveFSEQVersion(int i) { _fseqVersion = i; }

    int GetTimelineZooming() const { return _timelineZooming; }
    void SetTimelineZooming(int choice) { _timelineZooming = choice; }

    // 0 = clicking the ruler plays from there and Space just stops,
    // 1 = clicking parks the playhead and Space returns to the playback start
    int GetPlayheadMode() const { return _playheadMode; }
    void SetPlayheadMode(int choice) { _playheadMode = choice == 1 ? 1 : 0; }
    bool IsClickToPlay() const { return _playheadMode == 0; }

    bool ExcludeVideosFromPackagedSequences() const { return _excludeVideosFromPackagedSequences;}
    void SetExcludeVideosFromPackagedSequences(bool b) {_excludeVideosFromPackagedSequences = b;}

    bool ExcludeAudioFromPackagedSequences() const { return _excludeAudioFromPackagedSequences;}
    void SetExcludeAudioFromPackagedSequences(bool b) {_excludeAudioFromPackagedSequences = b;}

    bool GetPromptBatchRenderIssues() const { return _promptBatchRenderIssues; }
    void SetPromptBatchRenderIssues(bool b) { _promptBatchRenderIssues = b; }
    void DisablePromptBatchRenderIssues()
    {
        _disablePromptBatchRenderIssues = true;
        _promptBatchRenderIssues = false;
    }

    bool GetIgnoreVendorModelRecommendations() const { return _ignoreVendorModelRecommendations; }
    void SetIgnoreVendorModelRecommendations(bool b) { _ignoreVendorModelRecommendations = b; }
    int GetControllerPingInterval() const { return _controllerPingInterval; }
    void SetControllerPingInterval(int secs) { _controllerPingInterval = secs; }
    void PurgeDownloadCache();

    bool GetPurgeDownloadCacheOnStart() const { return _purgeDownloadCacheOnStart; }
    void SetPurgeDownloadCacheOnStart(bool b) { _purgeDownloadCacheOnStart = b; }
    bool GetEnablePositionZones() const override { return _enablePositionZones; }
    void SetEnablePositionZones(bool b) { _enablePositionZones = b; }
    bool GetShowZoneIndicator() const override { return _showZoneIndicator; }
    void SetShowZoneIndicator(bool b) { _showZoneIndicator = b; }
    // "Live collaboration (beta)": shown only where a transport exists.
    bool CollaborationAvailable() const;
    bool GetCollaborationEnabled() const;
    void SetCollaborationEnabled(bool b);

    bool GetRecycleTips() const;
    void SetRecycleTips(bool b);

    bool ModelBlendDefaultOff() const { return _modelBlendDefaultOff;}
    void SetModelBlendDefaultOff(bool b) { _modelBlendDefaultOff = b;}
    void SetLowDefinitionRender(bool b);
    bool IsLowDefinitionRender() const override {
        return _lowDefinitionRender;
    }
    const wxString &EnableRenderCache() const { return _enableRenderCache; }
    void SetEnableRenderCache(const wxString &t);
    void SetRenderCacheMaximumSizeMB(size_t maxSizeMB);
    size_t RenderCacheMaximumSizeMB() const
    {
        return _renderCacheMaximumSizeMB;
    }

    bool RenderOnSave() const { return mRenderOnSave; }
    void SetRenderOnSave(bool b);
    void UpdateSaveCommands();

    bool SaveFseqOnSave() const { return mSaveFseqOnSave; }
    void SetSaveFseqOnSave(bool b);

    int AutoSaveInterval() const { return mAutoSaveInterval; }
    void SetAutoSaveInterval(int i);

    bool IsDisableKeyAcceleration() const { return _disableKeyAcceleration; }
    void SetDisableKeyAcceleration(bool b);

    wxString GetPaletteSizeString() const {
        return wxString(GetXLightsConfig()->Read("PaletteSize", "Normal"));
    }
    void SetPaletteSizeString(const wxString& size);

    bool IsSuppressFadeHints() const { return mSuppressFadeHints; }
    void SetSuppressFadeHints(bool b);

    bool IsSuppressColorWarn() const { return mSuppressColorWarn; }
    bool SuppressColorWarn() const { return mSuppressColorWarn; }
    void SetSuppressColorWarn(bool b);

    bool PlayControlsOnPreview() const { return _playControlsOnPreview;}
    void SetPlayControlsOnPreview(bool b);

    bool HidePresetPreview() const { return _hidePresetPreview;}
    void SetHidePresetPreview(bool b);

    aiBase* GetAIService(aiType::TYPE serviceType = aiType::TYPE::PROMPT);
    std::vector<aiBase*> GetAIServices(aiType::TYPE serviceType = aiType::TYPE::PROMPT);

    bool IsShowBaseShowFolder() const
    {
        return _showBaseShowFolder;
    }
    void SetShowBaseShowFolder(bool b);

    bool AutoShowHousePreview() const { return _autoShowHousePreview;}
    void SetAutoShowHousePreview(bool b);

    bool HousePreviewKeepOnTop() const { return _housePreviewKeepOnTop; }
    void SetHousePreviewKeepOnTop(bool b);
    ModelPreview* GetHousePreviewModelPreview() const;

    bool ZoomMethodToCursor() const { return _zoomMethodToCursor;}
    void SetZoomMethodToCursor(bool b);

    int Get3DNavigationStyle() const { return _navigation3DStyle; }
    void Set3DNavigationStyle(int style);

    int EffectAssistMode() const { return mEffectAssistMode;}
    void SetEffectAssistMode(int i);

    int GetModelHandleSize() const { return _modelHandleSize; }
    void SetModelHandleSize(int i);

    int GetCrosshairSize() const { return _crosshairSize; }
    void SetCrosshairSize(int i);

    const wxArrayString &RandomEffectsToUse() const { return _randomEffectsToUse;}
    void SetRandomEffectsToUse(const wxArrayString &e);

    const std::string& GetDefaultSeqView() const { return _defaultSeqView; }
    void SetDefaultSeqView(const wxString& view);
    std::vector<std::string> GetSequenceViews();

    const wxString& GetVideoExportCodec() const { return _videoExportCodec; }
    void SetVideoExportCodec(const wxString& codec);

    std::string GetMinTipLevel() const;
    void SetMinTipLevel(const wxString& level);
    void SetTipsEnabled(bool enabled);

    const int& GetVideoExportBitrate() const { return _videoExportBitrate; }
    void SetVideoExportBitrate(int bitrate);

    bool EnableOutputs(bool ignoreCheck = false);
    bool ToggleOutputs(bool ignoreCheck = false);
    bool DisableOutputs();
    void CycleOutputsIfOn();

    bool ForceEnableOutputs(bool startTimer = true, bool skipAutoUpload = false);
    bool UploadControllerForImmediateOutput(Controller* controller);
    void EnableNetworkChanges();
    void InitEffectsPanel(EffectsPanel* panel);
    void LogPerspective(const wxString& perspective) const;

    // setup
    bool inInitialize = false;

    void OnPingTimer(wxTimerEvent& event);
    void waitForPingsToComplete();
    void PingActiveControllers();
    void PingControllerAsync(Controller* controller);
    void RestartPingTimer();
    void RefreshControllerStatusColumn();
    void OnControllerPingComplete();
    void RefreshControllerStatusNow();
    bool IsControllerListVisible() const;

    // Whether controllers need uploading again (ControllerConfigHash.h). The
    // list shows the cached statuses; they are worked out again shortly after
    // layout or controller changes, while the list is on screen.
    FilterDelay _controllerUploadStatusDelay{ [this] { RefreshControllerUploadStatuses(); } };
    std::map<std::string, ControllerUploadStatus> _controllerUploadStatuses;
    void RefreshControllerUploadStatuses();
    ControllerUploadStatus CalculateControllerUploadStatus(Controller* controller);
    std::string GetControllerUploadStatusLabel(const std::string& controllerName) const;
    // ip: the address uploaded to, "" for the controller's own
    void RecordControllerUpload(const std::string& controllerName, const ControllerConfigHashes& hashes, bool input, bool output, const std::string& ip = "");

    // Controllers are also read back in the background: after an upload, and
    // every so often while the list is on screen and the lights are off.
    FilterDelay _controllerReadbackDelay{ [this] { ReadBackControllers(); } };
    std::map<std::string, ControllerReadback> _controllerReadbacks;
    ControllerReadbackWorker _controllerReadbackWorker{ [this](const ControllerReadbackWorker::Result& result) {
        CallAfter([this, result] { OnControllerReadBack(result); });
    } };
    ControllerUploadRecord LoadControllerUploadRecord(const std::string& controllerName) const;
    void SaveControllerReported(const std::string& controllerName, const ControllerReportedConfig& reported, bool input, bool output);
    wxString ControllerUploadKey(const std::string& what, const std::string& controllerName) const;
    void ReadBackControllers();
    void OnControllerReadBack(const ControllerReadbackWorker::Result& result);
    void ForgetControllerReadbacks();
    ControllerCaps* GetControllerCaps(const std::string& name);
    bool ControllerSupportsOutputUpload(Controller* controller);
    bool UploadInputToController(Controller* controller, wxString& message);
    bool UploadOutputToController(Controller* controller, wxString& message);
    // Controller uploads hold Output pointers across progress-dialog yields; ASAP work
    // (which can rebuild a controller's Outputs) is deferred while one is running.
    int _controllerUploadDepth = 0;
    struct ControllerUploadScope {
        explicit ControllerUploadScope(xLightsFrame* f);
        ~ControllerUploadScope();
        xLightsFrame* frame;
    };
    void UploadControllerInput(Controller* controller);
    void UploadControllerOutput(Controller* controller);
    void OnButtonDiscoverClick(wxCommandEvent& event);
    void OnButtonAddControllerSerialClick(wxCommandEvent& event);
    void OnButtonAddControllerEthernetClick(wxCommandEvent& event);
    void OnButtonAddControllerNullClick(wxCommandEvent& event);

    void OnMenuMRU(wxCommandEvent& event);
    // Favorites show a user-chosen name, so the path cannot be read back off the
    // menu label the way OnMenuMRU does - keep an id -> path map instead.
    void OnMenuFavoriteShowFolder(wxCommandEvent& event);
    void RebuildFavoriteShowFoldersMenu();
    // Skips the current folder, checks access and existence, and closes the
    // sequence before clearing layout undo, so a failed switch changes nothing.
    bool SwitchToShowFolder(const wxString& dir, bool permanent);
    std::map<int, wxString> _favoriteMenuPaths;
    void OnMRUSequence(wxCommandEvent& event);
    bool SetDir(const wxString& dirname, bool permanent);
    // Set only while the startup splash is up, so show-folder loading can name its phase there.
    std::function<void(const wxString&, int)> _loadStatusHook;
    // percent is how far through startup the phase begins.
    void ReportLoadStatus(const wxString& status, int percent) {
        if (_loadStatusHook) {
            _loadStatusHook(status, percent);
        }
    }
    void SetBaseShowDir(const wxString& baseShowDir);
    void UpdateFromBaseShowFolder(bool prompt);
    bool CanPromoteToBaseShowFolder() const;
    void PromoteToBaseShowFolder(const std::vector<std::string>& controllers, const std::vector<std::string>& models, const std::vector<std::string>& objects);
    void UpdateRecentFilesList(bool reload);
    void AddToMRU(const std::string& filename);
    // What PromptForShowDirectory does with a folder after its pre-check runs.
    enum class PickedFolderAction { Accept, PickAgain, Abort };
    bool PromptForShowDirectory(bool permanent, const std::string &defaultDir = "", const std::function<PickedFolderAction(const wxString&)>& preCheck = nullptr);
    bool OfferDefaultShowDirectory(bool permanent);
    bool PromptForDirectorySelection(const std::string &msg, std::string &dir);
    bool SaveNetworksFile();
    bool IsControllerUploadLinked() { return _linkedControllerUpload == "Inputs and Outputs"; }
    void NetworkChange(std::source_location loc = std::source_location::current());
    void NetworkChannelsChange();
	void PingController(Controller* e);
    void SetModelData(ControllerEthernet* controller, ModelManager* modelManager, OutputManager* outputManager, std::string showDir);
    int SetZCPPPort(Controller* c, std::list<ZCPP_packet_t*>& modelDatas, int index, UDControllerPort* port, int portNum, int virtualString, long baseStart, bool isSerial, ZCPPOutput* zcpp);
    void SetZCPPExtraConfig(std::list<ZCPP_packet_t*>& extraConfig, int portNum, int virtualStringNum, const std::string& name, ZCPPOutput* zcpp);

    void OnProgressBarDoubleClick(wxMouseEvent& event);

    void DoPostStartupCommands();

    wxArrayString ChannelNames;
    wxArrayInt ChannelColors;
    long seekPoint;

    std::string mBackgroundImage;
    int mBackgroundBrightness;
    int mBackgroundAlpha;
    bool mScaleBackgroundImage = false;
    std::string mStoredLayoutGroup;
    bool _suspendAutoSave = false;

    // UICallbacks progress dialog tracking
    std::map<UICallbacks::ProgressToken, wxProgressDialog*> _progressDialogs;
    UICallbacks::ProgressToken _nextProgressToken = 0;

    // convert
public:
    xlUnsavedFlag UnsavedRgbEffectsChanges{ "Models, Views and Perspectives" };
    xlUnsavedFlag UnsavedPresetChanges{ "Effect Presets" };
    wxTimer _presenceTimer;
    wxStaticText* _presenceHint = nullptr;
    bool _statusTextIsWarning = false;
    // Presence file I/O runs on a worker thread (the show folder can be a
    // stalled network share). The worker posts its result back only while
    // `alive`, which closing the frame clears under `lock`.
    struct PresenceWorkerLink {
        std::mutex lock;
        bool alive = true;
        std::atomic<bool> busy{ false };
    };
    std::shared_ptr<PresenceWorkerLink> _presenceLink = std::make_shared<PresenceWorkerLink>();
    wxTimer _showFileWatchTimer;
    std::unique_ptr<ShowFileWatcher> _showFileWatcher;
    // Live collaboration (app-shell/Collaboration.cpp).
    std::unique_ptr<DesktopCollab> _collab;
    std::unique_ptr<DesktopAutomationConsent> _automationConsent;
    AutomationAgentBar* _agentBar = nullptr; // owned by the sequencer window
    // Menu help texts as built, put back once a session no longer refuses
    // the item (UpdateLayoutLockState shows the refusal in their place).
    std::map<wxMenuItem*, wxString> _unlockedMenuHelp;
    std::unique_ptr<ShowFileLiveMerge::Incoming> _pendingIncoming;
    wxPanel* _showFileBanner = nullptr;
    wxStaticText* _showFileBannerText = nullptr;
    wxButton* _showFileBannerReview = nullptr;
    long long _showFileBannerHideAt = 0;
    bool _inShowFileCheck = false;
    bool _autoReloadShowFiles = true;
    void StartShowFileWatch();
    void StopShowFileWatch();
    void CreateShowFileBanner();
    void ShowShowFileBanner(const wxString& text, bool review);
    void HideShowFileBanner();
    std::vector<ShowFileLiveMerge::LocalFile> LiveShowFiles();
    // The layout and controller files as memory holds them (what a save
    // would write); either pointer may be null. Writes nothing.
    void SerializeLayoutFiles(std::string* rgbEffects, std::string* networks);
    uint64_t _layoutChanges = 0;
    void HandleIncomingShowChanges(bool review);
    void RefreshAfterIncomingShowChanges(const ShowFileLiveMerge::Applied& applied);
    bool _renderMode = false;
    int _automationDepth = 0;
    std::vector<std::string> _sequenceBusy;
    std::vector<std::function<void()>> _runWhenSequenceNotBusy;
    wxRecursionGuardFlag _inSetDir = 0;
    wxRecursionGuardFlag _inCloseSequence = 0;
    bool _checkSequenceMode = false;

    void SuspendAutoSave(bool dosuspend) override { _suspendAutoSave = dosuspend; }

    // ---- RenderContext: status/timer ----
    void SetLoadingStatusText(const std::string& text) override { SetStatusText(wxString(text)); }
    void StartOutputTimer() override;

    // ---- RenderContext: UICallbacks access ----
    UICallbacks* GetUICallbacks() override { return this; }

    // ---- UICallbacks implementation ----
    void ShowMessage(const std::string& message,
                     const std::string& caption = "xLights") const override;
    bool PromptYesNo(const std::string& message,
                     const std::string& caption = "xLights") const override;
    bool PromptYesNoAll(const std::string& message,
                        const std::string& caption,
                        bool& acceptAll,
                        bool& rejectAll) const override;
    std::string PromptForDirectory(const std::string& message,
                                   const std::string& defaultPath = "") const override;
    std::string PromptForFile(const std::string& message,
                              const std::string& wildcard = "",
                              const std::string& defaultPath = "") const override;
    long PromptForNumber(const std::string& message,
                         const std::string& caption,
                         long defaultValue,
                         long min, long max) const override;
    std::string PromptForText(const std::string& message,
                              const std::string& caption,
                              const std::string& defaultValue = "") const override;
    std::vector<std::string> ChooseFromList(
        const std::string& prompt,
        const std::vector<std::string>& options) const override;
    std::vector<std::string> ChooseFromList(
        const std::string& prompt,
        const std::vector<std::string>& options,
        const std::vector<std::string>& preSelected) const override;
    ProgressToken BeginProgress(const std::string& message,
                                int maximum = 100) override;
    void UpdateProgress(ProgressToken token, int value,
                        const std::string& newMessage = "") override;
    void EndProgress(ProgressToken token) override;

    void ClearLastPeriod();
    void WriteVirFile(const wxString& filename, long numChans, unsigned int startFrame, unsigned int endFrame, SeqDataType *dataBuf); //       Vixen *.vir
    void WriteHLSFile(const wxString& filename, long numChans, unsigned int startFrame, unsigned int endFrame, SeqDataType *dataBuf);  //      HLS *.hlsnc
    void WriteLcbFile(const wxString& filename, long numChans, unsigned int startFrame, unsigned int endFrame, SeqDataType *dataBuf, int ver, int cpn);  //      LOR *.lcb
    void WriteLSPFile(const wxString& filename, long numChans, unsigned int startFrame, unsigned int endFrame, SeqDataType *dataBuf, int cpn);  //      LSP UserPatterns.xml
    void ReadXlightsFile(const wxString& FileName, wxString *mediaFilename = nullptr);
    bool ReadFalconFile(const wxString& FileName, ConvertDialog* convertdlg); // false, after saying why, when not all of it was read
    bool WriteFalconPiFile(const wxString& filename, bool allowSparse = true); //  Falcon Pi Player *.fseq
    void WriteGIFForPreset(const std::string& preset);
    void WriteGIFForPreset(const std::string& preset, EffectPresetManager& manager, const std::string& presetDir);

    // Render effects into a list of xlImage frames. Used for preset GIF generation
    // and shader preview thumbnails. The model, sequence data, and elements must
    // already be set up with effects loaded.
    std::vector<std::shared_ptr<xlImage>> RenderEffectToFrames(
        Model* matrixModel, SequenceData& seqData, SequenceElements& seqElements,
        size_t numFrames, int frameTimeMs);

    // Helper methods for preset rendering
    void EnsurePresetModel();
    void LoadPresetEffects(const CopyFormat1& pd, const std::string& version);
    Model* GetPresetModel() { EnsurePresetModel(); return _presetModel; }
    SequenceData& GetPresetSequenceData() { return _presetSequenceData; }
    SequenceElements& GetPresetSequenceElements() { return _presetSequenceElements; }

private:

    void WriteFalconPiModelFile(const wxString& filename, long numChans, unsigned int startFrame, unsigned int endFrame,
                                SeqDataType *dataBuf, int startAddr, int modelSize,
                                bool v2 = false); //Falcon Pi sub sequence .eseq
    // False when the video wasn't written; `canceled` says the user stopped it.
    bool WriteVideoModelFile(const wxString& filename, long numChans, unsigned int startFrame, unsigned int endFrame,
        SeqDataType *dataBuf, int startAddr, int modelSize, Model* model, bool compressed, bool highQuality, bool forceProRes,
        int exportWidth, int exportHeight, bool& canceled);
    void WriteMinleonNECModelFile(const wxString& filename, long numChans, unsigned int startFrame, unsigned int endFrame,
        SeqDataType *dataBuf, int startAddr, int modelSize, Model* model); //.bin file
    bool WriteGIFModelFile(const wxString& filename, long numChans, unsigned int startFrame, unsigned int endFrame,
        SeqDataType* dataBuf, int startAddr, int modelSize, Model* model, unsigned int frameTime) const;
    // While set, ConversionError stores its first message here instead of showing it.
    std::string* _conversionErrorSink = nullptr;
    bool _conversionFailed = false;

public:
    // The converters report through ConversionError. While one of these exists, the messages go to
    // `sink` (null shows them), and whether one failed is asked of that conversion alone.
    struct ConversionScope {
        xLightsFrame* frame;
        std::string* prevSink;
        bool prevFailed;
        ConversionScope(xLightsFrame* f, std::string* sink) : frame(f), prevSink(f->_conversionErrorSink), prevFailed(f->_conversionFailed) {
            frame->_conversionErrorSink = sink;
            frame->_conversionFailed = false;
        }
        ~ConversionScope() {
            frame->_conversionErrorSink = prevSink;
            frame->_conversionFailed = prevFailed;
        }
        ConversionScope(const ConversionScope&) = delete;
        ConversionScope& operator=(const ConversionScope&) = delete;
    };

private:
    // sequence
    void LoadEffectsFile();
    void CreateDefaultEffectsXml(pugi::xml_document& doc);
    bool TimerRgbSeq(long msec);
    void SetChoicebook(wxChoicebook* cb, const wxString& PageName);
    void SetPanelSequencerLabel(const std::string& sequence);

    void DisplayXlightsFilename(const wxString& filename) const;
    int ChooseRandomEffect();

public:
    std::string BuildEffectsXml();
    bool IsNewModel(Model* m) const;
    int GetCurrentPlayTime();
    long GetPlaybackClockMS() const;
    void SyncPausedPlaybackClock();
    void MovePlaybackClock(int fromMS, int toMS);
    void StepSequenceFrame(int direction);
    Model *GetModel(const std::string& name) const override;
    void RenderGridToSeqData(bool clear, std::function<void(bool)>&& callback);
    bool AbortRender(int maxTimeMs = 60000) override;
    bool AbortRender(int maxTimeMs, int* numThreadsAborted);
    std::string GetSelectedLayoutPanelPreview() const;
    void UpdateRenderStatus();
    void LogRenderStatus();
    void RenderEffectForModel(const std::string &model, int startms, int endms, bool clear = false) override;
    void RequestRenderForModel(const std::string &model, int startms, int endms) override;
    void RenderTimeSlice(int startms, int endms);
    // Call right before a whole render. Why it can't start: the disk is too full, the last render
    // is still stopping, or the saved render a canvas mode sequence draws on can't be loaded. Also
    // once when that would lose a complete render that was never saved; the next call goes on.
    // Otherwise empty, and a canvas mode sequence with incomplete frames has its render stopped
    // and those frames loaded again or cleared.
    std::string RenderProblem();
    // Why the frames in memory can't be exported as they are; otherwise empty.
    std::string FramesProblem() const;
    // The same, or else why a data layer is missing from them.
    std::string FramesOrLayerProblem() const;
    static std::string StorageProblemText(const SequenceData::Storage& storage);

    void RenderRange(RenderCommandEvent &cmd);
    void RenderDone();
    bool IsDrawRamps();

    void EnableSequenceControls(bool enable);
    void EnableControlsAfterRender();
    void EnableEffectsToolbar();

    // Song Structure Region export
    std::string DoExportSongRegion(int startMS, int endMS, const std::string& regionLabel, const wxString& outputPath);
    void ExportSongRegion(int startMS, int endMS, const std::string& regionLabel);
    void ExportAllSongRegions();

    TimingElement* AddTimingElement(const std::string& name, const std::string &subType = "") override;
    void DeleteTimingElement(const std::string& name);
    void RenameTimingElement(const std::string& old_name, const std::string& new_name);
    void ImportTimingElement();
    void ExecuteImportTimingElement(wxCommandEvent &command);
    void ExecuteImportNotes(wxCommandEvent &command);
    void GenerateAILyrics(wxCommandEvent& command);
    void ConvertDataRowToEffects(wxCommandEvent &command);
    void DoConvertDataRowToEffects(EffectLayer *layer, xlColorVector &colors, int frameTime, bool eraseExisting);
    void PromoteEffects(wxCommandEvent &command);
    void DoPromoteEffects(ModelElement *element);
    EffectPreset* CreateEffectPreset(EffectPresetGroup* parent, const std::string& name, bool relativeMode = false);
    void UpdateEffectPreset(EffectPreset* preset, bool relativeMode = false);
    void ApplyEffectsPreset(wxString& data, const wxString &pasteDataVersion, bool layerMode = false);
    Effect* ApplyEffectsPreset(const std::string& presetName);
    std::vector<std::string> GetPresets() const;
    void RenameModelInViews(const std::string old_name, const std::string& new_name);
    bool RenameModel(const std::string old_name, const std::string& new_name);
    bool RenameObject(const std::string old_name, const std::string& new_name);
    void ReplaceModelWithModelFixGroups(const std::string& oldModel, const std::string& newModel);
    bool EnsureSequenceElementsAreOrderedCorrectly(const std::string ModelName, std::vector<std::string>& submodelOrder);
    void UpdateSequenceLength();
    SequenceFile* GetOpenSequenceFile() override { return CurrentSeqXmlFile; }
    void OnSequenceSettingsChanged(bool duration, bool altTracks) override;

    void SetSequenceEnd(int ms);
    void SetFrequency(int frequency);
    // False when it didn't start; with `why` the reason goes there instead of in a dialog.
    // True as well when one is already running.
    bool RenderAll(std::string* why = nullptr);

    void SetXmlSetting(const std::string& settingName, const std::string& value);
    std::string GetXmlSetting(const std::string& settingName, const std::string& defaultValue) const;
    bool NeedsBaseRgbEffectsUpdate() const;
    void MarkBaseRgbEffectsSynced(bool markDirty = true);
    uint32_t GetMaxNumChannels();

    void UpdateSequenceVideoPanel( const wxString& path );
    std::string CreateEffectStringRandom(std::string &settings, std::string &palette);

protected:
    bool SeqLoadXlightsFile(const wxString& filename, bool ChooseModels);
    bool SeqLoadXlightsFile(SequenceFile& xml_file, pugi::xml_document& doc, bool ChooseModels);
    void ResetEffectsXml();
    // SetStatusText, from whichever thread is doing a backup.
    void BackupStatus(const wxString& message);
    bool CopyFiles(const wxString& wildcard, wxDir& srcDir, wxString& targetDirName, wxString lastCreatedDirectory, bool forceallfiles, std::string& errors);
    void BackupDirectory(wxString sourceDir, wxString targetDirName, wxString lastCreatedDirectory, bool forceallfiles, bool backupSubfolders, std::string& errors);
    void CreateMissingDirectories(wxString targetDirName, wxString lastCreatedDirectory, std::string& errors);
    static constexpr int RENDER_EXIT_ON_DONE = 1;
    static constexpr int RENDER_ALREADY_RETRIED = 2;
    void OpenRenderAndSaveSequencesF(const wxArrayString &filenames, int flags);
    // Command-line --outputdir override for -r; applied at the top of
    // OpenRenderAndSaveSequencesF (after the show's fseqDir has loaded).
    void SetCommandLineFseqDir(const std::string& dir) { _commandLineFseqDir = dir; }
    std::string _commandLineFseqDir;
    void OpenRenderAndSaveSequences(const wxArrayString& filenames, bool exitOnDone, bool alreadyRetried = false);
    void AdvanceBatchRender(const wxArrayString& fileNames, bool exitOnDone);
    void SkipStoppedBatchSequence(const wxArrayString& fileNames, bool exitOnDone);
    void FinishBatchRenderDialog(bool stopped);
    void OpenAndCheckSequence(const wxArrayString& origFilenames, bool exitOnDone);
    std::string OpenAndCheckSequence(const std::string& origFilenames, std::string* why = nullptr);
    void AddAllModelsToSequence();
    void ShowPreviewTime(long ElapsedMSec);
    void TimerOutput(int period);
    void UpdateChannelNames();
    void StopNow();
    bool ShowFolderIsInBackup(const std::string showdir);
    bool ShowFolderIsInProgramFiles(const std::string showdir);
    std::string PackageSequence(bool showDialogs = true);
    std::string PackageDebugFiles(bool showDialogs = true);

    bool Grid1HasFocus; //cut/copy/paste handled differently with grid vs. other text controls -DJ
public:
    // A list, not a vector: mCurrentPerpective, the perspectives menu and the
    // Perspectives panel hold pointers to its entries across adds and deletes.
    std::list<Perspective> _perspectives;
    std::string _currentPerspectiveName;
    // Points mCurrentPerpective at the entry named _currentPerspectiveName (or
    // null) after _perspectives is rebuilt or an entry is removed.
    void RepointCurrentPerspective();
    // UnsavedRgbEffectsChanges.Generation() while perspectives are the only unsaved layout change.
    uint64_t _perspectivesOnlyGeneration = 0;
    void MarkPerspectivesUnsaved(const std::string& reason = "perspective changed");
    // Perspectives that were saved here into a layout file changed by someone else.
    std::set<std::string> _ownSavedPerspectives;
    void SaveCurrentPerspective();
    wxString _defaultSequencerPerspective;
    // Set once an arrangement was applied to the Sequencer tab for this show.
    bool _sequencerArranged = false;
    // Saved perspectives contain the pane titles of the version that wrote them.
    std::map<wxString, wxString> _sequencerPaneTitles;
    void RestoreSequencerPaneTitles();
    bool RebuildControllerConfig(OutputManager* outputManager, ModelManager* modelManager);

    SequenceViewManager* GetViewsManager() { return &_sequenceViewManager; }
    EffectPresetManager& GetEffectPresetManager() { return _effectPresetManager; }
    // skipFseqData: caller is about to re-render every frame, so don't pay to read
    // the existing fseq. Ignored for canvas-mode sequences, which augment it.
    // Returns false, with the reason in `why`, unless the requested sequence is now
    // open with its XML loaded (FSEQ data alone counts only when an .fseq was asked for).
    bool OpenSequence(const wxString &passed_filename, ConvertLogDialog* plog, const wxString &realPath = "", bool skipFseqData = false, std::string* why = nullptr);
    // After a failed open: closes what it left behind (a sequence whose XML did not
    // load), discarding it, so nothing can later save it over the file.
    void CloseHalfOpenedSequence();
    void OpenSequence(const wxString& passed_filename) {
     OpenSequence(passed_filename, nullptr);
    }
    seqmedia::VideoConversionResult ConvertIncompatibleVideos(const std::vector<MediaCompatibilityIssue>& issues);
    int ConvertGifVideoEffectsToPictures(const std::vector<MediaCompatibilityIssue>& gifIssues);
    // Runs MediaCompatibility::CheckSequenceMedia over the current sequence's
    // audio + video files and shows the results. `manual` is true when
    // triggered on demand (e.g. a "Check Media..." button) rather than the
    // automatic post-open check: it ignores the per-version suppress setting
    // and reports "no issues" instead of staying silent.
    void CheckMediaCompatibility(bool manual = false);
    // The warning dialog behind CheckMediaCompatibility, with its "Convert
    // Now" action. `offerSuppress` adds the don't-show-again-this-version box.
    // Returns the conversion outcome (empty when the user didn't convert).
    seqmedia::VideoConversionResult ShowMediaCompatibilityIssues(const std::vector<MediaCompatibilityIssue>& issues, bool offerSuppress);
    bool SaveSequence(); // false when the xsq was not written
    // Takes saveLock, or says that a save is still running. Never waits for that one: it can be
    // further up on this same thread, in a dialog or a wxYield.
    std::unique_lock<std::mutex> LockForSave();
    void SetSequenceTiming(int timingMS);
    bool CloseSequence();
    // Set by an automation command with force=true: the next CloseSequence drops
    // the unsaved changes, and their autosave, without asking.
    bool _discardChangesOnClose = false;
    // Set by OpenSequence for the close it makes: the file it is about to open.
    wxString _autosaveToKeep;
    // Only once nothing can refuse the close any more.
    void DiscardSequenceChanges(const wxString& autosaveToKeep);

    // Held across an operation that runs nested event loops (modal dialogs) over
    // the open sequence, such as Import Effects. While held, anything that would
    // close, reopen, batch render or replace the sequence or show is refused
    // (CloseSequence, automation) or deferred until it is released (batch render,
    // Finder opens), instead of running inside that loop underneath the operation.
    class SequenceBusyScope {
    public:
        SequenceBusyScope(xLightsFrame* frame, const std::string& what);
        ~SequenceBusyScope();
        SequenceBusyScope(const SequenceBusyScope&) = delete;
        SequenceBusyScope& operator=(const SequenceBusyScope&) = delete;
    private:
        xLightsFrame* _frame;
    };
    bool IsSequenceBusy() const { return !_sequenceBusy.empty(); }
    // Counts native dialogs (wxMessageBox, file pickers) too, which a scan of the
    // top level windows for a modal wxDialog misses.
    static bool IsModalDialogOpen();
    std::string SequenceBusyReason() const { return _sequenceBusy.empty() ? std::string() : _sequenceBusy.back(); }
    // Runs fn now if nothing holds a SequenceBusyScope, otherwise once the last one is released.
    void RunWhenSequenceNotBusy(std::function<void()> fn);

    bool NewSequence(const std::string& media = "", uint32_t durationMS = 0, uint32_t frameMS = 0, const std::string& defView = "", std::string* why = nullptr);
    bool SaveAsSequence();
    bool SaveAsSequence(const std::string& filename);
    bool IsSequenceInShowDir(const wxString& filename) const;
    // Why the open sequence can't be saved to `path` ("" = it can). An empty
    // path skips the show-folder check.
    std::string SequenceSaveRefusal(const wxString& path) const;
    wxString GetLastSequenceDialogDir() const;
    void SetLastSequenceDialogDir(const wxString& dir);
    void SetPasteByCell();
    void SetPasteByTime();
    void ShowSequenceSettings();
    bool HandleAllKeyBinding(wxKeyEvent& event);
    void OnCommandPalette(wxCommandEvent& event);
    void UpdateFindCommandLabel();

private:
    std::map<std::string, std::string> _xmlSettings;

    bool MixTypeChanged = false;
    bool FadesChanged = false;
    long SeqBaseChannel;
    bool SeqChanCtrlBasic;
    bool SeqChanCtrlColor;
	bool mLoopAudio = false;

    std::unique_ptr<wxPreferencesEditor> mPreferencesEditor;
    bool mResetToolbars = false;
    bool mRenderOnSave = false;
    bool mBackupOnSave = false;
    bool mBackupOnLaunch = true;
    bool me131Sync = false;
    bool mSuppressFadeHints = false;
    bool mSuppressColorWarn = false;
    wxString mAltBackupDir;
    int mIconSize = 16;
    int mIconSizePreference = 16;
    int mGridSpacingPreference = 16;
    // Ordered (effect name, visible) list backing the Effects toolbar - see
    // preferences/ToolbarLayout.h. Populated at startup from GetXLightsConfig(),
    // written back only in ~xLightsFrame() (matches how mIconSize etc. persist).
    std::vector<std::pair<std::string, bool>> _effectsToolbarLayout;
    void RebuildEffectsToolbar();
    void FitToolbarPanes();
    int GetStatusBarMinHeight() const;
    // Last value passed to EnableSequenceControls, so a toolbar rebuilt outside
    // that call can still apply the right enable state to its new buttons.
    bool _sequenceControlsEnabled = false;
    int mGridSpacing = 16;
    bool mGridIconBackgrounds;
    bool mShowAlternateTimingFormat = false;
    bool mShowGroupEffectIndicator = true;
    bool mTimingPlayOnDClick;
    bool mGridNodeValues;
    int mEffectAssistMode = 0;
    int tempEffectAssistMode = 0;
	bool mRendering;
    bool mSaveFseqOnSave;
    int _modelHandleSize = 1;
    int _crosshairSize = 1;

    int mAutoSaveInterval;
    int BackupPurgeDays;

    Model *playModel;
    Model *_lastPlayModel = nullptr;
    void ResetModelPreviewIfModelChanged();
    int playType;
    int playStartMS;
    std::vector<std::list<FPSEvent>> fpsEvents;
    std::vector<float> _fps;
    int playCurFrame = -1;
    int playStartTime;
    int playOffsetTime;
    int playEndTime;
    int playSelectionStartMS = -1; // selection when playback started
    int playSelectionEndMS = -1;
    bool steppedPastPlayEnd = false; // paused playback was stepped past playEndTime
    bool replaySection;
    double playSpeed;
    int playVolume;
    bool playAnimation;

    std::string selectedEffectName;
    std::string selectedEffectString;
    std::string selectedEffectPalette;
    // Settings and palette, if the panels changed them after the selection.
    std::optional<std::pair<std::string, std::string>> _settledPanelText;
    void NoteTextOfSettledPanels(Effect* effect);
    bool _selectedEffectTextIncomplete = false; // taken while the panels were disabled
    bool _panelsNeedSaving = false; // changed from code while they were disabled
    // Groups settings-panel edits of the selected effect into undo steps.
    EffectEditCoalescer _panelEditCoalescer;
    Effect *selectedEffect = nullptr;

    std::string lastPlayEffect;
    double mPointSize = 2.0;

    int NextGridRowToPlay;
    int SeqPlayColumn;

	wxArrayString ChNames;

    int PlaybackPeriod; //used to be able to record the frame being played in an animation preview

public:
    //stuf used by layoutPanel for now
    void SetPreviewBackgroundScaled(bool scaled);
    // Returns whether that resized any model groups, which then need rendering again.
    bool SetPreviewSize(int width, int height);
    void SetPreviewBackgroundImage(const wxString &filename);
    void SetDisplay2DBoundingBox(bool bb);
    bool GetDisplay2DBoundingBox() const;
    void SetDisplay2DGrid(bool grid);
    bool GetDisplay2DGrid() const;
    void SetDisplay2DGridSpacing(long gridSpacing);
    long GetDisplay2DGridSpacing() const;
    void SetDisplay2DCenter0(bool bb);
    bool GetDisplay2DCenter0() const;
    const std::string & GetDefaultPreviewBackgroundImage();
    bool GetDefaultPreviewBackgroundScaled();
    int GetDefaultPreviewBackgroundBrightness();
    int GetDefaultPreviewBackgroundAlpha();
    void SetPreviewBackgroundBrightness(int brightness, int alpha);
    void LoadModels(pugi::xml_node modelsNode,
                    pugi::xml_node modelGroupsNode,
                    pugi::xml_node viewObjectsNode);
    void UpdateModelsList(bool updateLayoutLists = true);
    void RowHeadingsChanged( wxCommandEvent& event);
    void DoForceSequencerRefresh();
    void AddPreviewOption(LayoutGroup* grp);
    void RemovePreviewOption(LayoutGroup* grp);
    ModelPreview* GetLayoutPreview() const {return modelPreview;}
    void SetStoredLayoutGroup(const std::string &group);
    const std::string& GetStoredLayoutGroup() const {return mStoredLayoutGroup;}
    bool IsSequencerInitialize() {return mSequencerInitialize;}
    bool IsACActive();
    void GetACSettings(ACTYPE& type, ACSTYLE& style, ACTOOL& tool, ACMODE& mode);
    int GetACIntensity();
    void GetACRampValues(int& a, int& b);
    void UpdateACToolbar(bool forceState = true); // if force state is false then it will force disable the AC toolbar
    void ShowACTools(bool show);
    void SetACSettings(ACTOOL tool);
    void SetACSettings(ACSTYLE style);
    void SetACSettings(ACMODE mode);
    void SetACSettings(ACTYPE type);
    bool IsPaneDocked(wxWindow* window) const;
    std::vector<std::string> GetLayoutGroupNames() const override;
    bool IsSequenceLoaded() const override { return CurrentSeqXmlFile != nullptr; }
    bool IsSequencerInitialized() const override { return mSequencerInitialize; }
    void MarkRgbEffectsChanged() override { UnsavedRgbEffectsChanges = true; }
    void SetDirtyWorkReason(uint32_t work, xlUnsavedFlag& flag);
    IModelPreview* GetHousePreview() const override;
    void GetRenderPreviewSize(int& w, int& h) const override;

    // Discovery helpers — consolidate controller discovery logic
    // Gather start addresses from OutputManager controllers + forced IPs from config
    std::list<std::string> GetDiscoveryAddresses(std::list<std::string>* forcedOut = nullptr) const;
    // The FPP Connect forced IPs ("Add FPP") from config
    static std::list<std::string> GetForcedFPPAddresses();
    // FPP-only discovery: discover FPP instances using addresses from GetDiscoveryAddresses
    std::list<FPP*> DiscoverFPPInstances(DiscoveryDelegate* delegate, const std::string& targetIp = "");
    // Full multi-protocol discovery: prepare all protocol handlers on the given Discovery object
    std::list<std::string> PrepareAllControllerDiscovery(Discovery& discovery);

    void RenderLayout();
    ViewsModelsPanel* GetDisplayElementsPanel() const { return displayElementsPanel; }
    LayoutPanel* GetLayoutPanel() const { return layoutPanel; }
    EffectsPanel* GetEffectsPanel() const { return EffectsPanel1; }
    void ResetPanelDefaultSettings(const std::string& effect, const Model* model, bool optionbased);
    void ResetAllPanelDefaultSettings();

    void UnselectEffect();
    // Drops the selected effect and the effect panel's hold on it without
    // touching playback; for changes (undo/redo, merges) that can delete it.
    void ClearEffectSelectionForDocumentChange();
    // After an edit that may have removed effects (collaboration, automation): drops the settings panel's effect if it is gone.
    void ClearEffectSelectionIfRemoved();
    void ReloadSelectedEffectPanels();
    // Also does now what a reload otherwise only posts, so the settings timer
    // finds nothing to save.
    void ReloadAndSettleSelectedEffectPanels();
    // Call after changing the panels from code. If they are disabled, they are
    // saved into the effect once enabled, instead of the effect being loaded again.
    void SavePanelsOnceEnabled(const Effect* effect);
    // A bulk edit sets its control from code, which sends no change event, and
    // edits the effects directly: bring the panels back in step with both.
    void RefreshPanelsAfterBulkEdit();
    // The next settings-panel change to the selected effect starts a new undo step.
    void EndPanelEditBurst() { _panelEditCoalescer.EndBurst(); }
    // The next effect panel change joins the undo step just recorded (a
    // panel that embedded the media it is about to point the effect at).
    void JoinNextPanelEditToLastStep() { _panelEditCoalescer.JoinNextToCurrentStep(_sequenceElements); }
    FindDataPanel* GetFindDataPanel() const
    {
        return _findDataPanel;
    }
    void ShowDataFindPanel();

    static xLightsFrame *GetFrame();
    void CallOnEffectBeforeSelected(std::function<bool(Effect *)> &&cb);
    void CallOnEffectAfterSelected(std::function<bool(Effect *)> &&cb);
    
    void ClearUsedRuler() { _usedRuler = false; }
    void SetUsedRuler() { _usedRuler = true; }
    bool UsedRuler() { return _usedRuler; }

private:

    int _acParm1Intensity;
    int _acParm1RampUp;
    int _acParm2RampUp;
    int _acParm1RampDown;
    int _acParm2RampDown;
    int _acParm1RampUpDown;
    int _acParm2RampUpDown;
    Perspective* mCurrentPerpective = nullptr;
    std::map<wxString, bool> savedPaneShown;
    MainSequencer* mainSequencer = nullptr;
    ModelPreview * _modelPreviewPanel = nullptr;
    HousePreviewPanel *_housePreviewPanel = nullptr;
    LayoutPanel *layoutPanel = nullptr;
    EffectAssist* sEffectAssist = nullptr;
    ColorPanel* colorPanel = nullptr;
    BlendingPanel* blendingPanel = nullptr;
    PerspectivesPanel* perspectivePanel = nullptr;
    EffectIconPanel* effectPalettePanel = nullptr;
    ValueCurvesPanel* _valueCurvesPanel = nullptr;
    ColoursPanel* _coloursPanel = nullptr;
    JukeboxPanel* jukeboxPanel = nullptr;
    FindDataPanel* _findDataPanel = nullptr;
    BufferPanel* bufferPanel = nullptr;
    ViewsModelsPanel *displayElementsPanel = nullptr;
    TopEffectsPanel* effectsPnl = nullptr;
    EffectsPanel* EffectsPanel1 = nullptr;
    SelectPanel *_selectPanel = nullptr;
    SequenceVideoPanel* sequenceVideoPanel = nullptr;
    SearchPanel* _searchPanel = nullptr;
    std::unique_ptr<ScriptsDialog> _scriptsDialog{ nullptr };
    std::unique_ptr<class WxServiceSettingsStore> _serviceSettingsStore;
    std::unique_ptr<ServiceManager> _serviceManager{ nullptr };
    int mMediaLengthMS;
    bool _usedRuler = false;

    bool mSequencerInitialize = false;
    wxFlexGridSizer* FlexGridEffects = nullptr;
    std::set<int> LorTimingList; // contains a list of period numbers, set by ReadLorFile()
                                 //add lock/unlock/random state flags -DJ
                                 //these could be used to make fields read-only, but initially they are just used for partially random effects
                                 //#include <unordered_map>
    typedef enum { Normal, Locked, Random } EditState;
    std::unordered_map<std::string, EditState> buttonState;

    // Events
    void Scrub(wxCommandEvent& event);
    void RenderScrubFrame(int ms, int frame, bool sendOutput = true);
    void SeekToFrame(int timeMS, bool newStart, bool sendOutput = true);
    bool SeekPlaybackAudio(AudioManager* audio, int ms);
    void Zoom(wxCommandEvent& event);
    void Scroll( wxCommandEvent& event);
    void WindowResized( wxCommandEvent& event);
    void TimeSelected( wxCommandEvent& event);
    void MousePositionUpdated( wxCommandEvent& event);
    void SelectedEffectChanged( SelectedEffectChangedEvent& event);
    bool AreEffectPanelsEnabled() const;
    void NoteSelectedEffectText();
    void SelectedRowChanged( wxCommandEvent& event);
    void EffectChanged( wxCommandEvent& event);
    void EffectUpdated( wxCommandEvent& event);
    void UnselectedEffect( wxCommandEvent& event);
    void EffectDroppedOnGrid(wxCommandEvent& event);
    void EffectFileDroppedOnGrid(wxCommandEvent& event);
    void PlayModelEffect(wxCommandEvent& event);
    void UpdateEffect(wxCommandEvent& event);
    void RandomizeEffect(wxCommandEvent &event);
    void UpdateEffectPalette(wxCommandEvent &event);
    void ForceSequencerRefresh(wxCommandEvent& event);
    void LoadPerspective(wxCommandEvent& event);
    void PerspectivesChanged(wxCommandEvent& event);
    void TurnOnOutputToLights(wxCommandEvent& event);
    void PlayJukeboxItem(wxCommandEvent& event);
    void PlayModel(wxCommandEvent& event);
    void CutModelEffects(wxCommandEvent& event);
    void CopyModelEffects(wxCommandEvent& event);
    void CopyModelEffectsToModels(wxCommandEvent& event);
    void PasteModelEffects(wxCommandEvent& event);
    void PasteModelEffectsWithSubModelLayers(wxCommandEvent& event);
    void ModelSelected(wxCommandEvent& event);
    void PlaySequence(wxCommandEvent& event);
    void PauseSequence(wxCommandEvent& event);
    void VCChanged(wxCommandEvent& event);
    void ColourChanged(wxCommandEvent& event);
    void StopSequence(wxCommandEvent& event);
    void SequenceFirstFrame(wxCommandEvent& event);
    void SequenceLastFrame(wxCommandEvent& event);
    void SequenceRewind10(wxCommandEvent& event);
    void SequenceFForward10(wxCommandEvent& event);
    void SequenceSeekTo(wxCommandEvent& event);
    void SequencePriorTag(wxCommandEvent& event);
    void SequenceNextTag(wxCommandEvent& event);
    void SequenceReplaySection(wxCommandEvent& event);
    void TogglePlay(wxCommandEvent& event);
    void ExportModel(wxCommandEvent& event);
    // Given `error`, a failure is reported there instead of in a message box.
    bool DoExportModel(unsigned int startFrame, unsigned int endFrame, const std::string& model, const std::string& fn, const std::string& fmt, bool doRender,
                       std::string* error = nullptr);
    void ShowDisplayElements(wxCommandEvent& event);
    void ShowHidePreviewWindow(wxCommandEvent& event);
    void ShowHideAllPreviewWindows(wxCommandEvent& event);
    void SetEffectChoice(wxCommandEvent& event);
    void TipOfDayReady(wxCommandEvent& event);
    void ShowStartupTip();
    void SetEffectDuration(wxCommandEvent& event);

    bool isRandom_(wxControl* ctl, const char*debug);
    void SetSyncUniverse(int syncUniverse);

    bool IsDockable(const std::string& panel);
    void LoadDockable();
    void SaveDockable();

    void EnableToolbarButton(wxAuiToolBar* toolbar, int id, bool enable);
    void CheckForAndCreateDefaultPerpective();
    void ResizeAndMakeEffectsScroll();
    void ResizeMainSequencer();
    void LoadSequencer(SequenceFile& xml_file, pugi::xml_document& doc);
    void DoLoadPerspective(Perspective* p);
    wxString SaveSequencerPerspective();
    wxString DefaultSequencerPerspective() const;
    void LoadDefaultSequencerPerspective();
    wxString BuildPerspectiveSettings();
    static void SplitPerspectiveSettings(const wxString& combined, wxString& sequencer, wxString& layout);
    void RestoreLayoutPerspective();
    void CheckForValidModels() override;
    // Given `error`, a failure is reported there instead of in a message box.
    bool ExportModels(wxString const& filename, std::string* error = nullptr);
    void ExportEffects(wxString const& filename, std::string* error = nullptr);
    int ExportElement(wxFile& f, Element* e, std::map<std::string, int>& effectfrequency, std::map<std::string, int>& effectTotalTime, std::list<std::string>& allfiles);
    int ExportNodes(wxFile& f, StrandElement* e, NodeLayer* nl, int n, std::map<std::string, int>& effectfrequency, std::map<std::string, int>& effectTotalTime, std::list<std::string>& allfiles);
    std::map<int, std::vector<float>> LoadPolyphonicTranscription(AudioManager* audio, int intervalMS);
    std::map<int, std::vector<float>> LoadAudacityFile(std::string file, int intervalMS);
    std::map<int, std::vector<float>> LoadMIDIFile(std::string file, int intervalMS, int speedAdjust, int startAdjustMS, std::string track);
    std::map<int, std::vector<float>> LoadMusicXMLFile(std::string file, int intervalMS, int speedAdjust, int startAdjustMS, std::string track);
    void CreateNotes(EffectLayer* el, std::map<int, std::vector<float>>& notes, int interval, int frames);
    std::string CreateNotesLabel(const std::vector<float>& notes) const;
    // With `why`, a failure is reported there instead of in a message box.
    std::string CheckSequence(bool displayInEditor, bool writeToFile, std::string* why = nullptr);
    void ValidateEffectAssets();
    bool CleanupRGBEffectsFileLocations();
    bool CleanupSequenceFileLocations();
    void DoDonate();
    void AutoShowHouse();
    // Asynchronous: issues the release query through CurlManager and handles the
    // result from the idle pump. Nothing here blocks, so no nested event loop.
    void CheckForUpdate(int maxRetries, bool canSkipUpdates, bool showMessageBoxes);
    void RequestReleaseList(int retriesLeft, bool canSkipUpdates, bool showMessageBoxes);
    void HandleReleaseList(const std::string& resp, bool canSkipUpdates, bool showMessageBoxes);
    void InitSequencer();
    void CreateSequencer();
    void DoStopSequence();

    wxMenu* MenuItemPreviews = nullptr;
    wxMenuItem* MenuItemPreviewSeparator = nullptr;
    static const long ID_MENU_ITEM_PREVIEWS;
    static const long ID_MENU_ITEM_PREVIEWS_SHOW_ALL;

    #define isRandom(ctl)  isRandom_(ctl, #ctl) //(buttonState[std::string(ctl->GetName())] == Random)

    DECLARE_EVENT_TABLE()
    friend class xLightsApp; //kludge: allow xLightsApp to call OnPaneNutcrackerChar -DJ
    friend class DesktopCollab;

public:
    FILE* _logfile = nullptr;
    std::vector<Model *> PreviewModels;
    // AllModels generation PreviewModels was last rebuilt at; a mismatch means a
    // model was added/deleted since and cached Model* lists may hold freed pointers
    unsigned int PreviewModelsGeneration = 0;
    std::map<std::string, std::unique_ptr<LayoutGroup>> LayoutGroups;
    std::vector<ModelPreview *> PreviewWindows;
    ColorManager color_mgr;
    void RefreshUIColors();
    EffectTreeDialog *EffectTreeDlg = nullptr;
    bool _effectPresetsInitialized = false;

    ModelGroup* GetSelectedModelGroup() const;
    static pugi::xml_node FindNode(pugi::xml_node parent, const std::string& tag, const std::string& attr, const std::string& value, bool create = false);
    BlendingPanel* GetLayerBlendingPanel() const { return blendingPanel; }

    int GetPlayStatus() const { return playType; }
    void SetPlayStatus(int status);
    void StopOutputTimer();
    
    MainSequencer* GetMainSequencer() const { return mainSequencer; }
    wxString GetSeqXmlFileName();

    std::string MoveToShowFolder(const std::string& file, const std::string& subdirectory, const bool reuse = false) override;
    bool IsInShowFolder(const std::string & file) const override;
    // Returns true if file is inside the show folder or any configured media folder
    bool IsInShowOrMediaFolder(const std::string& file) const override;
    // Returns the path of file relative to the show folder or media folder it lives in.
    // Returns empty string if file is not inside any show/media folder.
    std::string MakeRelativePath(const std::string& file) const override;
    bool FilesMatch(const std::string & file1, const std::string & file2) const;
    void OpenShowDirectoriesDialog();
    ColorPanel* GetColorPanel() const { return colorPanel; }
    JukeboxPanel* GetJukeboxPanel() const { return jukeboxPanel; }
    BufferPanel* GetBufferPanel() const { return bufferPanel; }

    std::string GetEffectTextFromWindows(std::string &palette) const;
    void ValidatePanels();

	void DoPlaySequence();
    void RecalcModels();
    std::string GetUniqueTimingName(const std::string& baseName);
    std::list<std::string> GetPerspectives();
};
