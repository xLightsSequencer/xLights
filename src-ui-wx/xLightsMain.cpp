/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/
// Author:    Matt Brown (dowdybrown@yahoo.com)
// Created:   2012-11-03
// Copyright: Matt Brown ()

#ifdef _DEBUG
//#define SIMULATE_UPGRADE
#endif

#include <wx/stopwatch.h>
#include <wx/artprov.h>
#include <wx/clipbrd.h>
#include <wx/debugrpt.h>
#include <wx/dir.h>
#include <wx/grid.h>
#include <wx/hyperlink.h>
#include <wx/mimetype.h>
#include <wx/msgdlg.h>
#include <wx/numdlg.h>
#include <wx/persist.h>
#include <wx/persist/toplevel.h>
#include <wx/protocol/http.h>
#include <wx/regex.h>
#include <wx/sstream.h>
#include <wx/taskbar.h>
#include <wx/textctrl.h>
#include <wx/textdlg.h>
#include <wx/tokenzr.h>
#include <wx/settings.h>
#include <wx/display.h>
#include <wx/weakref.h>
#include <wx/tooltip.h>
#include <wx/utils.h>
#include <wx/valnum.h>
#include <wx/version.h>
#include <wx/wfstream.h>
#include <wx/zipstrm.h>

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <system_error>
#include <chrono>
#include <thread>
#include <string>
#ifdef __APPLE__
#include <dispatch/dispatch.h>
#endif

#include "app-shell/AboutDialog.h"
#include "sequencer/BatchRenderDialog.h"
#include "sequencer/BatchRenderProgressDialog.h"
#include "CachedFileDownloader.h"
#include "shared/dialogs/CheckboxSelectDialog.h"
#include "shared/dialogs/OptionChooser.h"
#include "graphics/GLContextManager.h"
#ifndef __APPLE__
#include "effectpanels/ShaderPanel.h"
#include "graphics/opengl/xlGLCanvas.h"
#include "graphics/opengl/xlGLOffscreenSurface.h"
#endif
#include "color/ColourReplaceDialog.h"
#include "color/ColoursPanel.h"
#include "import_export/ConvertDialog.h"
#include "effects/EffectAssist.h"
#include "sequencer/EffectIconPanel.h"
#include "sequencer/EffectsPanel.h"
#include "app-shell/EmailDialog.h"
#include "import_export/ExportSettings.h"
#include "shared/utils/BitmapCache.h"
#include "shared/utils/ExternalHooksUI.h"
#include "diagnostics/FindDataPanel.h"
#include "render/ExportLightSize.h"
#include "render/SequenceBulkEdits.h"
#include "render/CameraNavigation.h"
#include "render/CommandExecutor.h"
#include "render/SequenceEditCapture.h"
#include "render/GPURenderUtils.h"
#include "render/SequenceMedia.h"
#include "render/SequenceElementCommands.h"
#include "render/SequencePackage.h"
#include "render/EffectSymbol.h"
#include "render/EffectSymbolManager.h"
#include "EffectSymbolDialog.h"
#include "shared/utils/wxUtilities.h"
#include "graphics/wxTextDrawingContext.h"
#include "utils/AppCallbacks.h"
#include "utils/xlImage.h"
#include <wx/mstream.h>
#include "model/GenerateCustomModelDialog.h"
#include "klightmapper/CustomModelMethodPickerDialog.h"
#include "media/LiveCameraCapture.h"   // XLIGHTS_HAVE_LIVE_CAMERA
#ifdef XLIGHTS_HAVE_LIVE_CAMERA
#include "custommodelbuilder/CustomModelBuilderDialog.h"
#endif
#include "klightmapper/KLightMapperBridge.h"
#include "sequencer/GenerateLyricsDialog.h"
#include "layout/HousePreviewExportOptionsDialog.h"
#include "layout/HousePreviewPanel.h"
#include "setup/IPEntryDialog.h"
#include "media/JukeboxPanel.h"
#include "app-shell/KeyBindingEditDialog.h"
#include "layout/ControllerListPanel.h"
#include "layout/LayoutGroup.h"
#include "layout/LayoutPanel.h"
#include "sequencer/LyricUserDictDialog.h"
#include "layout/ModelPreview.h"
#include "import_export/ModelRemap.h"
#include "setup/MultiControllerUploadDialog.h"
#include "Parallel.h"
#include "utils/RangeWorkPool.h"
#include "model/PathGenerationDialog.h"
#include "setup/PixelTestDialog.h"
#include "sequencer/RenderCommandEvent.h"
#include "app-shell/RestoreBackupDialog.h"
#include "sequencer/SeqSettingsDialog.h"
#include "effects/ShaderDownloadDialog.h"
#include "utils/ShowAutosave.h"
#include "utils/ShowPresence.h"
#include "utils/ShowFileWatcher.h"
#include "app-shell/Collaboration.h"
#include "automation/AutomationConsent.h"
#include "automation/AutomationAgentBar.h"
#include "render/ShowFileLiveMerge.h"
#include "utils/ShowFileGuard.h"
#include "utils/ShowGuid.h"
#include "utils/SpecialOptions.h"
#include "app-shell/SplashDialog.h"
#include "diagnostics/SequenceChecker.h"
#include "diagnostics/ShowFolderSearchDialog.h"
#include "media/MediaCompatibility.h"
#include "sequencer/TopEffectsPanel.h"
#include "utils/TraceLog.h"
#include "app-shell/UpdaterDialog.h"
#include "UtilFunctions.h"
#include "shared/utils/wxUtilities.h"
#include "shared/controls/ValueCurveButton.h"
#include "shared/controls/ValueCurvesPanel.h"
#include "import_export/VendorModelDialog.h"
#include "import_export/VendorMusicDialog.h"
#include "media/VideoExporter.h"
#include "layout/ViewsModelsPanel.h"
#include "xLightsApp.h"
#include "xLightsMain.h"
#include "../common/xlBaseApp.h"
#include "xLightsVersion.h"
#include "settings/XLightsConfigAdapter.h"
#include "preferences/ToolbarLayout.h"
#include "controllerproperties/ControllerPropertyAdapter.h"
#include "controllers/ControllerCaps.h"
#include "controllers/ControllerUploadData.h"
#include "controllers/ESPixelStick.h"
#include "controllers/FPPConnectDialog.h"
#include "controllers/Falcon.h"
#include "controllers/HinksPixExportDialog.h"
#include "effectpanels/EffectIconCache.h"
#include "effects/FacesEffect.h"
#include "effects/RenderableEffect.h"
#include "effects/ShaderEffect.h"
#include "effects/StateEffect.h"
#include "graphics/opengl/xlGLCanvas.h"
#include "models/BaseShowPromotion.h"
#include "models/ModelGroup.h"
#include "models/RulerObject.h"
#include "models/SubModel.h"
#include "models/ViewObject.h"
#include "outputs/ControllerEthernet.h"
#include "outputs/ControllerSerial.h"
#include "outputs/E131Output.h"
#include "outputs/IPOutput.h"
#include "outputs/ZCPPOutput.h"
#include "sequencer/MainSequencer.h"
#include "utils/ip_utils.h"
#include "TempFileManager.h"
#include "color/xlColourData.h"
#include "utils/CurlManager.h"
#include "utils/FileUtils.h"
#include "utils/GitUtils.h"
#include "ai/chatGPT.h"
#include "ai/AIImageDialog.h"
#include "ai/WxServiceSettingsStore.h"
#include "models/DMX/DmxMovingHeadComm.h"
#include "color/ColorPanel.h"
#include "setup/ShowDirectoriesDialog.h"

#include "../dependencies/wxHTTPServer/wxhttpserver.h"

// Linux needs this
#include <wx/stdpaths.h>
#include <wx/progdlg.h>
#include <wx/filename.h>

// image files
#include "../include/control-pause-blue-icon.xpm"
#include "../include/control-play-blue-icon.xpm"

#include <xlsxwriter.h>
#include "diagnostics/CheckSequenceReport.h"
#include <log.h>

//(*InternalHeaders(xLightsFrame)
#include <wx/bitmap.h>
#include <wx/image.h>
#include <wx/intl.h>
#include <wx/string.h>
//*)

#define TOOLBAR_SAVE_VERSION "0003:"
#define MAXBACKUPFILE_MB 30

//(*IdInit(xLightsFrame)
const wxWindowID xLightsFrame::ID_AUITOOLBAR_OPENSHOW = wxNewId();
const wxWindowID xLightsFrame::ID_AUITOOLBAR_NEWSEQUENCE = wxNewId();
const wxWindowID xLightsFrame::ID_AUITOOLBAR_OPEN = wxNewId();
const wxWindowID xLightsFrame::ID_AUITOOLBAR_SAVE = wxNewId();
const wxWindowID xLightsFrame::ID_AUITOOLBAR_SAVEAS = wxNewId();
const wxWindowID xLightsFrame::ID_AUITOOLBAR_RENDERALL = wxNewId();
const wxWindowID xLightsFrame::ID_AUITOOLBAR_MAIN = wxNewId();
const wxWindowID xLightsFrame::ID_AUITOOLBAR_PLAY_NOW = wxNewId();
const wxWindowID xLightsFrame::ID_AUITOOLBAR_PAUSE = wxNewId();
const wxWindowID xLightsFrame::ID_AUITOOLBAR_STOP = wxNewId();
const wxWindowID xLightsFrame::ID_AUITOOLBAR_FIRST_FRAME = wxNewId();
const wxWindowID xLightsFrame::ID_AUITOOLBAR_LAST_FRAME = wxNewId();
const wxWindowID xLightsFrame::ID_AUITOOLBAR_REPLAY_SECTION = wxNewId();
const wxWindowID xLightsFrame::ID_CHECKBOX_LIGHT_OUTPUT = wxNewId();
const wxWindowID xLightsFrame::ID_AUITOOLBAR_PLAY = wxNewId();
const wxWindowID xLightsFrame::ID_AUITOOLBARITEM2 = wxNewId();
const wxWindowID xLightsFrame::ID_AUITOOLBARITEM5 = wxNewId();
const wxWindowID xLightsFrame::ID_AUITOOLBARITEM7 = wxNewId();
const wxWindowID xLightsFrame::ID_AUITOOLBARITEM3 = wxNewId();
const wxWindowID xLightsFrame::ID_TOGGLE_MODEL_PREVIEW = wxNewId();
const wxWindowID xLightsFrame::ID_TOGGLE_HOUSE_PREVIEW = wxNewId();
const wxWindowID xLightsFrame::ID_AUITOOLBARITEM6 = wxNewId();
const wxWindowID xLightsFrame::ID_AUITOOLBARITEM8 = wxNewId();
const wxWindowID xLightsFrame::ID_AUITOOLBARITEM9 = wxNewId();
const wxWindowID xLightsFrame::ID_AUITOOLBARITEM10 = wxNewId();
const wxWindowID xLightsFrame::ID_AUIWINDOWTOOLBAR = wxNewId();
const wxWindowID xLightsFrame::ID_PASTE_BY_TIME = wxNewId();
const wxWindowID xLightsFrame::ID_PASTE_BY_CELL = wxNewId();
const wxWindowID xLightsFrame::ID_AUITOOLBAR_EDIT = wxNewId();
const wxWindowID xLightsFrame::ID_AUITOOLBARITEM_ACDISABLED = wxNewId();
const wxWindowID xLightsFrame::ID_AUITOOLBARITEM_ACSELECT = wxNewId();
const wxWindowID xLightsFrame::ID_AUITOOLBARITEM_ACOFF = wxNewId();
const wxWindowID xLightsFrame::ID_AUITOOLBARITEM_ACON = wxNewId();
const wxWindowID xLightsFrame::ID_AUITOOLBARITEM_ACSHIMMER = wxNewId();
const wxWindowID xLightsFrame::ID_AUITOOLBARITEM_ACTWINKLE = wxNewId();
const wxWindowID xLightsFrame::ID_AUITOOLBARITEM_ACINTENSITY = wxNewId();
const wxWindowID xLightsFrame::ID_AUITOOLBARITEM_ACRAMPUP = wxNewId();
const wxWindowID xLightsFrame::ID_AUITOOLBARITEM_ACRAMPDOWN = wxNewId();
const wxWindowID xLightsFrame::ID_AUITOOLBARITEM_ACRAMPUPDOWN = wxNewId();
const wxWindowID xLightsFrame::ID_CHOICE_PARM1 = wxNewId();
const wxWindowID xLightsFrame::ID_CHOICE_PARM2 = wxNewId();
const wxWindowID xLightsFrame::ID_AUITOOLBARITEM_ACFILL = wxNewId();
const wxWindowID xLightsFrame::ID_AUITOOLBARITEM_ACCASCADE = wxNewId();
const wxWindowID xLightsFrame::ID_AUITOOLBARITEM_ACFOREGROUND = wxNewId();
const wxWindowID xLightsFrame::ID_AUITOOLBARITEM_ACBACKGROUND = wxNewId();
const wxWindowID xLightsFrame::ID_AUITOOLBAR_AC = wxNewId();
const wxWindowID xLightsFrame::ID_AUITOOLBARITEM14 = wxNewId();
const wxWindowID xLightsFrame::ID_AUITOOLBAR_VIEW = wxNewId();
const wxWindowID xLightsFrame::ID_AUIEFFECTSTOOLBAR = wxNewId();
const wxWindowID xLightsFrame::ID_AUITOOLBAR_TOOLS = wxNewId();
const wxWindowID xLightsFrame::ID_AUITOOLBAR_TOOLS_TEST = wxNewId();
const wxWindowID xLightsFrame::ID_AUITOOLBAR_TOOLS_CHECKSEQUENCE = wxNewId();
const wxWindowID xLightsFrame::ID_AUITOOLBAR_TOOLS_PACKAGESEQUENCE = wxNewId();
const wxWindowID xLightsFrame::ID_AUITOOLBAR_TOOLS_BATCHRENDER = wxNewId();
const wxWindowID xLightsFrame::ID_AUITOOLBAR_TOOLS_FPPCONNECT = wxNewId();
const wxWindowID xLightsFrame::ID_AUITOOLBAR_TOOLS_BULKUPLOAD = wxNewId();
const wxWindowID xLightsFrame::ID_AUITOOLBAR_TOOLS_VIEWLOG = wxNewId();
const wxWindowID xLightsFrame::ID_BUTTON3 = wxNewId();
const wxWindowID xLightsFrame::ID_BUTTON6 = wxNewId();
const wxWindowID xLightsFrame::ID_BUTTON10 = wxNewId();
const wxWindowID xLightsFrame::ID_BUTTON5 = wxNewId();
const wxWindowID xLightsFrame::ID_BUTTON18 = wxNewId();
const wxWindowID xLightsFrame::ID_BITMAPBUTTON1 = wxNewId();
const wxWindowID xLightsFrame::ID_BITMAPBUTTON2 = wxNewId();
const wxWindowID xLightsFrame::ID_PANEL2 = wxNewId();
const wxWindowID xLightsFrame::ID_BUTTON1 = wxNewId();
const wxWindowID xLightsFrame::ID_BUTTON2 = wxNewId();
const wxWindowID xLightsFrame::ID_BUTTON7 = wxNewId();
const wxWindowID xLightsFrame::ID_STATICTEXT1 = wxNewId();
const wxWindowID xLightsFrame::ID_BUTTON8 = wxNewId();
const wxWindowID xLightsFrame::ID_BUTTON4 = wxNewId();
const wxWindowID xLightsFrame::ID_BUTTON12 = wxNewId();
const wxWindowID xLightsFrame::ID_PANEL3 = wxNewId();
const wxWindowID xLightsFrame::ID_PANEL_PREVIEW = wxNewId();
const wxWindowID xLightsFrame::XLIGHTS_SEQUENCER_TAB = wxNewId();
const wxWindowID xLightsFrame::ID_NOTEBOOK1 = wxNewId();
const wxWindowID xLightsFrame::ID_STATICTEXT6 = wxNewId();
const wxWindowID xLightsFrame::ID_GAUGE1 = wxNewId();
const wxWindowID xLightsFrame::ID_PANEL5 = wxNewId();
const wxWindowID xLightsFrame::ID_STATICTEXT7 = wxNewId();
const wxWindowID xLightsFrame::ID_PANEL1 = wxNewId();
const wxWindowID xLightsFrame::ID_NEW_SEQUENCE = wxNewId();
const wxWindowID xLightsFrame::ID_OPEN_SEQUENCE = wxNewId();
const wxWindowID xLightsFrame::ID_MENUITEM4 = wxNewId();
const wxWindowID xLightsFrame::ID_MENUITEM_OPENRECENTSEQUENCE = wxNewId();
const wxWindowID xLightsFrame::IS_SAVE_SEQ = wxNewId();
const wxWindowID xLightsFrame::ID_SAVE_AS_SEQUENCE = wxNewId();
const wxWindowID xLightsFrame::ID_CLOSE_SEQ = wxNewId();
const wxWindowID xLightsFrame::ID_SEQ_SETTINGS = wxNewId();
const wxWindowID xLightsFrame::ID_MNU_KEYBINDINGS = wxNewId();
const wxWindowID xLightsFrame::ID_EXPORT_VIDEO = wxNewId();
const wxWindowID xLightsFrame::ID_MENUITEM2 = wxNewId();
const wxWindowID xLightsFrame::ID_MENUITEM8 = wxNewId();
const wxWindowID xLightsFrame::ID_MENUITEM_RECENTFOLDERS = wxNewId();
const wxWindowID xLightsFrame::ID_MENUITEM_FAVFOLDERS = wxNewId();
const wxWindowID xLightsFrame::ID_FILE_BACKUP = wxNewId();
const wxWindowID xLightsFrame::ID_FILE_RESTOREBACKUP = wxNewId();
const wxWindowID xLightsFrame::ID_FILE_ALTBACKUP = wxNewId();
const wxWindowID xLightsFrame::ID_SHIFT_EFFECTS_AND_TIMING = wxNewId();
const wxWindowID xLightsFrame::ID_SHIFT_EFFECTS = wxNewId();
const wxWindowID xLightsFrame::ID_MNU_SHIFT_SELECTED_EFFECTS = wxNewId();
const wxWindowID xLightsFrame::ID_MNU_COLOURREPLACE = wxNewId();
const wxWindowID xLightsFrame::ID_MENUITEM13 = wxNewId();
const wxWindowID xLightsFrame::ID_MNU_CHECKSEQ = wxNewId();
const wxWindowID xLightsFrame::ID_MNU_CLEANUPFILE = wxNewId();
const wxWindowID xLightsFrame::ID_MNU_PACKAGESEQUENCE = wxNewId();
const wxWindowID xLightsFrame::ID_MNU_DOWNLOADSEQUENCES = wxNewId();
const wxWindowID xLightsFrame::ID_MENU_BATCH_RENDER = wxNewId();
const wxWindowID xLightsFrame::ID_MENU_FPP_CONNECT = wxNewId();
const wxWindowID xLightsFrame::ID_MNU_BULKUPLOAD = wxNewId();
const wxWindowID xLightsFrame::ID_MENU_HINKSPIX_EXPORT = wxNewId();
const wxWindowID xLightsFrame::ID_MENU_RUN_SCRIPT = wxNewId();
const wxWindowID xLightsFrame::ID_EXPORT_MODELS = wxNewId();
const wxWindowID xLightsFrame::ID_MNU_EXPORT_EFFECTS = wxNewId();
const wxWindowID xLightsFrame::ID_MNU_EXPORT_CONTROLLER_CONNECTIONS = wxNewId();
const wxWindowID xLightsFrame::ID_MENU_VIEW_LOG = wxNewId();
const wxWindowID xLightsFrame::ID_MENUITEM18 = wxNewId();
const wxWindowID xLightsFrame::iD_MNU_VENDORCACHEPURGE = wxNewId();
const wxWindowID xLightsFrame::ID_MNU_PURGERENDERCACHE = wxNewId();
const wxWindowID xLightsFrame::ID_MNU_CRASH = wxNewId();
const wxWindowID xLightsFrame::ID_MNU_DUMPRENDERSTATE = wxNewId();
const wxWindowID xLightsFrame::ID_MENU_GENERATE2DPATH = wxNewId();
const wxWindowID xLightsFrame::ID_MENUITEM_GenerateCustomModel = wxNewId();
const wxWindowID xLightsFrame::ID_MNU_REMAPCUSTOM = wxNewId();
const wxWindowID xLightsFrame::ID_MENUITEM_GenerateAIImage = wxNewId();
const wxWindowID xLightsFrame::ID_MNU_GENERATELYRICS = wxNewId();
const wxWindowID xLightsFrame::ID_MNU_GENERATEMOVINGHEADSONG = wxNewId();
const wxWindowID xLightsFrame::ID_MENUITEM_CONVERT = wxNewId();
const wxWindowID xLightsFrame::ID_MNU_PREPAREAUDIO = wxNewId();
const wxWindowID xLightsFrame::ID_MENU_USER_DICT = wxNewId();
const wxWindowID xLightsFrame::ID_MENU_FIND_SHOW_FOLDER = wxNewId();
const wxWindowID xLightsFrame::ID_MENUITEM5 = wxNewId();
const wxWindowID xLightsFrame::ID_MNU_SHOWRAMPS = wxNewId();
const wxWindowID xLightsFrame::ID_MENUITEM_TOOLBARS = wxNewId();
const wxWindowID xLightsFrame::ID_MENUITEM_SAVE_PERSPECTIVE = wxNewId();
const wxWindowID xLightsFrame::ID_MENUITEM_SAVE_AS_PERSPECTIVE = wxNewId();
const wxWindowID xLightsFrame::ID_MENUITEM_LOAD_PERSPECTIVE = wxNewId();
const wxWindowID xLightsFrame::ID_MNU_PERSPECTIVES_AUTOSAVE = wxNewId();
const wxWindowID xLightsFrame::ID_MENUITEM7 = wxNewId();
const wxWindowID xLightsFrame::ID_MENUITEM_DISPLAY_ELEMENTS = wxNewId();
const wxWindowID xLightsFrame::ID_MENU_TOGGLE_MODEL_PREVIEW = wxNewId();
const wxWindowID xLightsFrame::ID_MENU_TOGGLE_HOUSE_PREVIEW = wxNewId();
const wxWindowID xLightsFrame::ID_MENUITEM14 = wxNewId();
const wxWindowID xLightsFrame::ID_MENUITEM15 = wxNewId();
const wxWindowID xLightsFrame::ID_MENUITEM16 = wxNewId();
const wxWindowID xLightsFrame::ID_MENUITEM9 = wxNewId();
const wxWindowID xLightsFrame::ID_MENUITEM17 = wxNewId();
const wxWindowID xLightsFrame::ID_MNU_VALUECURVES = wxNewId();
const wxWindowID xLightsFrame::ID_MNU_COLOURDROPPER = wxNewId();
const wxWindowID xLightsFrame::ID_MENUITEM_EFFECT_ASSIST_WINDOW = wxNewId();
const wxWindowID xLightsFrame::ID_MENUITEM_EFFECT_PRESETS = wxNewId();
const wxWindowID xLightsFrame::ID_MENUITEM_SELECT_EFFECT = wxNewId();
const wxWindowID xLightsFrame::ID_MENUITEM_SEARCH_EFFECTS = wxNewId();
const wxWindowID xLightsFrame::ID_MNU_EFFECTSYMBOLS = wxNewId();
const wxWindowID xLightsFrame::ID_MNU_CONVERTSYMBOLS = wxNewId();
const wxWindowID xLightsFrame::ID_MENUITEM_VIDEOPREVIEW = wxNewId();
const wxWindowID xLightsFrame::ID_MNU_JUKEBOX = wxNewId();
const wxWindowID xLightsFrame::ID_MNU_FINDDATA = wxNewId();
const wxWindowID xLightsFrame::ID_MNU_SUPPRESSDOCK_HP = wxNewId();
const wxWindowID xLightsFrame::ID_MNU_SUPPRESSDOCK_MP = wxNewId();
const wxWindowID xLightsFrame::ID_MENUITEM3 = wxNewId();
const wxWindowID xLightsFrame::ID_MENUITEM_WINDOWS_PERSPECTIVE = wxNewId();
const wxWindowID xLightsFrame::ID_MENUITEM_WINDOWS_DOCKALL = wxNewId();
const wxWindowID xLightsFrame::ID_MENUITEM11 = wxNewId();
const wxWindowID xLightsFrame::ID_MENUITEM10 = wxNewId();
const wxWindowID xLightsFrame::ID_PLAY_FULL = wxNewId();
const wxWindowID xLightsFrame::ID_MNU_1POINT5SPEED = wxNewId();
const wxWindowID xLightsFrame::ID_MN_2SPEED = wxNewId();
const wxWindowID xLightsFrame::ID_MNU_3SPEED = wxNewId();
const wxWindowID xLightsFrame::ID_MNU_4SPEED = wxNewId();
const wxWindowID xLightsFrame::ID_PLAY_3_4 = wxNewId();
const wxWindowID xLightsFrame::ID_PLAY_1_2 = wxNewId();
const wxWindowID xLightsFrame::ID_PLAY_1_4 = wxNewId();
const wxWindowID xLightsFrame::ID_MNU_LOUDVOLUME = wxNewId();
const wxWindowID xLightsFrame::ID_MNU_MEDVOLUME = wxNewId();
const wxWindowID xLightsFrame::ID_MNU_QUIET = wxNewId();
const wxWindowID xLightsFrame::ID_MNU_SUPERQUIET = wxNewId();
const wxWindowID xLightsFrame::ID_MNU_SILENT = wxNewId();
const wxWindowID xLightsFrame::ID_IMPORT_EFFECTS = wxNewId();
const wxWindowID xLightsFrame::ID_IMPORT_FROM_ORIGINAL = wxNewId();
const wxWindowID xLightsFrame::ID_MNU_FIND_COMMAND = wxNewId();
const wxWindowID xLightsFrame::ID_MNU_TOD = wxNewId();
const wxWindowID xLightsFrame::ID_MNU_MANUAL = wxNewId();
const wxWindowID xLightsFrame::ID_MNU_ZOOM = wxNewId();
const wxWindowID xLightsFrame::ID_MENUITEM1 = wxNewId();
const wxWindowID xLightsFrame::idMenuHelpContent = wxNewId();
const wxWindowID xLightsFrame::ID_MENU_HELP_FORMUM = wxNewId();
const wxWindowID xLightsFrame::ID_MNU_VIDEOS = wxNewId();
const wxWindowID xLightsFrame::ID_MENU_HELP_DOWNLOAD = wxNewId();
const wxWindowID xLightsFrame::ID_MNU_HELP_RELEASE_NOTES = wxNewId();
const wxWindowID xLightsFrame::ID_MENU_HELP_ISSUE = wxNewId();
const wxWindowID xLightsFrame::ID_MENU_HELP_FACEBOOK = wxNewId();
const wxWindowID xLightsFrame::ID_MNU_DONATE = wxNewId();
const wxWindowID xLightsFrame::ID_MNU_UPDATE = wxNewId();
const wxWindowID xLightsFrame::ID_TIMER_OutputTimer = wxNewId();
const wxWindowID xLightsFrame::ID_TIMER_AutoSave = wxNewId();
const wxWindowID xLightsFrame::ID_TIMER_EFFECT_SETTINGS = wxNewId();
const wxWindowID xLightsFrame::ID_TIMER_RENDERSTATUS = wxNewId();
//*)

// For new sequencer
const long xLightsFrame::ID_PANEL_EFFECTS1 = wxNewId();
const long xLightsFrame::ID_PANEL_EFFECTS = wxNewId();
const long xLightsFrame::ID_NOTEBOOK_EFFECTS = wxNewId();
// End

const long xLightsFrame::ID_PLAYER_DIALOG = wxNewId();
const long xLightsFrame::ID_DELETE_EFFECT = wxNewId();
const long xLightsFrame::ID_IGNORE_CLICK = wxNewId();
const long xLightsFrame::ID_PROTECT_EFFECT = wxNewId();
const long xLightsFrame::ID_UNPROTECT_EFFECT = wxNewId();
const long xLightsFrame::ID_RANDOM_EFFECT = wxNewId();
const long xLightsFrame::ID_COPYROW_EFFECT = wxNewId();  // copy random effect across row -DJ
const long xLightsFrame::ID_CLEARROW_EFFECT = wxNewId(); // clear all effects on this row -DJ

const long xLightsFrame::ID_XFADESERVER = wxNewId();
const long xLightsFrame::ID_XFADESOCKET = wxNewId();

const long xLightsFrame::ID_MENU_ITEM_PREVIEWS = wxNewId();
const long xLightsFrame::ID_MENU_ITEM_PREVIEWS_SHOW_ALL = wxNewId();

const long xLightsFrame::ID_MENUITEM_REVERTTO = wxNewId();


wxDEFINE_EVENT(EVT_ZOOM, wxCommandEvent);
wxDEFINE_EVENT(EVT_SCRUB, wxCommandEvent);
wxDEFINE_EVENT(EVT_GSCROLL, wxCommandEvent);
wxDEFINE_EVENT(EVT_TIME_SELECTED, wxCommandEvent);
wxDEFINE_EVENT(EVT_MOUSE_POSITION, wxCommandEvent);
wxDEFINE_EVENT(EVT_ROW_HEADINGS_CHANGED, wxCommandEvent);
wxDEFINE_EVENT(EVT_WINDOW_RESIZED, wxCommandEvent);
wxDEFINE_EVENT(EVT_SELECTED_ROW_CHANGED, wxCommandEvent);
wxDEFINE_EVENT(EVT_EFFECT_CHANGED, wxCommandEvent);
wxDEFINE_EVENT(EVT_UNSELECTED_EFFECT, wxCommandEvent);
wxDEFINE_EVENT(EVT_PLAY_MODEL_EFFECT, wxCommandEvent);
wxDEFINE_EVENT(EVT_EFFECT_DROPPED, wxCommandEvent);
wxDEFINE_EVENT(EVT_EFFECTFILE_DROPPED, wxCommandEvent);
wxDEFINE_EVENT(EVT_EFFECT_UPDATED, wxCommandEvent);
wxDEFINE_EVENT(EVT_UPDATE_EFFECT, wxCommandEvent);
wxDEFINE_EVENT(EVT_EFFECT_RANDOMIZE, wxCommandEvent);
wxDEFINE_EVENT(EVT_EFFECT_PALETTE_UPDATED, wxCommandEvent);
wxDEFINE_EVENT(EVT_FORCE_SEQUENCER_REFRESH, wxCommandEvent);
wxDEFINE_EVENT(EVT_LOAD_PERSPECTIVE, wxCommandEvent);
wxDEFINE_EVENT(EVT_PERSPECTIVES_CHANGED, wxCommandEvent);
wxDEFINE_EVENT(EVT_SAVE_PERSPECTIVES, wxCommandEvent);
wxDEFINE_EVENT(EVT_EXPORT_MODEL, wxCommandEvent);
wxDEFINE_EVENT(EVT_PLAY_MODEL, wxCommandEvent);
wxDEFINE_EVENT(EVT_CUT_MODEL_EFFECTS, wxCommandEvent);
wxDEFINE_EVENT(EVT_COPY_MODEL_EFFECTS, wxCommandEvent);
wxDEFINE_EVENT(EVT_COPY_MODEL_EFFECTS_TO_MODELS, wxCommandEvent);
wxDEFINE_EVENT(EVT_PASTE_MODEL_EFFECTS, wxCommandEvent);
wxDEFINE_EVENT(EVT_PASTE_MODEL_EFFECTS_WITH_SUB_LAYERS, wxCommandEvent);
wxDEFINE_EVENT(EVT_MODEL_SELECTED, wxCommandEvent);
wxDEFINE_EVENT(EVT_PLAY_SEQUENCE, wxCommandEvent);
wxDEFINE_EVENT(EVT_PAUSE_SEQUENCE, wxCommandEvent);
wxDEFINE_EVENT(EVT_TOGGLE_PLAY, wxCommandEvent);
wxDEFINE_EVENT(EVT_STOP_SEQUENCE, wxCommandEvent);
wxDEFINE_EVENT(EVT_SEQUENCE_FIRST_FRAME, wxCommandEvent);
wxDEFINE_EVENT(EVT_SEQUENCE_LAST_FRAME, wxCommandEvent);
wxDEFINE_EVENT(EVT_SEQUENCE_REWIND10, wxCommandEvent);
wxDEFINE_EVENT(EVT_SEQUENCE_FFORWARD10, wxCommandEvent);
wxDEFINE_EVENT(EVT_SEQUENCE_PRIOR_TAG, wxCommandEvent);
wxDEFINE_EVENT(EVT_SEQUENCE_NEXT_TAG, wxCommandEvent);
wxDEFINE_EVENT(EVT_SEQUENCE_SEEKTO, wxCommandEvent);
wxDEFINE_EVENT(EVT_SEQUENCE_REPLAY_SECTION, wxCommandEvent);
wxDEFINE_EVENT(EVT_SHOW_DISPLAY_ELEMENTS, wxCommandEvent);
wxDEFINE_EVENT(EVT_SHOW_SELECTED_EFFECTS, wxCommandEvent);
wxDEFINE_EVENT(EVT_IMPORT_TIMING, wxCommandEvent);
wxDEFINE_EVENT(EVT_IMPORT_NOTES, wxCommandEvent);
wxDEFINE_EVENT(EVT_AI_LYRICS, wxCommandEvent);
wxDEFINE_EVENT(EVT_CONVERT_DATA_TO_EFFECTS, wxCommandEvent);
wxDEFINE_EVENT(EVT_PROMOTE_EFFECTS, wxCommandEvent);
wxDEFINE_EVENT(EVT_RGBEFFECTS_CHANGED, wxCommandEvent);
wxDEFINE_EVENT(EVT_RENDER_RANGE, RenderCommandEvent);
wxDEFINE_EVENT(EVT_SELECTED_EFFECT_CHANGED, SelectedEffectChangedEvent);
wxDEFINE_EVENT(EVT_TURNONOUTPUTTOLIGHTS, wxCommandEvent);
wxDEFINE_EVENT(EVT_PLAYJUKEBOXITEM, wxCommandEvent);
wxDEFINE_EVENT(EVT_COLOUR_CHANGED, wxCommandEvent);
wxDEFINE_EVENT(EVT_SETEFFECTCHOICE, wxCommandEvent);
wxDEFINE_EVENT(EVT_TIPOFDAY_READY, wxCommandEvent);
wxDEFINE_EVENT(EVT_SET_EFFECT_DURATION, wxCommandEvent);

BEGIN_EVENT_TABLE(xLightsFrame, wxFrame)
//(*EventTable(xLightsFrame)
//*)
EVT_COMMAND(wxID_ANY, EVT_SCRUB, xLightsFrame::Scrub)
EVT_COMMAND(wxID_ANY, EVT_ZOOM, xLightsFrame::Zoom)
EVT_COMMAND(wxID_ANY, EVT_GSCROLL, xLightsFrame::Scroll)
EVT_COMMAND(wxID_ANY, EVT_TIME_SELECTED, xLightsFrame::TimeSelected)
EVT_COMMAND(wxID_ANY, EVT_MOUSE_POSITION, xLightsFrame::MousePositionUpdated)
EVT_COMMAND(wxID_ANY, EVT_ROW_HEADINGS_CHANGED, xLightsFrame::RowHeadingsChanged)
EVT_COMMAND(wxID_ANY, EVT_WINDOW_RESIZED, xLightsFrame::WindowResized)
EVT_COMMAND(wxID_ANY, EVT_SELECTED_ROW_CHANGED, xLightsFrame::SelectedRowChanged)
EVT_COMMAND(wxID_ANY, EVT_EFFECT_CHANGED, xLightsFrame::EffectChanged)
EVT_COMMAND(wxID_ANY, EVT_UPDATE_EFFECT, xLightsFrame::EffectUpdated)
EVT_COMMAND(wxID_ANY, EVT_UNSELECTED_EFFECT, xLightsFrame::UnselectedEffect)
EVT_COMMAND(wxID_ANY, EVT_EFFECT_DROPPED, xLightsFrame::EffectDroppedOnGrid)
EVT_COMMAND(wxID_ANY, EVT_EFFECTFILE_DROPPED, xLightsFrame::EffectFileDroppedOnGrid)
EVT_COMMAND(wxID_ANY, EVT_PLAY_MODEL_EFFECT, xLightsFrame::PlayModelEffect)
EVT_COMMAND(wxID_ANY, EVT_EFFECT_UPDATED, xLightsFrame::UpdateEffect)
EVT_COMMAND(wxID_ANY, EVT_EFFECT_RANDOMIZE, xLightsFrame::RandomizeEffect)
EVT_COMMAND(wxID_ANY, EVT_EFFECT_PALETTE_UPDATED, xLightsFrame::UpdateEffectPalette)
EVT_COMMAND(wxID_ANY, EVT_FORCE_SEQUENCER_REFRESH, xLightsFrame::ForceSequencerRefresh)
EVT_COMMAND(wxID_ANY, EVT_LOAD_PERSPECTIVE, xLightsFrame::LoadPerspective)
EVT_COMMAND(wxID_ANY, EVT_SAVE_PERSPECTIVES, xLightsFrame::OnMenuItemViewSavePerspectiveSelected)
EVT_COMMAND(wxID_ANY, EVT_PERSPECTIVES_CHANGED, xLightsFrame::PerspectivesChanged)
EVT_COMMAND(wxID_ANY, EVT_EXPORT_MODEL, xLightsFrame::ExportModel)
EVT_COMMAND(wxID_ANY, EVT_PLAY_MODEL, xLightsFrame::PlayModel)
EVT_COMMAND(wxID_ANY, EVT_CUT_MODEL_EFFECTS, xLightsFrame::CutModelEffects)
EVT_COMMAND(wxID_ANY, EVT_COPY_MODEL_EFFECTS, xLightsFrame::CopyModelEffects)
EVT_COMMAND(wxID_ANY, EVT_COPY_MODEL_EFFECTS_TO_MODELS, xLightsFrame::CopyModelEffectsToModels)
EVT_COMMAND(wxID_ANY, EVT_PASTE_MODEL_EFFECTS, xLightsFrame::PasteModelEffects)
EVT_COMMAND(wxID_ANY, EVT_PASTE_MODEL_EFFECTS_WITH_SUB_LAYERS, xLightsFrame::PasteModelEffectsWithSubModelLayers)
EVT_COMMAND(wxID_ANY, EVT_MODEL_SELECTED, xLightsFrame::ModelSelected)
EVT_COMMAND(wxID_ANY, EVT_PLAY_SEQUENCE, xLightsFrame::PlaySequence)
EVT_COMMAND(wxID_ANY, EVT_PAUSE_SEQUENCE, xLightsFrame::PauseSequence)
EVT_COMMAND(wxID_ANY, EVT_STOP_SEQUENCE, xLightsFrame::StopSequence)
EVT_COMMAND(wxID_ANY, EVT_SEQUENCE_FIRST_FRAME, xLightsFrame::SequenceFirstFrame)
EVT_COMMAND(wxID_ANY, EVT_SEQUENCE_LAST_FRAME, xLightsFrame::SequenceLastFrame)
EVT_COMMAND(wxID_ANY, EVT_SEQUENCE_REWIND10, xLightsFrame::SequenceRewind10)
EVT_COMMAND(wxID_ANY, EVT_SEQUENCE_FFORWARD10, xLightsFrame::SequenceFForward10)
EVT_COMMAND(wxID_ANY, EVT_SEQUENCE_PRIOR_TAG, xLightsFrame::SequencePriorTag)
EVT_COMMAND(wxID_ANY, EVT_SEQUENCE_NEXT_TAG, xLightsFrame::SequenceNextTag)
EVT_COMMAND(wxID_ANY, EVT_SEQUENCE_SEEKTO, xLightsFrame::SequenceSeekTo)
EVT_COMMAND(wxID_ANY, EVT_SEQUENCE_REPLAY_SECTION, xLightsFrame::SequenceReplaySection)
EVT_COMMAND(wxID_ANY, EVT_TOGGLE_PLAY, xLightsFrame::TogglePlay)
EVT_COMMAND(wxID_ANY, EVT_SHOW_DISPLAY_ELEMENTS, xLightsFrame::ShowDisplayElements)
EVT_COMMAND(wxID_ANY, EVT_SHOW_SELECTED_EFFECTS, xLightsFrame::ShowHideSelectEffectsWindow)
EVT_COMMAND(wxID_ANY, EVT_IMPORT_TIMING, xLightsFrame::ExecuteImportTimingElement)
EVT_COMMAND(wxID_ANY, EVT_IMPORT_NOTES, xLightsFrame::ExecuteImportNotes)
EVT_COMMAND(wxID_ANY, EVT_AI_LYRICS, xLightsFrame::GenerateAILyrics)
EVT_COMMAND(wxID_ANY, EVT_CONVERT_DATA_TO_EFFECTS, xLightsFrame::ConvertDataRowToEffects)
EVT_COMMAND(wxID_ANY, EVT_PROMOTE_EFFECTS, xLightsFrame::PromoteEffects)
EVT_COMMAND(wxID_ANY, EVT_RGBEFFECTS_CHANGED, xLightsFrame::PerspectivesChanged)
wx__DECLARE_EVT1(EVT_RENDER_RANGE, wxID_ANY, &xLightsFrame::RenderRange)
wx__DECLARE_EVT1(EVT_SELECTED_EFFECT_CHANGED, wxID_ANY, &xLightsFrame::SelectedEffectChanged)
EVT_COMMAND(29898, EVT_TURNONOUTPUTTOLIGHTS, xLightsFrame::TurnOnOutputToLights)
EVT_COMMAND(29899, EVT_PLAYJUKEBOXITEM, xLightsFrame::PlayJukeboxItem)
EVT_COMMAND(wxID_ANY, EVT_VC_CHANGED, xLightsFrame::VCChanged)
EVT_COMMAND(wxID_ANY, EVT_COLOUR_CHANGED, xLightsFrame::ColourChanged)
EVT_COMMAND(wxID_ANY, EVT_SETEFFECTCHOICE, xLightsFrame::SetEffectChoice)
EVT_COMMAND(wxID_ANY, EVT_TIPOFDAY_READY, xLightsFrame::TipOfDayReady)
EVT_COMMAND(wxID_ANY, EVT_SET_EFFECT_DURATION, xLightsFrame::SetEffectDuration)
EVT_SYS_COLOUR_CHANGED(xLightsFrame::OnSysColourChanged)
END_EVENT_TABLE()

namespace {
// The disabled pictures of another bundle for a dark toolbar: see-through, so they fade into whatever is behind them.
class DarkDisabledBundleImpl : public wxBitmapBundleImpl {
public:
    explicit DarkDisabledBundleImpl(const wxBitmapBundle& source) :
        _source(source) {}

    wxSize GetDefaultSize() const override { return _source.GetDefaultSize(); }
    wxSize GetPreferredBitmapSizeAtScale(double scale) const override { return _source.GetPreferredBitmapSizeAtScale(scale); }

    wxBitmap GetBitmap(const wxSize& size) override {
        const wxBitmap bitmap = _source.GetBitmap(size);
        wxImage image = bitmap.ConvertToImage().ConvertToDisabled();
        if (!image.HasAlpha()) {
            image.InitAlpha();
        }
        unsigned char* alpha = image.GetAlpha();
        const size_t count = (size_t)image.GetWidth() * image.GetHeight();
        for (size_t i = 0; i < count; ++i) {
            alpha[i] = alpha[i] * 35 / 100;
        }
        return wxBitmap(image, wxBITMAP_SCREEN_DEPTH, bitmap.GetScaleFactor());
    }

private:
    const wxBitmapBundle _source;
};

// By default wxAUI mixes disabled pictures with white. On a dark toolbar that makes them brighter than the enabled ones.
class xlAuiToolBarArt : public wxAuiDefaultToolBarArt {
public:
    wxAuiToolBarArt* Clone() override { return new xlAuiToolBarArt(); }

    void DrawButton(wxDC& dc, wxWindow* wnd, const wxAuiToolBarItem& item, const wxRect& rect) override {
        if ((item.GetState() & wxAUI_BUTTON_STATE_DISABLED) && item.GetBitmapBundle().IsOk() &&
            !item.GetDisabledBitmapBundle().IsOk() && IsDarkMode()) {
            wxAuiToolBarItem faded(item);
            faded.SetDisabledBitmap(wxBitmapBundle::FromImpl(new DarkDisabledBundleImpl(item.GetBitmapBundle())));
            wxAuiDefaultToolBarArt::DrawButton(dc, wnd, faded, rect);
        } else {
            wxAuiDefaultToolBarArt::DrawButton(dc, wnd, item, rect);
        }
    }
};
}

xlAuiToolBar::xlAuiToolBar(wxWindow* parent, wxWindowID id, const wxPoint& pos, const wxSize& size, long style) :
    wxAuiToolBar(parent, id, pos, size, style) {
    SetArtProvider(new xlAuiToolBarArt());
}

// Rebuilds the Effects toolbar from _effectsToolbarLayout (Preferences >
// Toolbars), showing only visible effects in the saved order. Called once at
// startup (after loading the saved layout) and again any time the layout
// changes live via the Preferences panel. DestroyToolByIndex (not
// Clear()/ClearTools(), which only forgets the tool metadata and leaks the
// DragEffectBitmapButton windows as orphaned children) properly destroys each
// button before removing its slot.
void xLightsFrame::RebuildEffectsToolbar()
{
    while (EffectsToolBar->GetToolCount() > 0) {
        EffectsToolBar->DestroyToolByIndex(0);
    }

    int size = EffectsToolBar->FromDIP(mIconSize);
    for (const auto& [name, visible] : _effectsToolbarLayout) {
        if (!visible) continue;
        RenderableEffect* effect = effectManager.GetEffect(name);
        if (effect == nullptr) continue;

        size_t idx = EffectsToolBar->GetToolCount();
        DragEffectBitmapButton* bitmapButton = new DragEffectBitmapButton(EffectsToolBar, wxID_ANY, wxNullBitmap, wxDefaultPosition, wxSize(size, size),
                                                                          wxBU_AUTODRAW | wxNO_BORDER, wxDefaultValidator, wxString::Format("DragTBButton%02zu", idx));
        bitmapButton->SetMinSize(wxSize(size, size));
        bitmapButton->SetMaxSize(wxSize(size, size));
        bitmapButton->SetEffect(effect, mIconSize);
        bitmapButton->SetBitmapMargins(0, 0);
        EffectsToolBar->AddControl(bitmapButton, bitmapButton->GetToolTipText());

        EffectsToolBar->FindToolByIndex(idx)->SetMinSize(wxSize(size, size));
        EffectsToolBar->FindToolByIndex(idx)->GetWindow()->SetSizeHints(size, size, size, size);
        EffectsToolBar->FindToolByIndex(idx)->GetWindow()->SetMinSize(wxSize(size, size));
        EffectsToolBar->FindToolByIndex(idx)->GetWindow()->SetMaxSize(wxSize(size, size));
    }
    EffectsToolBar->Realize();

    wxSize sz = EffectsToolBar->GetSize();
    wxAuiPaneInfo& info = MainAuiManager->GetPane("EffectsToolBar");
    info.BestSize(sz);
    MainAuiManager->Update();

    // The buttons are brand new windows, so they come up enabled regardless of
    // whether the sequencer is currently accepting edits. Without this a rebuild
    // (any live change in Preferences > Toolbars) would make them clickable with
    // no sequence open or while rendering, and the drag they start dereferences
    // the not-yet-set SequenceElements.
    EnableEffectsToolbar();
}

void xLightsFrame::SetEffectsToolbarLayout(std::vector<std::pair<std::string, bool>> layout)
{
    _effectsToolbarLayout = std::move(layout);
    RebuildEffectsToolbar();
}

void xlAuiToolBar::ShowToolsFrom(size_t first, bool show)
{
    if (show ? _hiddenTools.empty() : m_items.size() <= first) {
        return;
    }
    if (show) {
        for (auto& item : _hiddenTools) {
            if (wxWindow* window = item->GetWindow()) {
                window->Show();
                item->SetMinSize(window->GetEffectiveMinSize()); // the DPI may have changed meanwhile
            }
            m_items.Add(item.release());
        }
        _hiddenTools.clear();
    } else {
        while (m_items.size() > first) {
            std::unique_ptr<wxAuiToolBarItem> item(m_items.Detach(first));
            item->SetSizerItem(nullptr);
            if (wxWindow* window = item->GetWindow()) {
                window->Hide();
            }
            _hiddenTools.push_back(std::move(item));
        }
    }
    Realize();
}

inline wxBitmapBundle GetToolbarBitmapBundle(const wxString& id)
{
    return wxArtProvider::GetBitmapBundle(id, wxART_TOOLBAR);
}

inline wxBitmapBundle GetMenuItemBitmapBundle(const wxString& id)
{
    return wxArtProvider::GetBitmapBundle(id, wxART_MENU);
}

inline wxBitmapBundle GetOtherBitmapBundle(const wxString& id)
{
    return wxArtProvider::GetBitmapBundle(id, wxART_OTHER);
}

inline wxBitmapBundle GetButtonBitmapBundle(const wxString& id)
{
    return wxArtProvider::GetBitmapBundle(id, wxART_BUTTON);
}

#ifdef __WXOSX__
const long NEWINSTANCE_ID = wxNewId();

class xlMacDockIcon : public wxTaskBarIcon
{
public:
    xlMacDockIcon(xLightsFrame* f) :
        wxTaskBarIcon(wxTBI_DOCK), _frame(f)
    {
    }

    virtual wxMenu* CreatePopupMenu() override
    {
        wxMenu* menu = new wxMenu;
        menu->Append(NEWINSTANCE_ID, "Open New Instance");
        return menu;
    }

    void OnMenuOpenNewInstance(wxCommandEvent& e)
    {
        _frame->OnMenuItem_File_NewXLightsInstance(e);
    }

    xLightsFrame* _frame;
    wxDECLARE_EVENT_TABLE();
};

wxBEGIN_EVENT_TABLE(xlMacDockIcon, wxTaskBarIcon)
    EVT_MENU(NEWINSTANCE_ID, xlMacDockIcon::OnMenuOpenNewInstance)
        wxEND_EVENT_TABLE()
#endif

// Matches the FileExists cloud wait: a download gets 10 s to start and 60 s in all.
static constexpr int CLOUD_SHOW_FOLDER_START_MS = 10000;
static constexpr int CLOUD_SHOW_FOLDER_MAX_WAIT_MS = 60000;

struct SplashScreenShow {
    SplashScreenShow(bool suppress)
    {
        if (!suppress) {
            splash = new SplashDialog(nullptr);
        }
    }

    ~SplashScreenShow()
    {
        if (splash) {
            delete splash;
            splash = nullptr;
        }
    }

    void Show()
    {
        if (splash)
            splash->Show();
    }

    void Hide()
    {
        if (splash)
            splash->Hide();
    }

    void Update()
    {
        if (splash)
            splash->Update();
    }

    void SetStatus(const wxString& status, int percent)
    {
        if (splash)
            splash->SetStatus(status, percent);
    }

    SplashDialog* splash = nullptr;
};

enum class CloudShowFolderAnswer { Ready, Wait, ChooseOther, Quit };

// Gives an online-only show folder's key files a few seconds to download, and
// asks what to do if they don't. Ready means they are local; no prompt shown.
static CloudShowFolderAnswer CheckShowFolderDownloaded(const wxString& dir, SplashScreenShow& splash)
{
    ObtainAccessToURL(ToStdString(dir));
    const std::string base = ToStdString(dir) + GetPathSeparator();
    if (WaitForCloudDownloads({ base + XLIGHTS_NETWORK_FILE, base + XLIGHTS_RGBEFFECTS_FILE }, CLOUD_SHOW_FOLDER_START_MS, CLOUD_SHOW_FOLDER_MAX_WAIT_MS)) {
        return CloudShowFolderAnswer::Ready;
    }
    spdlog::warn("Show folder files are online-only and their download stalled: {}", ToStdString(dir));
    splash.Hide();
    wxMessageDialog dlg(nullptr,
                        wxString::Format(_("The show folder\n\n%s\n\nis stored in the cloud and its files have not finished downloading. "
                                           "Loading it can take a long time if iCloud, Dropbox or another sync app is paused or offline."),
                                         dir),
                        _("Show Folder Not Downloaded"), wxYES_NO | wxCANCEL | wxICON_WARNING);
    dlg.SetYesNoCancelLabels(_("Wait"), _("Choose a Different Show Folder..."), _("Quit"));
    switch (dlg.ShowModal()) {
    case wxID_CANCEL:
        spdlog::info("Show folder not downloaded: user chose to quit.");
        return CloudShowFolderAnswer::Quit;
    case wxID_NO:
        spdlog::info("Show folder not downloaded: user chose to pick a different folder.");
        return CloudShowFolderAnswer::ChooseOther;
    default:
        spdlog::info("Show folder not downloaded: user chose to wait.");
        return CloudShowFolderAnswer::Wait;
    }
}

xLightsFrame *xLightsFrame::GetFrame() {
    return xLightsApp::__frame;
}

xLightsFrame::xLightsFrame(wxWindow* parent, int ab, wxWindowID id, bool renderOnlyMode, bool unattended, bool checkSequenceMode) :
#ifdef __WXMSW__
    // Giving it a real parent here (rather than the default nullptr) avoids a
    // crash inside wx's best-size calculation when the dialog's own Move()
    // call runs against a parentless top-level window.
    _tod("", this),
#endif
    _presetSequenceElements(this),
    _renderMode(renderOnlyMode),
    color_mgr(this)
{
    
    spdlog::debug("xLightsFrame being constructed.");

    xLightsApp::__frame = this;

    CurlManager::INSTANCE.setYieldFunction([] { wxYieldIfNeeded(); });

    OutputManager::SetConfirmCallback([](const std::string& message, const std::string& title) -> bool {
        return wxMessageBox(message, title, wxICON_QUESTION | wxYES_NO) == wxYES;
    });

    AppCallbacks::SetDisplayMessageCallback([this](AppCallbacks::DisplayMessageLevel level, const std::string& msg) {
        auto showBox = [this, level, msg]() {
            if ((_renderMode || _checkSequenceMode) && !_promptBatchRenderIssues) {
                spdlog::warn("Message not shown, nobody is there to answer it: {}", msg);
                return;
            }
            switch (level) {
            case AppCallbacks::DisplayMessageLevel::Error:
                wxMessageBox(msg, "Error", wxICON_ERROR | wxOK);
                break;
            case AppCallbacks::DisplayMessageLevel::Warning:
                wxMessageBox(msg, "Warning", wxICON_WARNING | wxOK);
                break;
            case AppCallbacks::DisplayMessageLevel::Info:
                wxMessageBox(msg, "Information", wxICON_INFORMATION | wxOK);
                break;
            }
        };
        if (wxThread::IsMain()) {
            showBox();
        } else {
            AppCallbacks::PostToMainThread(showBox);
        }
    });

    ValueCurve::SetSequenceElements(&_sequenceElements);

    // Initialize the GL context manager for shader rendering.
    {
        GLContextManager::InitParams glParams;
#ifdef _WIN32
        // Windows: provide main-thread runner and lazy shared-context accessor
        glParams.mainThreadRunner = [this](std::function<void()> fn) {
            if (wxThread::IsMain()) {
                // Already on the main thread; CallAfter + wait would deadlock.
                fn();
                return;
            }
            std::mutex mtx;
            std::condition_variable cv;
            bool done = false;
            {
                std::lock_guard<std::mutex> lk(_mainThreadCallsLock);
                _mainThreadCalls.push_back([&]() {
                    fn();
                    std::lock_guard<std::mutex> lk(mtx);
                    done = true;
                    cv.notify_all(); // while locked: the waiting thread owns cv
                });
            }
            CallAfter(&xLightsFrame::RunMainThreadCalls);
            std::unique_lock<std::mutex> lk(mtx);
            cv.wait(lk, [&] { return done; });
        };
        glParams.getSharedGLContext = []() -> void* {
            auto* ctx = xlGLCanvas::GetSharedContext();
            return ctx ? (void*)ctx->GetGLRC() : nullptr;
        };
#elif defined(__APPLE__)
        // macOS: CGL is self-contained; no callbacks needed.
#else
        // Linux: GLContextManager creates its own pure GLX+Pbuffer contexts,
        // completely independent of the wx canvas hierarchy.
        // No callbacks needed.
#endif
        GLContextManager::Instance().Initialize(glParams);
#ifndef __APPLE__
        // Automation pictures borrow a preview's GL context (see xlGLOffscreenSurface.h).
        RegisterGLOffscreenSurface([this]() {
            std::vector<xlGLCanvas*> canvases;
            if (_housePreviewPanel != nullptr) canvases.push_back(_housePreviewPanel->GetModelPreview());
            canvases.push_back(modelPreview);
            canvases.push_back(_modelPreviewPanel);
            return canvases;
        });
#endif
    }

    _renderEngine = std::make_unique<RenderEngine>(*this, jobPool, _renderCache);
    _renderEngine->SetOnRenderStatusTimerStart([this]() { RenderStatusTimer.Start(100, false); });
    _renderEngine->SetOnStorageShort([this](const SequenceData::Storage& storage) {
        SetStatusTextWarning(StorageProblemText(storage));
    });
    _renderEngine->SetOnRenderJobComplete([this](const std::string& modelName) {
        CallAfter(&xLightsFrame::SetStatusText, wxString("Done Rendering \"" + modelName + "\""), 0);
    });
    _renderEngine->SetOnAllRenderJobsComplete([this]() { CallAfter(&xLightsFrame::RenderDone); });

    _exiting = false;
    SplashScreenShow splash(renderOnlyMode);
    splash.Show();
    splash.Update();
    wxYield();
    // Loading brings back a splash a startup prompt hid, but only once it starts,
    // so the splash stays out of the way of the folder picker and its warnings.
    _loadStatusHook = [&splash](const wxString& status, int percent) {
        splash.SetStatus(status, percent);
    };
    struct ClearLoadStatusHook {
        std::function<void(const wxString&, int)>& hook;
        ~ClearLoadStatusHook() { hook = nullptr; }
    } clearLoadStatusHook{ _loadStatusHook };

    mCurrentPerpective = nullptr;
    MenuItemPreviews = nullptr;
    _renderMode = renderOnlyMode;
    _checkSequenceMode = checkSequenceMode;
    _unattended = unattended;
    if (checkSequenceMode) {
        // Before the show loads, which can have messages of its own.
        DisablePromptBatchRenderIssues();
    }
    _suspendAutoSave = false;
    _sequenceViewManager.SetModelManager(&AllModels);
    _pingTimer = new wxTimer(this, wxID_ANY);
    Bind(wxEVT_TIMER, &xLightsFrame::OnPingTimer, this, _pingTimer->GetId());
    Bind(EVT_SELECTED_EFFECT_CHANGED, &xLightsFrame::SelectedEffectChanged, this);
    Bind(EVT_RENDER_RANGE, &xLightsFrame::RenderRange, this);
    wxHTTP::Initialize();

    // Moving between monitors with different scaling: keep the frame's pixel size (see
    // MSWWindowProc) instead of letting wx resize it, and just relayout the contents.
    // This handler ends the event, so it has to be bound before the AUI manager binds its
    // own: the last one bound runs first, and that one scales the panes.
    MainAuiManager = nullptr;
    Bind(wxEVT_DPI_CHANGED, [this](wxDPIChangedEvent& event) {
        if (event.GetEventObject() != this || MainAuiManager == nullptr) {
            event.Skip();
            return;
        }
        Layout();
        FitToolbarPanes();
        // The text and the buttons can need a little more than the scaled height
        wxAuiPaneInfo& statusBar = MainAuiManager->GetPane("Status Bar");
        if (statusBar.IsOk() && statusBar.window->GetSizer() != nullptr) {
            const int height = GetStatusBarMinHeight();
            statusBar.best_size.y = std::max(statusBar.best_size.y, height);
            statusBar.min_size.y = std::max(statusBar.min_size.y, height);
        }
        MainAuiManager->Update();
    });

    //(*Initialize(xLightsFrame)
    wxFlexGridSizer* FlexGridSizerPreview;
    wxMenu* Menu2;
    wxMenu* MenuHelp;
    wxMenuItem* MenuItem11;
    wxMenuItem* MenuItem13;
    wxMenuItem* MenuItem21;
    wxMenuItem* MenuItem26;
    wxMenuItem* MenuItem2;
    wxMenuItem* MenuItem30;
    wxMenuItem* MenuItem31;
    wxMenuItem* MenuItem4;
    wxMenuItem* MenuItem5;
    wxMenuItem* MenuItem61;
    wxMenuItem* MenuItem7;
    wxMenuItem* MenuItem8;
    wxMenuItem* MenuItem9;
    wxMenuItem* MenuItemBatchRender;
    wxPanel* Panel1;

    Create(parent, wxID_ANY, _("<use variables in xLightsMain.h>"), wxDefaultPosition, wxDefaultSize, wxDEFAULT_FRAME_STYLE, _T("wxID_ANY"));
    SetClientSize(wxSize(1411,1103));
    MainAuiManager = new wxAuiManager(this, wxAUI_MGR_ALLOW_FLOATING|wxAUI_MGR_DEFAULT);
    MainToolBar = new xlAuiToolBar(this, ID_AUITOOLBAR_MAIN, wxDefaultPosition, wxDefaultSize, wxAUI_TB_DEFAULT_STYLE);
    MainToolBar->AddTool(ID_AUITOOLBAR_OPENSHOW, _("Open Show Directory"), GetToolbarBitmapBundle("wxART_FOLDER_OPEN"), wxNullBitmap, wxITEM_NORMAL, _("Select Show Directory"), wxEmptyString, NULL);
    MainToolBar->AddTool(ID_AUITOOLBAR_NEWSEQUENCE, _("New Sequence"), GetToolbarBitmapBundle("wxART_NEW"), wxNullBitmap, wxITEM_NORMAL, _("New Sequence"), wxEmptyString, NULL);
    MainToolBar->AddTool(ID_AUITOOLBAR_OPEN, _("Open Sequence"), GetToolbarBitmapBundle("wxART_FILE_OPEN"), wxNullBitmap, wxITEM_NORMAL, _("Open Sequence"), wxEmptyString, NULL);
    MainToolBar->AddTool(ID_AUITOOLBAR_SAVE, _("Save"), GetToolbarBitmapBundle("wxART_FILE_SAVE"), wxNullBitmap, wxITEM_NORMAL, _("Save"), wxEmptyString, NULL);
    MainToolBar->AddTool(ID_AUITOOLBAR_SAVEAS, _("Save As"), GetToolbarBitmapBundle("wxART_FILE_SAVE_AS"), wxNullBitmap, wxITEM_NORMAL, _("Save As"), wxEmptyString, NULL);
    MainToolBar->AddTool(ID_AUITOOLBAR_RENDERALL, _("Render All"), GetToolbarBitmapBundle("xlART_RENDER_ALL"), wxNullBitmap, wxITEM_NORMAL, _("Render All"), wxEmptyString, NULL);
    MainToolBar->Realize();
    MainAuiManager->AddPane(MainToolBar, wxAuiPaneInfo().Name(_T("Main Tool Bar")).ToolbarPane().Caption(_("Main Tool Bar")).CloseButton(false).Layer(10).Top().Gripper());
    PlayToolBar = new xlAuiToolBar(this, ID_AUITOOLBAR_PLAY, wxDefaultPosition, wxDefaultSize, wxAUI_TB_DEFAULT_STYLE);
    PlayToolBar->AddTool(ID_AUITOOLBAR_PLAY_NOW, _("Play"), GetToolbarBitmapBundle("xlART_PLAY"), wxNullBitmap, wxITEM_NORMAL, _("Play"), wxEmptyString, NULL);
    PlayToolBar->AddTool(ID_AUITOOLBAR_PAUSE, _("Pause"), GetToolbarBitmapBundle("xlART_PAUSE"), wxNullBitmap, wxITEM_NORMAL, _("Pause"), wxEmptyString, NULL);
    PlayToolBar->AddTool(ID_AUITOOLBAR_STOP, _("Stop"), GetToolbarBitmapBundle("xlART_STOP"), wxNullBitmap, wxITEM_NORMAL, _("Stop"), wxEmptyString, NULL);
    PlayToolBar->AddTool(ID_AUITOOLBAR_FIRST_FRAME, _("First Frame"), GetToolbarBitmapBundle("xlART_BACKWARD"), wxNullBitmap, wxITEM_NORMAL, _("First Frame"), wxEmptyString, NULL);
    PlayToolBar->AddTool(ID_AUITOOLBAR_LAST_FRAME, _("Last Frame"), GetToolbarBitmapBundle("xlART_FORWARD"), wxNullBitmap, wxITEM_NORMAL, _("Last Frame"), wxEmptyString, NULL);
    PlayToolBar->AddTool(ID_AUITOOLBAR_REPLAY_SECTION, _("Replay Section"), GetToolbarBitmapBundle("xlART_REPLAY"), wxNullBitmap, wxITEM_NORMAL, _("Replay Section"), wxEmptyString, NULL);
    PlayToolBar->AddTool(ID_CHECKBOX_LIGHT_OUTPUT, _("Output To Lights"), GetToolbarBitmapBundle("xlART_OUTPUT_LIGHTS"), wxNullBitmap, wxITEM_CHECK, _("Output To Lights"), wxEmptyString, NULL);
    PlayToolBar->Realize();
    MainAuiManager->AddPane(PlayToolBar, wxAuiPaneInfo().Name(_T("Play Tool Bar")).ToolbarPane().Caption(_("Play Tool Bar")).CloseButton(false).Layer(10).Position(11).Top().Gripper());
    WindowMgmtToolbar = new xlAuiToolBar(this, ID_AUIWINDOWTOOLBAR, wxDefaultPosition, wxDefaultSize, wxAUI_TB_DEFAULT_STYLE);
    WindowMgmtToolbar->AddTool(ID_AUITOOLBARITEM2, _("Effect Settings"), GetToolbarBitmapBundle("xlART_EFFECTSETTINGS"), wxNullBitmap, wxITEM_CHECK, _("Effect Settings"), wxEmptyString, NULL);
    WindowMgmtToolbar->AddTool(ID_AUITOOLBARITEM5, _("Colors"), GetToolbarBitmapBundle("xlART_COLORS"), wxNullBitmap, wxITEM_CHECK, _("Colors"), wxEmptyString, NULL);
    WindowMgmtToolbar->AddTool(ID_AUITOOLBARITEM7, _("Layer Settings"), GetToolbarBitmapBundle("xlART_LAYERS"), wxNullBitmap, wxITEM_CHECK, _("Layer Settings"), wxEmptyString, NULL);
    WindowMgmtToolbar->AddTool(ID_AUITOOLBARITEM3, _("Layer Blending"), GetToolbarBitmapBundle("xlART_LAYERS2"), wxNullBitmap, wxITEM_CHECK, _("Layer Blending"), wxEmptyString, NULL);
    WindowMgmtToolbar->AddTool(ID_TOGGLE_MODEL_PREVIEW, _("Model Preview"), GetToolbarBitmapBundle("xlART_MODEL_PREVIEW"), wxNullBitmap, wxITEM_CHECK, _("Model Preview"), wxEmptyString, NULL);
    WindowMgmtToolbar->AddTool(ID_TOGGLE_HOUSE_PREVIEW, _("House Preview"), GetToolbarBitmapBundle("xlART_HOUSE_PREVIEW"), wxNullBitmap, wxITEM_CHECK, _("House Preview"), wxEmptyString, NULL);
    WindowMgmtToolbar->AddTool(ID_AUITOOLBARITEM6, _("Display Elements"), GetToolbarBitmapBundle("xlART_SEQUENCE_ELEMENTS"), wxNullBitmap, wxITEM_CHECK, _("Display Elements"), wxEmptyString, NULL);
    WindowMgmtToolbar->AddTool(ID_AUITOOLBARITEM8, _("Effect Dropper"), GetToolbarBitmapBundle("xlART_EFFECTS"), wxNullBitmap, wxITEM_CHECK, _("Effect Dropper"), wxEmptyString, NULL);
    WindowMgmtToolbar->AddTool(ID_AUITOOLBARITEM9, _("Effect Assist"), GetToolbarBitmapBundle("xlART_EFFECTASSISTANT"), wxNullBitmap, wxITEM_CHECK, _("Effect Assist"), wxEmptyString, NULL);
    WindowMgmtToolbar->AddTool(ID_AUITOOLBARITEM10, _("Select Effects"), GetToolbarBitmapBundle("xlART_SELECTEFFECTS"), wxNullBitmap, wxITEM_CHECK, _("Select Effects"), wxEmptyString, NULL);
    WindowMgmtToolbar->Realize();
    MainAuiManager->AddPane(WindowMgmtToolbar, wxAuiPaneInfo().Name(_T("Windows Tool Bar")).ToolbarPane().Caption(_("Windows Tool Bar")).CloseButton(false).Layer(10).Position(12).Top().Gripper());
    EditToolBar = new xlAuiToolBar(this, ID_AUITOOLBAR_EDIT, wxDefaultPosition, wxDefaultSize, wxAUI_TB_DEFAULT_STYLE);
    EditToolBar->AddTool(ID_PASTE_BY_TIME, _("Paste By Time"), GetToolbarBitmapBundle("xlART_PASTE_BY_TIME"), wxNullBitmap, wxITEM_CHECK, _("Paste By Time"), wxEmptyString, NULL);
    EditToolBar->AddTool(ID_PASTE_BY_CELL, _("Paste By Cell"), GetToolbarBitmapBundle("xlART_PASTE_BY_CELL"), wxNullBitmap, wxITEM_CHECK, _("Paste By Cell"), wxEmptyString, NULL);
    EditToolBar->Realize();
    MainAuiManager->AddPane(EditToolBar, wxAuiPaneInfo().Name(_T("Edit Tool Bar")).ToolbarPane().Caption(_("Paste Toolbar")).CloseButton(false).Layer(10).Position(5).Top().Gripper());
    ACToolbar = new xlAuiToolBar(this, ID_AUITOOLBAR_AC, wxPoint(1,30), wxDefaultSize, wxAUI_TB_DEFAULT_STYLE);
    ChoiceParm1 = new wxChoice(ACToolbar, ID_CHOICE_PARM1, wxPoint(276,12), wxDefaultSize, 0, 0, 0, wxDefaultValidator, _T("ID_CHOICE_PARM1"));
    ChoiceParm1->SetSelection( ChoiceParm1->Append(_T("0")) );
    ChoiceParm1->Append(_T("10"));
    ChoiceParm1->Append(_T("20"));
    ChoiceParm1->Append(_T("25"));
    ChoiceParm1->Append(_T("30"));
    ChoiceParm1->Append(_T("33"));
    ChoiceParm1->Append(_T("40"));
    ChoiceParm1->Append(_T("50"));
    ChoiceParm1->Append(_T("60"));
    ChoiceParm1->Append(_T("66"));
    ChoiceParm1->Append(_T("70"));
    ChoiceParm1->Append(_T("75"));
    ChoiceParm1->Append(_T("80"));
    ChoiceParm1->Append(_T("90"));
    ChoiceParm1->Append(_T("100"));
    ChoiceParm1->SetToolTip(_("Intensity in percent. For a ramp, one of its two levels; for Ramp Up/Down, the level at both ends"));
    ChoiceParm2 = new wxChoice(ACToolbar, ID_CHOICE_PARM2, wxPoint(476,11), wxDefaultSize, 0, 0, 0, wxDefaultValidator, _T("ID_CHOICE_PARM2"));
    ChoiceParm2->Append(_T("0"));
    ChoiceParm2->Append(_T("10"));
    ChoiceParm2->Append(_T("20"));
    ChoiceParm2->Append(_T("25"));
    ChoiceParm2->Append(_T("30"));
    ChoiceParm2->Append(_T("33"));
    ChoiceParm2->Append(_T("40"));
    ChoiceParm2->Append(_T("50"));
    ChoiceParm2->Append(_T("60"));
    ChoiceParm2->Append(_T("66"));
    ChoiceParm2->Append(_T("70"));
    ChoiceParm2->Append(_T("75"));
    ChoiceParm2->Append(_T("80"));
    ChoiceParm2->Append(_T("90"));
    ChoiceParm2->SetSelection( ChoiceParm2->Append(_T("100")) );
    ChoiceParm2->SetToolTip(_("The other level of a ramp in percent. For Ramp Up/Down, the level in the middle"));
    ACToolbar->AddTool(ID_AUITOOLBARITEM_ACDISABLED, _("AC mode"), GetToolbarBitmapBundle("xlAC_DISABLED"), wxNullBitmap, wxITEM_CHECK, _("AC mode: show the tools that draw On, Off, Shimmer, Twinkle and Ramp effects for AC lights"), wxEmptyString, NULL);
    ACToolbar->AddSeparator();
    ACToolbar->AddTool(ID_AUITOOLBARITEM_ACSELECT, _("Select"), GetToolbarBitmapBundle("xlAC_SELECT"), wxNullBitmap, wxITEM_CHECK, _("Select - SHIFT L"), wxEmptyString, NULL);
    ACToolbar->AddTool(ID_AUITOOLBARITEM_ACOFF, _("Off"), GetToolbarBitmapBundle("xlAC_OFF"), wxNullBitmap, wxITEM_CHECK, _("Off - DELETE"), wxEmptyString, NULL);
    ACToolbar->AddTool(ID_AUITOOLBARITEM_ACON, _("On"), GetToolbarBitmapBundle("xlAC_ON"), wxNullBitmap, wxITEM_CHECK, _("On - N"), wxEmptyString, NULL);
    ACToolbar->AddTool(ID_AUITOOLBARITEM_ACSHIMMER, _("Shimmer"), GetToolbarBitmapBundle("xlAC_SHIMMER"), wxNullBitmap, wxITEM_CHECK, _("Shimmer - S"), wxEmptyString, NULL);
    ACToolbar->AddTool(ID_AUITOOLBARITEM_ACTWINKLE, _("Twinkle"), GetToolbarBitmapBundle("xlAC_TWINKLE"), wxNullBitmap, wxITEM_CHECK, _("Twinkle - K"), wxEmptyString, NULL);
    ACToolbar->AddSeparator();
    ACToolbar->AddTool(ID_AUITOOLBARITEM_ACINTENSITY, _("Intensity"), GetToolbarBitmapBundle("xlAC_INTENSITY"), wxNullBitmap, wxITEM_CHECK, _("Intensity - I"), wxEmptyString, NULL);
    ACToolbar->AddTool(ID_AUITOOLBARITEM_ACRAMPUP, _("Ramp Up"), GetToolbarBitmapBundle("xlAC_RAMPUP"), wxNullBitmap, wxITEM_CHECK, _("Ramp Up - U"), wxEmptyString, NULL);
    ACToolbar->AddTool(ID_AUITOOLBARITEM_ACRAMPDOWN, _("Ramp Down"), GetToolbarBitmapBundle("xlAC_RAMPDOWN"), wxNullBitmap, wxITEM_CHECK, _("Ramp Down - D"), wxEmptyString, NULL);
    ACToolbar->AddTool(ID_AUITOOLBARITEM_ACRAMPUPDOWN, _("Ramp Up/Down"), GetToolbarBitmapBundle("xlAC_RAMPUPDOWN"), wxNullBitmap, wxITEM_CHECK, _("Ramp Up/Down - A"), wxEmptyString, NULL);
    ACToolbar->AddControl(ChoiceParm1, _("Parm1"));
    ACToolbar->AddControl(ChoiceParm2, _("Parm2"));
    ACToolbar->AddSeparator();
    ACToolbar->AddTool(ID_AUITOOLBARITEM_ACFILL, _("Fill"), GetToolbarBitmapBundle("xlAC_FILL"), wxNullBitmap, wxITEM_CHECK, _("Fill - F"), wxEmptyString, NULL);
    ACToolbar->AddTool(ID_AUITOOLBARITEM_ACCASCADE, _("Cascade"), GetToolbarBitmapBundle("xlAC_CASCADE"), wxNullBitmap, wxITEM_CHECK, _("Cascade - H"), wxEmptyString, NULL);
    ACToolbar->AddSeparator();
    ACToolbar->AddTool(ID_AUITOOLBARITEM_ACFOREGROUND, _("Foreground"), GetToolbarBitmapBundle("xlAC_FOREGROUND"), wxNullBitmap, wxITEM_CHECK, _("Foreground - G"), wxEmptyString, NULL);
    ACToolbar->AddTool(ID_AUITOOLBARITEM_ACBACKGROUND, _("Background"), GetToolbarBitmapBundle("xlAC_BACKGROUND"), wxNullBitmap, wxITEM_CHECK, _("Background - B"), wxEmptyString, NULL);
    ACToolbar->Realize();
    MainAuiManager->AddPane(ACToolbar, wxAuiPaneInfo().Name(_T("ACToolbar")).ToolbarPane().Caption(_("AC Toolbar")).CloseButton(false).Layer(6).Top().Gripper());
    ViewToolBar = new xlAuiToolBar(this, ID_AUITOOLBAR_VIEW, wxDefaultPosition, wxDefaultSize, wxAUI_TB_DEFAULT_STYLE);
    ViewToolBar->AddTool(wxID_ZOOM_IN, _("Zoom In"), GetToolbarBitmapBundle("xlART_ZOOM_IN"), wxNullBitmap, wxITEM_NORMAL, _("Zoom In"), wxEmptyString, NULL);
    ViewToolBar->AddTool(wxID_ZOOM_OUT, _("Zoom Out"), GetToolbarBitmapBundle("xlART_ZOOM_OUT"), wxNullBitmap, wxITEM_NORMAL, _("Zoom Out"), wxEmptyString, NULL);
    ViewToolBar->AddTool(ID_AUITOOLBARITEM14, _("Sequence Settings"), GetToolbarBitmapBundle("xlART_SETTINGS"), wxNullBitmap, wxITEM_NORMAL, _("Settings"), wxEmptyString, NULL);
    ViewToolBar->Realize();
    MainAuiManager->AddPane(ViewToolBar, wxAuiPaneInfo().Name(_T("View Tool Bar")).ToolbarPane().Caption(_("View Toolbar")).CloseButton(false).Layer(10).Position(13).Top().Gripper());
    EffectsToolBar = new xlAuiToolBar(this, ID_AUIEFFECTSTOOLBAR, wxDefaultPosition, wxDefaultSize, wxAUI_TB_DEFAULT_STYLE);
    EffectsToolBar->Realize();
    MainAuiManager->AddPane(EffectsToolBar, wxAuiPaneInfo().Name(_T("EffectsToolBar")).ToolbarPane().Caption(_("Effects")).CloseButton(false).Layer(5).Top().Gripper());
    ToolsToolBar = new xlAuiToolBar(this, ID_AUITOOLBAR_TOOLS, wxDefaultPosition, wxDefaultSize, wxAUI_TB_DEFAULT_STYLE);
    ToolsToolBar->AddTool(ID_AUITOOLBAR_TOOLS_TEST, _("Test"), GetToolbarBitmapBundle("xlART_TOOLS_TEST"), wxNullBitmap, wxITEM_NORMAL, _("Test"), wxEmptyString, NULL);
    ToolsToolBar->AddTool(ID_AUITOOLBAR_TOOLS_CHECKSEQUENCE, _("Check Sequence"), GetToolbarBitmapBundle("xlART_TOOLS_CHECKSEQUENCE"), wxNullBitmap, wxITEM_NORMAL, _("Check Sequence"), wxEmptyString, NULL);
    ToolsToolBar->AddTool(ID_AUITOOLBAR_TOOLS_PACKAGESEQUENCE, _("Package Sequence"), GetToolbarBitmapBundle("xlART_TOOLS_PACKAGESEQUENCE"), wxNullBitmap, wxITEM_NORMAL, _("Package Sequence"), wxEmptyString, NULL);
    ToolsToolBar->AddTool(ID_AUITOOLBAR_TOOLS_BATCHRENDER, _("Batch Render"), GetToolbarBitmapBundle("xlART_TOOLS_BATCHRENDER"), wxNullBitmap, wxITEM_NORMAL, _("Batch Render"), wxEmptyString, NULL);
    ToolsToolBar->AddTool(ID_AUITOOLBAR_TOOLS_FPPCONNECT, _("FPP Connect"), BitmapCache::GetFPPIcon(24), wxNullBitmap, wxITEM_NORMAL, _("FPP Connect"), wxEmptyString, NULL);
    ToolsToolBar->AddTool(ID_AUITOOLBAR_TOOLS_BULKUPLOAD, _("Bulk Controller Upload"), GetToolbarBitmapBundle("xlART_TOOLS_BULKUPLOAD"), wxNullBitmap, wxITEM_NORMAL, _("Bulk Controller Upload"), wxEmptyString, NULL);
    ToolsToolBar->AddTool(ID_AUITOOLBAR_TOOLS_VIEWLOG, _("View Log"), GetToolbarBitmapBundle("xlART_TOOLS_VIEWLOG"), wxNullBitmap, wxITEM_NORMAL, _("View Log"), wxEmptyString, NULL);
    ToolsToolBar->Realize();
    MainAuiManager->AddPane(ToolsToolBar, wxAuiPaneInfo().Name(_T("Tools Tool Bar")).ToolbarPane().Caption(_("Tools Toolbar")).CloseButton(false).Layer(10).Position(14).Top().Gripper());
    Notebook1 = new wxAuiNotebook(this, ID_NOTEBOOK1, wxDefaultPosition, wxDefaultSize, wxAUI_NB_SCROLL_BUTTONS|wxAUI_NB_TOP|wxBORDER_NONE);
    PanelPreview = new wxPanel(Notebook1, ID_PANEL_PREVIEW, wxDefaultPosition, wxDefaultSize, wxTAB_TRAVERSAL, _T("ID_PANEL_PREVIEW"));
    FlexGridSizerPreview = new wxFlexGridSizer(1, 1, 0, 0);
    FlexGridSizerPreview->AddGrowableCol(0);
    FlexGridSizerPreview->AddGrowableRow(0);
    PanelPreview->SetSizer(FlexGridSizerPreview);
    PanelSequencer = new wxPanel(Notebook1, XLIGHTS_SEQUENCER_TAB, wxDefaultPosition, wxDefaultSize, wxTAB_TRAVERSAL|wxWANTS_CHARS, _T("XLIGHTS_SEQUENCER_TAB"));
    m_mgr = new wxAuiManager(PanelSequencer, wxAUI_MGR_ALLOW_FLOATING|wxAUI_MGR_DEFAULT);
    Notebook1->AddPage(PanelPreview, _("Layout"), true);
    Notebook1->AddPage(PanelSequencer, _("Sequencer"));
    MainAuiManager->AddPane(Notebook1, wxAuiPaneInfo().Name(_T("MainPain")).CenterPane().Caption(_("Pane caption")).PaneBorder(false));
    AUIStatusBar = new wxPanel(this, ID_PANEL1, wxDefaultPosition, wxDefaultSize, wxBORDER_NONE|wxTAB_TRAVERSAL, _T("ID_PANEL1"));
    StatusBarSizer = new wxGridBagSizer(0, 0);
    StatusBarSizer->Add(8,0,1, wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 0);
    StatusText = new wxStaticText(AUIStatusBar, ID_STATICTEXT6, _("Label"), wxDefaultPosition, wxDefaultSize, 0, _T("ID_STATICTEXT6"));
    StatusBarSizer->Add(StatusText, wxGBPosition(0, 1), wxDefaultSpan, wxALL|wxEXPAND, 2);
    Panel1 = new wxPanel(AUIStatusBar, ID_PANEL5, wxDefaultPosition, wxDefaultSize, wxTAB_TRAVERSAL, _T("ID_PANEL5"));
    Panel1->SetMinSize(wxDLG_UNIT(AUIStatusBar,wxSize(100,-1)));
    GaugeSizer = new wxFlexGridSizer(1, 1, 0, 0);
    GaugeSizer->AddGrowableCol(0);
    ProgressBar = new wxGauge(Panel1, ID_GAUGE1, 100, wxDefaultPosition, wxDLG_UNIT(Panel1,wxSize(100,-1)), 0, wxDefaultValidator, _T("ID_GAUGE1"));
    GaugeSizer->Add(ProgressBar, 0, wxEXPAND, 0);
    Panel1->SetSizer(GaugeSizer);
    StatusBarSizer->Add(Panel1, wxGBPosition(0, 2), wxDefaultSpan, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 0);
    FileNameText = new wxStaticText(AUIStatusBar, ID_STATICTEXT7, _("Label"), wxDefaultPosition, wxDefaultSize, 0, _T("ID_STATICTEXT7"));
    StatusBarSizer->Add(FileNameText, wxGBPosition(0, 3), wxDefaultSpan, wxALL|wxEXPAND, 2);
    StatusBarSizer->AddGrowableRow(0);
    AUIStatusBar->SetSizer(StatusBarSizer);
    MainAuiManager->AddPane(AUIStatusBar, wxAuiPaneInfo().Name(_T("Status Bar")).DefaultPane().Caption(_("Status bar")).CaptionVisible(false).CloseButton(false).Bottom().DockFixed().Dockable(false).Floatable(false).FloatingPosition(wxPoint(0,0)).FloatingSize(wxSize(0,0)).Movable(false).PaneBorder(false));
    MainAuiManager->Update();
    MenuBar = new wxMenuBar();
    MenuFile = new wxMenu();
    MenuItem3 = new wxMenuItem(MenuFile, ID_NEW_SEQUENCE, _("New Sequence\tCtrl+N"), wxEmptyString, wxITEM_NORMAL);
    MenuItem3->SetBitmap(GetMenuItemBitmapBundle("wxART_NEW"));
    MenuFile->Append(MenuItem3);
    MenuItem_File_Open_Sequence = new wxMenuItem(MenuFile, ID_OPEN_SEQUENCE, _("Open Sequence\tCtrl+O"), wxEmptyString, wxITEM_NORMAL);
    MenuItem_File_Open_Sequence->SetBitmap(GetMenuItemBitmapBundle("wxART_FILE_OPEN"));
    MenuFile->Append(MenuItem_File_Open_Sequence);
    RecentSequencesMenu = new wxMenu();
    MenuItem7 = new wxMenuItem(RecentSequencesMenu, ID_MENUITEM4, _("RECENT1"), wxEmptyString, wxITEM_NORMAL);
    RecentSequencesMenu->Append(MenuItem7);
    MenuFile->Append(ID_MENUITEM_OPENRECENTSEQUENCE, _("Open Recent Sequence"), RecentSequencesMenu, wxEmptyString);
    MenuItem_File_Save = new wxMenuItem(MenuFile, IS_SAVE_SEQ, _("Save\tCtrl+S"), wxEmptyString, wxITEM_NORMAL);
    MenuItem_File_Save->SetBitmap(GetMenuItemBitmapBundle("wxART_FILE_SAVE"));
    MenuFile->Append(MenuItem_File_Save);
    MenuItem_File_Save->Enable(false);
    MenuItem_File_SaveAs_Sequence = new wxMenuItem(MenuFile, ID_SAVE_AS_SEQUENCE, _("Save Sequence As"), wxEmptyString, wxITEM_NORMAL);
    MenuItem_File_SaveAs_Sequence->SetBitmap(GetMenuItemBitmapBundle("wxART_FILE_SAVE_AS"));
    MenuFile->Append(MenuItem_File_SaveAs_Sequence);
    MenuItem_File_Close_Sequence = new wxMenuItem(MenuFile, ID_CLOSE_SEQ, _("Close Sequence"), wxEmptyString, wxITEM_NORMAL);
    MenuFile->Append(MenuItem_File_Close_Sequence);
    MenuItem_File_Close_Sequence->Enable(false);
    MenuFile->AppendSeparator();
    MenuItem61 = new wxMenuItem(MenuFile, wxID_PREFERENCES, _("Preferences...\tCtrl+,"), wxEmptyString, wxITEM_NORMAL);
    MenuFile->Append(MenuItem61);
    Menu_Settings_Sequence = new wxMenuItem(MenuFile, ID_SEQ_SETTINGS, _("Sequence Settings"), wxEmptyString, wxITEM_NORMAL);
    MenuFile->Append(Menu_Settings_Sequence);
    MenuItem_KeyBindings = new wxMenuItem(MenuFile, ID_MNU_KEYBINDINGS, _("Key bindings"), wxEmptyString, wxITEM_NORMAL);
    MenuFile->Append(MenuItem_KeyBindings);
    MenuFile->AppendSeparator();
    MenuItem_File_Export_Video = new wxMenuItem(MenuFile, ID_EXPORT_VIDEO, _("Export House Preview Video"), wxEmptyString, wxITEM_NORMAL);
    MenuFile->Append(MenuItem_File_Export_Video);
    MenuFile->AppendSeparator();
    MenuItem5 = new wxMenuItem(MenuFile, ID_MENUITEM2, _("Select Show Folder"), wxEmptyString, wxITEM_NORMAL);
    MenuItem5->SetBitmap(GetMenuItemBitmapBundle("wxART_FOLDER_OPEN"));
    MenuFile->Append(MenuItem5);
    RecentShowFoldersMenu = new wxMenu();
    MenuItem11 = new wxMenuItem(RecentShowFoldersMenu, ID_MENUITEM8, _("RECENTFOLDER1"), wxEmptyString, wxITEM_NORMAL);
    RecentShowFoldersMenu->Append(MenuItem11);
    MenuFile->Append(ID_MENUITEM_RECENTFOLDERS, _("Recent Show Folders"), RecentShowFoldersMenu, wxEmptyString);
    FavoriteShowFoldersMenu = new wxMenu();
    MenuFile->Append(ID_MENUITEM_FAVFOLDERS, _("Favorite Show Folders"), FavoriteShowFoldersMenu, wxEmptyString);
    MenuItemBackup = new wxMenuItem(MenuFile, ID_FILE_BACKUP, _("Backup\tF10"), wxEmptyString, wxITEM_NORMAL);
    MenuItemBackup->SetBitmap(GetMenuItemBitmapBundle("wxART_HARDDISK"));
    MenuFile->Append(MenuItemBackup);
    MenuItemRestoreBackup = new wxMenuItem(MenuFile, ID_FILE_RESTOREBACKUP, _("Restore Backup"), wxEmptyString, wxITEM_NORMAL);
    MenuFile->Append(MenuItemRestoreBackup);
    mAltBackupMenuItem = new wxMenuItem(MenuFile, ID_FILE_ALTBACKUP, _("Alternate Backup\tF11"), wxEmptyString, wxITEM_NORMAL);
    MenuFile->Append(mAltBackupMenuItem);
    QuitMenuItem = new wxMenuItem(MenuFile, wxID_EXIT, _("Quit\tAlt+F4"), _("Quit the application"), wxITEM_NORMAL);
    QuitMenuItem->SetBitmap(GetMenuItemBitmapBundle("wxART_QUIT"));
    MenuFile->Append(QuitMenuItem);
    MenuBar->Append(MenuFile, _("&File"));
    Menu3 = new wxMenu();
    MenuItem37 = new wxMenuItem(Menu3, wxID_UNDO, _("Undo\tCtrl+Z"), wxEmptyString, wxITEM_NORMAL);
    MenuItem37->SetBitmap(GetMenuItemBitmapBundle("wxART_UNDO"));
    Menu3->Append(MenuItem37);
    MenuItem_REDO = new wxMenuItem(Menu3, wxID_REDO, _("Redo\tCtrl+Y"), wxEmptyString, wxITEM_NORMAL);
    MenuItem_REDO->SetBitmap(GetMenuItemBitmapBundle("wxART_REDO"));
    Menu3->Append(MenuItem_REDO);
    Menu3->AppendSeparator();
    MenuItem34 = new wxMenuItem(Menu3, wxID_CUT, _("Cut\tCtrl+X"), wxEmptyString, wxITEM_NORMAL);
    MenuItem34->SetBitmap(GetMenuItemBitmapBundle("wxART_CUT"));
    Menu3->Append(MenuItem34);
    MenuItem35 = new wxMenuItem(Menu3, wxID_COPY, _("Copy\tCtrl+C"), wxEmptyString, wxITEM_NORMAL);
    MenuItem35->SetBitmap(GetMenuItemBitmapBundle("wxART_COPY"));
    Menu3->Append(MenuItem35);
    MenuItem36 = new wxMenuItem(Menu3, wxID_PASTE, _("Paste\tCtrl+V"), wxEmptyString, wxITEM_NORMAL);
    MenuItem36->SetBitmap(GetMenuItemBitmapBundle("wxART_PASTE"));
    Menu3->Append(MenuItem36);
    Menu3->AppendSeparator();
    MenuItemShiftEffectsAndTiming = new wxMenuItem(Menu3, ID_SHIFT_EFFECTS_AND_TIMING, _("Shift Effects And Timing"), _("Use this options to shift all timing and effects in the sequence."), wxITEM_NORMAL);
    Menu3->Append(MenuItemShiftEffectsAndTiming);
    MenuItemShiftEffects = new wxMenuItem(Menu3, ID_SHIFT_EFFECTS, _("Shift Effects"), _("Use this options to shift all effects in the sequence."), wxITEM_NORMAL);
    Menu3->Append(MenuItemShiftEffects);
    MenuItemShiftSelectedEffects = new wxMenuItem(Menu3, ID_MNU_SHIFT_SELECTED_EFFECTS, _("Shift Selected Effects"), wxEmptyString, wxITEM_NORMAL);
    Menu3->Append(MenuItemShiftSelectedEffects);
    Menu3->AppendSeparator();
    MenuItem_ColorReplace = new wxMenuItem(Menu3, ID_MNU_COLOURREPLACE, _("Color Replace"), wxEmptyString, wxITEM_NORMAL);
    Menu3->Append(MenuItem_ColorReplace);
    Menu3->AppendSeparator();
    MenuItem_EffectSymbols = new wxMenuItem(Menu3, ID_MNU_EFFECTSYMBOLS, _("Effect Symbol Library..."), _("Manage reusable effect symbols"), wxITEM_NORMAL);
    Menu3->Append(MenuItem_EffectSymbols);
    MenuItem_ConvertSymbols = new wxMenuItem(Menu3, ID_MNU_CONVERTSYMBOLS, _("Convert All Symbols to Effects"), _("Unlink all effects from symbols for compatibility with older xLights versions"), wxITEM_NORMAL);
    Menu3->Append(MenuItem_ConvertSymbols);
    MenuBar->Append(Menu3, _("&Edit"));
    Menu1 = new wxMenu();
    ActionTestMenuItem = new wxMenuItem(Menu1, ID_MENUITEM13, _("&Test"), wxEmptyString, wxITEM_NORMAL);
    Menu1->Append(ActionTestMenuItem);
    Menu1->AppendSeparator();
    MenuItemCheckSequence = new wxMenuItem(Menu1, ID_MNU_CHECKSEQ, _("C&heck Sequence"), wxEmptyString, wxITEM_NORMAL);
    Menu1->Append(MenuItemCheckSequence);
    MenuItem_CleanupFileLocations = new wxMenuItem(Menu1, ID_MNU_CLEANUPFILE, _("Cleanup File Locations"), _("Moves all files into or under the show folder."), wxITEM_NORMAL);
    Menu1->Append(MenuItem_CleanupFileLocations);
    MenuItem_PackageSequence = new wxMenuItem(Menu1, ID_MNU_PACKAGESEQUENCE, _("Package &Sequence"), wxEmptyString, wxITEM_NORMAL);
    Menu1->Append(MenuItem_PackageSequence);
    MenuItem_DownloadSequences = new wxMenuItem(Menu1, ID_MNU_DOWNLOADSEQUENCES, _("Download Sequences/Lyrics"), wxEmptyString, wxITEM_NORMAL);
    Menu1->Append(MenuItem_DownloadSequences);
    Menu1->AppendSeparator();
    MenuItemBatchRender = new wxMenuItem(Menu1, ID_MENU_BATCH_RENDER, _("&Batch Render"), wxEmptyString, wxITEM_NORMAL);
    Menu1->Append(MenuItemBatchRender);
    MenuItem_FPP_Connect = new wxMenuItem(Menu1, ID_MENU_FPP_CONNECT, _("&FPP Connect"), wxEmptyString, wxITEM_NORMAL);
    Menu1->Append(MenuItem_FPP_Connect);
    MenuItemBulkControllerUpload = new wxMenuItem(Menu1, ID_MNU_BULKUPLOAD, _("Bulk Controller Upload"), wxEmptyString, wxITEM_NORMAL);
    Menu1->Append(MenuItemBulkControllerUpload);
    MenuItemHinksPixExport = new wxMenuItem(Menu1, ID_MENU_HINKSPIX_EXPORT, _("HinksPix Export"), wxEmptyString, wxITEM_NORMAL);
    Menu1->Append(MenuItemHinksPixExport);
    MenuItemRunScript = new wxMenuItem(Menu1, ID_MENU_RUN_SCRIPT, _("Run Scripts"), wxEmptyString, wxITEM_NORMAL);
    Menu1->Append(MenuItemRunScript);
    Menu1->AppendSeparator();
    mExportModelsMenuItem = new wxMenuItem(Menu1, ID_EXPORT_MODELS, _("E&xport Models"), wxEmptyString, wxITEM_NORMAL);
    Menu1->Append(mExportModelsMenuItem);
    MenuItem_ExportEffects = new wxMenuItem(Menu1, ID_MNU_EXPORT_EFFECTS, _("Export &Effects"), wxEmptyString, wxITEM_NORMAL);
    Menu1->Append(MenuItem_ExportEffects);
    MenuItem_ExportControllerConnections = new wxMenuItem(Menu1, ID_MNU_EXPORT_CONTROLLER_CONNECTIONS, _("Export Controller Connections"), wxEmptyString, wxITEM_NORMAL);
    Menu1->Append(MenuItem_ExportControllerConnections);
    Menu1->AppendSeparator();
    MenuItem_ViewLog = new wxMenuItem(Menu1, ID_MENU_VIEW_LOG, _("&View Log"), wxEmptyString, wxITEM_NORMAL);
    Menu1->Append(MenuItem_ViewLog);
    MenuItem38 = new wxMenuItem(Menu1, ID_MENUITEM18, _("&Package Log Files"), _("Packages up current configuration, logs and sequence for reporting a problem to development team."), wxITEM_NORMAL);
    Menu1->Append(MenuItem38);
    MenuItem_PurgeVendorCache = new wxMenuItem(Menu1, iD_MNU_VENDORCACHEPURGE, _("Purge Download Cache"), wxEmptyString, wxITEM_NORMAL);
    Menu1->Append(MenuItem_PurgeVendorCache);
    MenuItem_PurgeRenderCache = new wxMenuItem(Menu1, ID_MNU_PURGERENDERCACHE, _("Purge Render Cache"), wxEmptyString, wxITEM_NORMAL);
    Menu1->Append(MenuItem_PurgeRenderCache);
    MenuItem_CrashXLights = new wxMenuItem(Menu1, ID_MNU_CRASH, _("Crash xLights"), wxEmptyString, wxITEM_NORMAL);
    Menu1->Append(MenuItem_CrashXLights);
    MenuItem_LogRenderState = new wxMenuItem(Menu1, ID_MNU_DUMPRENDERSTATE, _("Log Render State"), wxEmptyString, wxITEM_NORMAL);
    Menu1->Append(MenuItem_LogRenderState);
    Menu1->AppendSeparator();
    MenuItem_Generate2DPath = new wxMenuItem(Menu1, ID_MENU_GENERATE2DPATH, _("Generate 2D Path"), wxEmptyString, wxITEM_NORMAL);
    Menu1->Append(MenuItem_Generate2DPath);
    Menu_GenerateCustomModel = new wxMenuItem(Menu1, ID_MENUITEM_GenerateCustomModel, _("&Generate Custom Model"), wxEmptyString, wxITEM_NORMAL);
    Menu1->Append(Menu_GenerateCustomModel);
    MenuItem_RemapCustom = new wxMenuItem(Menu1, ID_MNU_REMAPCUSTOM, _("Remap Custom Model"), wxEmptyString, wxITEM_NORMAL);
    Menu1->Append(MenuItem_RemapCustom);
    Menu_GenerateAIImage = new wxMenuItem(Menu1, ID_MENUITEM_GenerateAIImage, _("Generate AI Image"), _("Create images using AI - if configured."), wxITEM_NORMAL);
    Menu1->Append(Menu_GenerateAIImage);
    MenuItem_GenerateLyrics = new wxMenuItem(Menu1, ID_MNU_GENERATELYRICS, _("Generate &Lyrics From Data"), _("Generate lyric phonemes from data"), wxITEM_NORMAL);
    Menu1->Append(MenuItem_GenerateLyrics);
    MenuItem_GenerateMovingHeadSong = new wxMenuItem(Menu1, ID_MNU_GENERATEMOVINGHEADSONG, _("Generate &Moving Head Effects"), _("Add moving head effects driven by bars and sections timing tracks"), wxITEM_NORMAL);
    Menu1->Append(MenuItem_GenerateMovingHeadSong);
    MenuItemConvert = new wxMenuItem(Menu1, ID_MENUITEM_CONVERT, _("&Convert"), wxEmptyString, wxITEM_NORMAL);
    Menu1->Append(MenuItemConvert);
    MenuItem_PrepareAudio = new wxMenuItem(Menu1, ID_MNU_PREPAREAUDIO, _("Prepare Audio"), wxEmptyString, wxITEM_NORMAL);
    Menu1->Append(MenuItem_PrepareAudio);
    MenuItemUserDict = new wxMenuItem(Menu1, ID_MENU_USER_DICT, _("User Lyric Dictionary"), wxEmptyString, wxITEM_NORMAL);
    Menu1->Append(MenuItemUserDict);
    MenuItemFindShowFolder = new wxMenuItem(Menu1, ID_MENU_FIND_SHOW_FOLDER, _("Search for Show Folders"), wxEmptyString, wxITEM_NORMAL);
    Menu1->Append(MenuItemFindShowFolder);
    MenuBar->Append(Menu1, _("&Tools"));
    MenuView = new wxMenu();
    MenuItem_ViewZoomIn = new wxMenuItem(MenuView, wxID_ZOOM_IN, _("Zoom In"), wxEmptyString, wxITEM_NORMAL);
    MenuView->Append(MenuItem_ViewZoomIn);
    MenuItem_ViewZoomOut = new wxMenuItem(MenuView, wxID_ZOOM_OUT, _("Zoom Out"), wxEmptyString, wxITEM_NORMAL);
    MenuView->Append(MenuItem_ViewZoomOut);
    MenuView->AppendSeparator();
    MenuItemToolbars = new wxMenu();
    MenuItem_ShowACRamps = new wxMenuItem(MenuItemToolbars, ID_MNU_SHOWRAMPS, _("Show AC Ramps"), _("Show on effects and twinkle effects as ramps."), wxITEM_CHECK);
    MenuItemToolbars->Append(MenuItem_ShowACRamps);
    MenuItemToolbars->AppendSeparator();
    MenuItem13 = new wxMenuItem(MenuItemToolbars, ID_MENUITEM5, _("Reset Toolbars"), wxEmptyString, wxITEM_NORMAL);
    MenuItemToolbars->Append(MenuItem13);
    MenuView->Append(ID_MENUITEM_TOOLBARS, _("Toolbars"), MenuItemToolbars, wxEmptyString);
    MenuView->AppendSeparator();
    MenuItemPerspectives = new wxMenu();
    MenuItemViewSavePerspective = new wxMenuItem(MenuItemPerspectives, ID_MENUITEM_SAVE_PERSPECTIVE, _("Save Current"), wxEmptyString, wxITEM_NORMAL);
    MenuItemPerspectives->Append(MenuItemViewSavePerspective);
    MenuItemViewSaveAsPerspective = new wxMenuItem(MenuItemPerspectives, ID_MENUITEM_SAVE_AS_PERSPECTIVE, _("Save As New"), wxEmptyString, wxITEM_NORMAL);
    MenuItemPerspectives->Append(MenuItemViewSaveAsPerspective);
    MenuItemLoadEditPerspective = new wxMenuItem(MenuItemPerspectives, ID_MENUITEM_LOAD_PERSPECTIVE, _("Edit/Load"), wxEmptyString, wxITEM_NORMAL);
    MenuItemPerspectives->Append(MenuItemLoadEditPerspective);
    MenuItem_PerspectiveAutosave = new wxMenuItem(MenuItemPerspectives, ID_MNU_PERSPECTIVES_AUTOSAVE, _("Auto Save"), _("Save the current perspective between sessions independent of the show directory."), wxITEM_CHECK);
    MenuItemPerspectives->Append(MenuItem_PerspectiveAutosave);
    MenuItemPerspectives->AppendSeparator();
    MenuView->Append(ID_MENUITEM7, _("Perspectives"), MenuItemPerspectives, wxEmptyString);
    MenuItem18 = new wxMenu();
    MenuItemDisplayElements = new wxMenuItem(MenuItem18, ID_MENUITEM_DISPLAY_ELEMENTS, _("Display Elements"), wxEmptyString, wxITEM_CHECK);
    MenuItem18->Append(MenuItemDisplayElements);
    MenuItemModelPreview = new wxMenuItem(MenuItem18, ID_MENU_TOGGLE_MODEL_PREVIEW, _("Model Preview"), wxEmptyString, wxITEM_CHECK);
    MenuItem18->Append(MenuItemModelPreview);
    MenuItemHousePreview = new wxMenuItem(MenuItem18, ID_MENU_TOGGLE_HOUSE_PREVIEW, _("House Preview"), wxEmptyString, wxITEM_CHECK);
    MenuItem18->Append(MenuItemHousePreview);
    MenuItemEffectSettings = new wxMenuItem(MenuItem18, ID_MENUITEM14, _("Effect Settings"), wxEmptyString, wxITEM_CHECK);
    MenuItem18->Append(MenuItemEffectSettings);
    MenuItemColours = new wxMenuItem(MenuItem18, ID_MENUITEM15, _("Colors"), wxEmptyString, wxITEM_CHECK);
    MenuItem18->Append(MenuItemColours);
    MenuItemLayerBlending = new wxMenuItem(MenuItem18, ID_MENUITEM16, _("Layer Blending"), wxEmptyString, wxITEM_CHECK);
    MenuItem18->Append(MenuItemLayerBlending);
    MenuItemLayerSettings = new wxMenuItem(MenuItem18, ID_MENUITEM9, _("Layer Settings"), wxEmptyString, wxITEM_CHECK);
    MenuItem18->Append(MenuItemLayerSettings);
    MenuItemEffectDropper = new wxMenuItem(MenuItem18, ID_MENUITEM17, _("Effect Dropper"), wxEmptyString, wxITEM_CHECK);
    MenuItem18->Append(MenuItemEffectDropper);
    MenuItemValueCurves = new wxMenuItem(MenuItem18, ID_MNU_VALUECURVES, _("Value Curves"), wxEmptyString, wxITEM_CHECK);
    MenuItem18->Append(MenuItemValueCurves);
    MenuItemColourDropper = new wxMenuItem(MenuItem18, ID_MNU_COLOURDROPPER, _("Color Dropper"), wxEmptyString, wxITEM_CHECK);
    MenuItem18->Append(MenuItemColourDropper);
    MenuItemEffectAssist = new wxMenuItem(MenuItem18, ID_MENUITEM_EFFECT_ASSIST_WINDOW, _("Effect Assist"), wxEmptyString, wxITEM_CHECK);
    MenuItem18->Append(MenuItemEffectAssist);
    MenuItemEffectPresets = new wxMenuItem(MenuItem18, ID_MENUITEM_EFFECT_PRESETS, _("Effect Presets"), wxEmptyString, wxITEM_CHECK);
    MenuItem18->Append(MenuItemEffectPresets);
    MenuItemSelectEffect = new wxMenuItem(MenuItem18, ID_MENUITEM_SELECT_EFFECT, _("Select Effects"), wxEmptyString, wxITEM_CHECK);
    MenuItem18->Append(MenuItemSelectEffect);
    MenuItemSearchEffects = new wxMenuItem(MenuItem18, ID_MENUITEM_SEARCH_EFFECTS, _("Search Effects"), wxEmptyString, wxITEM_CHECK);
    MenuItem18->Append(MenuItemSearchEffects);
    MenuItemVideoPreview = new wxMenuItem(MenuItem18, ID_MENUITEM_VIDEOPREVIEW, _("Video Preview"), wxEmptyString, wxITEM_CHECK);
    MenuItem18->Append(MenuItemVideoPreview);
    MenuItemJukebox = new wxMenuItem(MenuItem18, ID_MNU_JUKEBOX, _("Jukebox"), wxEmptyString, wxITEM_CHECK);
    MenuItem18->Append(MenuItemJukebox);
    MenuItemFindData = new wxMenuItem(MenuItem18, ID_MNU_FINDDATA, _("Find Effect Data"), wxEmptyString, wxITEM_CHECK);
    MenuItem18->Append(MenuItemFindData);
    MenuItem18->AppendSeparator();
    MenuItem1 = new wxMenu();
    MenuItem_SD_HP = new wxMenuItem(MenuItem1, ID_MNU_SUPPRESSDOCK_HP, _("House Preview"), wxEmptyString, wxITEM_CHECK);
    MenuItem1->Append(MenuItem_SD_HP);
    MenuItem_SD_MP = new wxMenuItem(MenuItem1, ID_MNU_SUPPRESSDOCK_MP, _("Model Preview"), wxEmptyString, wxITEM_CHECK);
    MenuItem1->Append(MenuItem_SD_MP);
    MenuItem18->Append(ID_MENUITEM3, _("Suppress Dock"), MenuItem1, wxEmptyString);
    MenuItem26 = new wxMenuItem(MenuItem18, ID_MENUITEM_WINDOWS_PERSPECTIVE, _("Perspectives"), wxEmptyString, wxITEM_NORMAL);
    MenuItem18->Append(MenuItem26);
    MenuItem21 = new wxMenuItem(MenuItem18, ID_MENUITEM_WINDOWS_DOCKALL, _("Dock All"), wxEmptyString, wxITEM_NORMAL);
    MenuItem18->Append(MenuItem21);
    MenuItem33 = new wxMenuItem(MenuItem18, ID_MENUITEM11, _("Reset to Defaults"), wxEmptyString, wxITEM_NORMAL);
    MenuItem18->Append(MenuItem33);
    MenuView->Append(ID_MENUITEM10, _("Windows"), MenuItem18, wxEmptyString);
    MenuBar->Append(MenuView, _("&View"));
    AudioMenu = new wxMenu();
    MenuItem8 = new wxMenuItem(AudioMenu, ID_PLAY_FULL, _("Play Full Speed"), wxEmptyString, wxITEM_RADIO);
    AudioMenu->Append(MenuItem8);
    MenuItem39 = new wxMenuItem(AudioMenu, ID_MNU_1POINT5SPEED, _("Play 1.5x Speed"), wxEmptyString, wxITEM_RADIO);
    AudioMenu->Append(MenuItem39);
    MenuItem49 = new wxMenuItem(AudioMenu, ID_MN_2SPEED, _("Play 2x Speed"), wxEmptyString, wxITEM_RADIO);
    AudioMenu->Append(MenuItem49);
    MenuItem50 = new wxMenuItem(AudioMenu, ID_MNU_3SPEED, _("Play 3x Speed"), wxEmptyString, wxITEM_RADIO);
    AudioMenu->Append(MenuItem50);
    MenuItem51 = new wxMenuItem(AudioMenu, ID_MNU_4SPEED, _("Play 4x Speed"), wxEmptyString, wxITEM_RADIO);
    AudioMenu->Append(MenuItem51);
    MenuItem9 = new wxMenuItem(AudioMenu, ID_PLAY_3_4, _("Play 3/4 Speed"), wxEmptyString, wxITEM_RADIO);
    AudioMenu->Append(MenuItem9);
    MenuItem30 = new wxMenuItem(AudioMenu, ID_PLAY_1_2, _("Play 1/2 Speed"), wxEmptyString, wxITEM_RADIO);
    AudioMenu->Append(MenuItem30);
    MenuItem31 = new wxMenuItem(AudioMenu, ID_PLAY_1_4, _("Play 1/4 Speed"), wxEmptyString, wxITEM_RADIO);
    AudioMenu->Append(MenuItem31);
    AudioMenu->AppendSeparator();
    MenuItem_LoudVol = new wxMenuItem(AudioMenu, ID_MNU_LOUDVOLUME, _("Loud"), wxEmptyString, wxITEM_RADIO);
    AudioMenu->Append(MenuItem_LoudVol);
    MenuItem_MedVol = new wxMenuItem(AudioMenu, ID_MNU_MEDVOLUME, _("Medium"), wxEmptyString, wxITEM_RADIO);
    AudioMenu->Append(MenuItem_MedVol);
    MenuItem_QuietVol = new wxMenuItem(AudioMenu, ID_MNU_QUIET, _("Quiet"), wxEmptyString, wxITEM_RADIO);
    AudioMenu->Append(MenuItem_QuietVol);
    MenuItem_VQuietVol = new wxMenuItem(AudioMenu, ID_MNU_SUPERQUIET, _("Very Quiet"), wxEmptyString, wxITEM_RADIO);
    AudioMenu->Append(MenuItem_VQuietVol);
    MenuItem_SilentVol = new wxMenuItem(AudioMenu, ID_MNU_SILENT, _("Silent"), wxEmptyString, wxITEM_RADIO);
    AudioMenu->Append(MenuItem_SilentVol);
    MenuBar->Append(AudioMenu, _("&Audio"));
    Menu2 = new wxMenu();
    MenuItem_ImportEffects = new wxMenuItem(Menu2, ID_IMPORT_EFFECTS, _("Import Effects"), wxEmptyString, wxITEM_NORMAL);
    Menu2->Append(MenuItem_ImportEffects);
    ImportFromOriginalMenu = new wxMenu();
    Menu2->Append(ID_IMPORT_FROM_ORIGINAL, _("Open Original File"), ImportFromOriginalMenu, wxEmptyString);
    MenuBar->Append(Menu2, _("&Import"));
    MenuHelp = new wxMenu();
    MenuItem_FindCommand = new wxMenuItem(MenuHelp, ID_MNU_FIND_COMMAND, _("Find a Command..."), _("Search every menu command and effect by name"), wxITEM_NORMAL);
    MenuHelp->Append(MenuItem_FindCommand);
    MenuItem_TOD = new wxMenuItem(MenuHelp, ID_MNU_TOD, _("Tip of the Day"), wxEmptyString, wxITEM_NORMAL);
    MenuHelp->Append(MenuItem_TOD);
    MenuItem_UserManual = new wxMenuItem(MenuHelp, ID_MNU_MANUAL, _("User Manual"), wxEmptyString, wxITEM_NORMAL);
    MenuHelp->Append(MenuItem_UserManual);
    MenuItem_Zoom = new wxMenuItem(MenuHelp, ID_MNU_ZOOM, _("Zoom Room Help"), _("Access the free Zoom Room for Help"), wxITEM_NORMAL);
    MenuHelp->Append(MenuItem_Zoom);
    MenuItem_ShowKeyBindings = new wxMenuItem(MenuHelp, ID_MENUITEM1, _("Key Bindings"), wxEmptyString, wxITEM_NORMAL);
    MenuHelp->Append(MenuItem_ShowKeyBindings);
    MenuItem4 = new wxMenuItem(MenuHelp, idMenuHelpContent, _("Content\tF1"), wxEmptyString, wxITEM_NORMAL);
    MenuHelp->Append(MenuItem4);
    MenuItem_Help_Forum = new wxMenuItem(MenuHelp, ID_MENU_HELP_FORMUM, _("Forum"), wxEmptyString, wxITEM_NORMAL);
    MenuHelp->Append(MenuItem_Help_Forum);
    MenuItem_VideoTutorials = new wxMenuItem(MenuHelp, ID_MNU_VIDEOS, _("Video Tutorials"), wxEmptyString, wxITEM_NORMAL);
    MenuHelp->Append(MenuItem_VideoTutorials);
    MenuItem_Help_Download = new wxMenuItem(MenuHelp, ID_MENU_HELP_DOWNLOAD, _("Download"), wxEmptyString, wxITEM_NORMAL);
    MenuHelp->Append(MenuItem_Help_Download);
    MenuItem_Help_ReleaseNotes = new wxMenuItem(MenuHelp, ID_MNU_HELP_RELEASE_NOTES, _("Release Notes"), wxEmptyString, wxITEM_NORMAL);
    MenuHelp->Append(MenuItem_Help_ReleaseNotes);
    MenuItem_Help_Isue_Tracker = new wxMenuItem(MenuHelp, ID_MENU_HELP_ISSUE, _("Issue Tracker"), wxEmptyString, wxITEM_NORMAL);
    MenuHelp->Append(MenuItem_Help_Isue_Tracker);
    MenuItem_Help_Facebook = new wxMenuItem(MenuHelp, ID_MENU_HELP_FACEBOOK, _("Facebook"), wxEmptyString, wxITEM_NORMAL);
    MenuHelp->Append(MenuItem_Help_Facebook);
    MenuItem_Donate = new wxMenuItem(MenuHelp, ID_MNU_DONATE, _("Donate"), _("Donate to the xLights project."), wxITEM_NORMAL);
    MenuHelp->Append(MenuItem_Donate);
    MenuItem_Update = new wxMenuItem(MenuHelp, ID_MNU_UPDATE, _("Check for Updates"), _("Check for newer xLights updates"), wxITEM_NORMAL);
    MenuHelp->Append(MenuItem_Update);
    MenuItem_Update->Enable(false);
    MenuItem2 = new wxMenuItem(MenuHelp, wxID_ABOUT, _("About"), _("Show info about this application"), wxITEM_NORMAL);
    MenuHelp->Append(MenuItem2);
    MenuBar->Append(MenuHelp, _("&Help"));
    SetMenuBar(MenuBar);
    OutputTimer.SetOwner(this, ID_TIMER_OutputTimer);
    OutputTimer.SetName("OutputTimer");
    AutoSaveTimer.SetOwner(this, ID_TIMER_AutoSave);
    EffectSettingsTimer.SetOwner(this, ID_TIMER_EFFECT_SETTINGS);
    RenderStatusTimer.SetOwner(this, ID_TIMER_RENDERSTATUS);
    RenderStatusTimer.Start(100, false);

    Connect(ID_AUITOOLBAR_OPENSHOW, wxEVT_COMMAND_TOOL_CLICKED, (wxObjectEventFunction)&xLightsFrame::OnMenuOpenFolderSelected);
    Connect(ID_AUITOOLBAR_NEWSEQUENCE, wxEVT_COMMAND_TOOL_CLICKED, (wxObjectEventFunction)&xLightsFrame::OnButtonNewSequenceClick);
    Connect(ID_AUITOOLBAR_OPEN, wxEVT_COMMAND_TOOL_CLICKED, (wxObjectEventFunction)&xLightsFrame::OnBitmapButtonOpenSeqClick);
    Connect(ID_AUITOOLBAR_SAVE, wxEVT_COMMAND_TOOL_CLICKED, (wxObjectEventFunction)&xLightsFrame::OnBitmapButtonSaveSeqClick);
    Connect(ID_AUITOOLBAR_SAVEAS, wxEVT_COMMAND_TOOL_CLICKED, (wxObjectEventFunction)&xLightsFrame::OnButtonClickSaveAs);
    Connect(ID_AUITOOLBAR_RENDERALL, wxEVT_COMMAND_TOOL_CLICKED, (wxObjectEventFunction)&xLightsFrame::OnAuiToolBarItemRenderAllClick);
    Connect(ID_AUITOOLBAR_PLAY_NOW, wxEVT_COMMAND_TOOL_CLICKED, (wxObjectEventFunction)&xLightsFrame::OnAuiToolBarItemPlayButtonClick);
    Connect(ID_AUITOOLBAR_PAUSE, wxEVT_COMMAND_TOOL_CLICKED, (wxObjectEventFunction)&xLightsFrame::OnAuiToolBarItemPauseButtonClick);
    Connect(ID_AUITOOLBAR_STOP, wxEVT_COMMAND_TOOL_CLICKED, (wxObjectEventFunction)&xLightsFrame::OnAuiToolBarItemStopClick);
    Connect(ID_AUITOOLBAR_FIRST_FRAME, wxEVT_COMMAND_TOOL_CLICKED, (wxObjectEventFunction)&xLightsFrame::OnAuiToolBarFirstFrameClick);
    Connect(ID_AUITOOLBAR_LAST_FRAME, wxEVT_COMMAND_TOOL_CLICKED, (wxObjectEventFunction)&xLightsFrame::OnAuiToolBarLastFrameClick);
    Connect(ID_AUITOOLBAR_REPLAY_SECTION, wxEVT_COMMAND_TOOL_CLICKED, (wxObjectEventFunction)&xLightsFrame::OnAuiToolBarItemReplaySectionClick);
    Connect(ID_CHECKBOX_LIGHT_OUTPUT, wxEVT_COMMAND_TOOL_CLICKED, (wxObjectEventFunction)&xLightsFrame::OnCheckBoxLightOutputClick);
    Connect(ID_AUITOOLBARITEM2, wxEVT_COMMAND_TOOL_CLICKED, (wxObjectEventFunction)&xLightsFrame::ShowHideEffectSettingsWindow);
    Connect(ID_AUITOOLBARITEM5, wxEVT_COMMAND_TOOL_CLICKED, (wxObjectEventFunction)&xLightsFrame::ShowHideColorWindow);
    Connect(ID_AUITOOLBARITEM7, wxEVT_COMMAND_TOOL_CLICKED, (wxObjectEventFunction)&xLightsFrame::ShowHideBufferSettingsWindow);
    Connect(ID_AUITOOLBARITEM3, wxEVT_COMMAND_TOOL_CLICKED, (wxObjectEventFunction)&xLightsFrame::ShowHideLayerBlendingWindow);
    Connect(ID_TOGGLE_MODEL_PREVIEW, wxEVT_COMMAND_TOOL_CLICKED, (wxObjectEventFunction)&xLightsFrame::ShowHideModelPreview);
    Connect(ID_TOGGLE_HOUSE_PREVIEW, wxEVT_COMMAND_TOOL_CLICKED, (wxObjectEventFunction)&xLightsFrame::ShowHideHousePreview);
    Connect(ID_AUITOOLBARITEM6, wxEVT_COMMAND_TOOL_CLICKED, (wxObjectEventFunction)&xLightsFrame::ShowHideDisplayElementsWindow);
    Connect(ID_AUITOOLBARITEM8, wxEVT_COMMAND_TOOL_CLICKED, (wxObjectEventFunction)&xLightsFrame::OnAuiToolBarItemShowHideEffects);
    Connect(ID_AUITOOLBARITEM9, wxEVT_COMMAND_TOOL_CLICKED, (wxObjectEventFunction)&xLightsFrame::ShowHideEffectAssistWindow);
    Connect(ID_AUITOOLBARITEM10, wxEVT_COMMAND_TOOL_CLICKED, (wxObjectEventFunction)&xLightsFrame::ShowHideSelectEffectsWindow);
    Connect(ID_PASTE_BY_TIME, wxEVT_COMMAND_TOOL_CLICKED, (wxObjectEventFunction)&xLightsFrame::OnAuiToolBarItemPasteByTimeClick);
    Connect(ID_PASTE_BY_CELL, wxEVT_COMMAND_TOOL_CLICKED, (wxObjectEventFunction)&xLightsFrame::OnAuiToolBarItemPasteByCellClick);
    Connect(ID_AUITOOLBARITEM_ACDISABLED, wxEVT_COMMAND_TOOL_CLICKED, (wxObjectEventFunction)&xLightsFrame::OnAC_DisableClick);
    Connect(ID_AUITOOLBARITEM_ACSELECT, wxEVT_COMMAND_TOOL_CLICKED, (wxObjectEventFunction)&xLightsFrame::OnAC_SelectClick);
    Connect(ID_AUITOOLBARITEM_ACOFF, wxEVT_COMMAND_TOOL_CLICKED, (wxObjectEventFunction)&xLightsFrame::OnAC_OffClick);
    Connect(ID_AUITOOLBARITEM_ACON, wxEVT_COMMAND_TOOL_CLICKED, (wxObjectEventFunction)&xLightsFrame::OnAC_OnClick);
    Connect(ID_AUITOOLBARITEM_ACSHIMMER, wxEVT_COMMAND_TOOL_CLICKED, (wxObjectEventFunction)&xLightsFrame::OnAC_ShimmerClick);
    Connect(ID_AUITOOLBARITEM_ACTWINKLE, wxEVT_COMMAND_TOOL_CLICKED, (wxObjectEventFunction)&xLightsFrame::OnAC_TwinkleClick);
    Connect(ID_AUITOOLBARITEM_ACINTENSITY, wxEVT_COMMAND_TOOL_CLICKED, (wxObjectEventFunction)&xLightsFrame::OnAC_IntensityClick);
    Connect(ID_AUITOOLBARITEM_ACRAMPUP, wxEVT_COMMAND_TOOL_CLICKED, (wxObjectEventFunction)&xLightsFrame::OnAC_RampUpClick);
    Connect(ID_AUITOOLBARITEM_ACRAMPDOWN, wxEVT_COMMAND_TOOL_CLICKED, (wxObjectEventFunction)&xLightsFrame::OnAC_RampDownClick);
    Connect(ID_AUITOOLBARITEM_ACRAMPUPDOWN, wxEVT_COMMAND_TOOL_CLICKED, (wxObjectEventFunction)&xLightsFrame::OnAC_RampUpDownClick);
    Connect(ID_CHOICE_PARM1, wxEVT_COMMAND_CHOICE_SELECTED, (wxObjectEventFunction)&xLightsFrame::OnChoiceParm1Select);
    Connect(ID_CHOICE_PARM2, wxEVT_COMMAND_CHOICE_SELECTED, (wxObjectEventFunction)&xLightsFrame::OnChoiceParm2Select);
    Connect(ID_AUITOOLBARITEM_ACFILL, wxEVT_COMMAND_TOOL_CLICKED, (wxObjectEventFunction)&xLightsFrame::OnAC_FillClick);
    Connect(ID_AUITOOLBARITEM_ACCASCADE, wxEVT_COMMAND_TOOL_CLICKED, (wxObjectEventFunction)&xLightsFrame::OnAC_CascadeClick);
    Connect(ID_AUITOOLBARITEM_ACFOREGROUND, wxEVT_COMMAND_TOOL_CLICKED, (wxObjectEventFunction)&xLightsFrame::OnAC_ForegroundClick);
    Connect(ID_AUITOOLBARITEM_ACBACKGROUND, wxEVT_COMMAND_TOOL_CLICKED, (wxObjectEventFunction)&xLightsFrame::OnAC_BackgroundClick);
    Connect(ID_AUITOOLBAR_AC, wxEVT_COMMAND_AUITOOLBAR_TOOL_DROPDOWN, (wxObjectEventFunction)&xLightsFrame::OnACToolbarDropdown);
    Connect(wxID_ZOOM_IN, wxEVT_COMMAND_TOOL_CLICKED, (wxObjectEventFunction)&xLightsFrame::OnAuiToolBarItemZoominClick);
    Connect(wxID_ZOOM_OUT, wxEVT_COMMAND_TOOL_CLICKED, (wxObjectEventFunction)&xLightsFrame::OnAuiToolBarItem_ZoomOutClick);
    Connect(ID_AUITOOLBARITEM14, wxEVT_COMMAND_TOOL_CLICKED, (wxObjectEventFunction)&xLightsFrame::OnMenu_Settings_SequenceSelected);
    Connect(ID_AUITOOLBAR_TOOLS_TEST, wxEVT_COMMAND_TOOL_CLICKED, (wxObjectEventFunction)&xLightsFrame::OnActionTestMenuItemSelected);
    Connect(ID_AUITOOLBAR_TOOLS_CHECKSEQUENCE, wxEVT_COMMAND_TOOL_CLICKED, (wxObjectEventFunction)&xLightsFrame::OnMenuItemCheckSequenceSelected);
    Connect(ID_AUITOOLBAR_TOOLS_PACKAGESEQUENCE, wxEVT_COMMAND_TOOL_CLICKED, (wxObjectEventFunction)&xLightsFrame::OnMenuItem_PackageSequenceSelected);
    Connect(ID_AUITOOLBAR_TOOLS_BATCHRENDER, wxEVT_COMMAND_TOOL_CLICKED, (wxObjectEventFunction)&xLightsFrame::OnMenuItemBatchRenderSelected);
    Connect(ID_AUITOOLBAR_TOOLS_FPPCONNECT, wxEVT_COMMAND_TOOL_CLICKED, (wxObjectEventFunction)&xLightsFrame::OnMenuItem_FPP_ConnectSelected);
    Connect(ID_AUITOOLBAR_TOOLS_BULKUPLOAD, wxEVT_COMMAND_TOOL_CLICKED, (wxObjectEventFunction)&xLightsFrame::OnMenuItemBulkControllerUploadSelected);
    Connect(ID_AUITOOLBAR_TOOLS_VIEWLOG, wxEVT_COMMAND_TOOL_CLICKED, (wxObjectEventFunction)&xLightsFrame::OnMenuItem_ViewLogSelected);
    Connect(ID_BUTTON3, wxEVT_COMMAND_BUTTON_CLICKED, (wxObjectEventFunction)&xLightsFrame::OnMenuOpenFolderSelected);
    m_mgr->Connect(wxEVT_AUI_PANE_CLOSE, (wxObjectEventFunction)&xLightsFrame::OnPaneClose, NULL, this);
    PanelSequencer->Connect(wxEVT_PAINT, (wxObjectEventFunction)&xLightsFrame::OnPanelSequencerPaint, NULL, this);
    Connect(ID_NOTEBOOK1, wxEVT_COMMAND_AUINOTEBOOK_PAGE_CHANGED, (wxObjectEventFunction)&xLightsFrame::OnNotebook1PageChanged1);
    Connect(ID_NOTEBOOK1, wxEVT_COMMAND_AUINOTEBOOK_PAGE_CHANGING, (wxObjectEventFunction)&xLightsFrame::OnNotebook1PageChanging);
    Connect(ID_NEW_SEQUENCE, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::OnButtonNewSequenceClick);
    Connect(ID_OPEN_SEQUENCE, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::OnMenuItem_File_Open_SequenceSelected);
    Connect(IS_SAVE_SEQ, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::OnMenuItem_File_Save_Selected);
    Connect(ID_SAVE_AS_SEQUENCE, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::OnMenuItem_File_SaveAs_SequenceSelected);
    Connect(ID_CLOSE_SEQ, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::OnMenuItem_File_Close_SequenceSelected);
    Connect(wxID_PREFERENCES, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::OnMenuItemPreferencesSelected);
    Connect(ID_SEQ_SETTINGS, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::OnMenu_Settings_SequenceSelected);
    Connect(ID_MNU_KEYBINDINGS, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::OnMenuItem_KeyBindingsSelected);
    Connect(ID_EXPORT_VIDEO, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::OnMenuItem_File_Export_VideoSelected);
    Connect(ID_MENUITEM2, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::OnMenuOpenFolderSelected);
    Connect(ID_FILE_BACKUP, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::OnMenuItemBackupSelected);
    Connect(ID_FILE_RESTOREBACKUP, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::OnMenuItemRestoreBackupSelected);
    Connect(ID_FILE_ALTBACKUP, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::OnmAltBackupMenuItemSelected);
    Connect(wxID_EXIT, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::OnQuit);
    Connect(ID_SHIFT_EFFECTS_AND_TIMING, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::OnMenuItemShiftEffectsAndTimingSelected);
    Connect(ID_SHIFT_EFFECTS, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::OnMenuItemShiftEffectsSelected);
    Connect(ID_MNU_SHIFT_SELECTED_EFFECTS, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::OnMenuItemShiftSelectedEffectsSelected);
    Connect(ID_MNU_COLOURREPLACE, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::OnMenuItem_ColorReplaceSelected);
    Connect(ID_MENUITEM13, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::OnActionTestMenuItemSelected);
    Connect(ID_MNU_CHECKSEQ, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::OnMenuItemCheckSequenceSelected);
    Connect(ID_MNU_CLEANUPFILE, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::OnMenuItem_CleanupFileLocationsSelected);
    Connect(ID_MNU_PACKAGESEQUENCE, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::OnMenuItem_PackageSequenceSelected);
    Connect(ID_MNU_DOWNLOADSEQUENCES, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::OnMenuItem_DownloadSequencesSelected);
    Connect(ID_MENU_BATCH_RENDER, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::OnMenuItemBatchRenderSelected);
    Connect(ID_MENU_FPP_CONNECT, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::OnMenuItem_FPP_ConnectSelected);
    Connect(ID_MNU_BULKUPLOAD, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::OnMenuItemBulkControllerUploadSelected);
    Connect(ID_MENU_HINKSPIX_EXPORT, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::OnMenuItemHinksPixExportSelected);
    Connect(ID_MENU_RUN_SCRIPT, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::OnMenuItemRunScriptSelected);
    Connect(ID_EXPORT_MODELS, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::OnmExportModelsMenuItemSelected);
    Connect(ID_MNU_EXPORT_EFFECTS, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::OnMenuItem_ExportEffectsSelected);
    Connect(ID_MNU_EXPORT_CONTROLLER_CONNECTIONS, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::OnMenuItem_ExportControllerConnectionsSelected);
    Connect(ID_MENU_VIEW_LOG, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::OnMenuItem_ViewLogSelected);
    Connect(ID_MENUITEM18, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::OnMenuItemPackageDebugFiles);
    Connect(iD_MNU_VENDORCACHEPURGE, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::OnMenuItem_PurgeVendorCacheSelected);
    Connect(ID_MNU_PURGERENDERCACHE, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::OnMenuItem_PurgeRenderCacheSelected);
    Connect(ID_MNU_CRASH, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::OnMenuItem_CrashXLightsSelected);
    Connect(ID_MNU_DUMPRENDERSTATE, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::OnMenuItem_LogRenderStateSelected);
    Connect(ID_MENU_GENERATE2DPATH, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::OnMenuItem_Generate2DPathSelected);
    Connect(ID_MENUITEM_GenerateCustomModel, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::OnMenu_GenerateCustomModelSelected);
    Connect(ID_MNU_REMAPCUSTOM, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::OnMenuItem_RemapCustomSelected);
    Connect(ID_MNU_EFFECTSYMBOLS, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::OnMenuItem_EffectSymbolsSelected);
    Connect(ID_MNU_CONVERTSYMBOLS, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::OnMenuItem_ConvertSymbolsSelected);
    Connect(ID_MENUITEM_GenerateAIImage, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::OnMenuItem_GenerateAIImageSelected);
    Connect(ID_MNU_GENERATELYRICS, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::OnMenuItem_GenerateLyricsSelected);
    Connect(ID_MNU_GENERATEMOVINGHEADSONG, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::OnMenuItem_GenerateMovingHeadSongSelected);
    Connect(ID_MENUITEM_CONVERT, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::OnMenuItemConvertSelected);
    Connect(ID_MNU_PREPAREAUDIO, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::OnMenuItem_PrepareAudioSelected);
    Connect(ID_MENU_USER_DICT, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::OnMenuItemUserDictSelected);
    Connect(ID_MENU_FIND_SHOW_FOLDER, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::OnMenuItemFindShowFolderSelected);
    Connect(wxID_ZOOM_IN, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::OnAuiToolBarItemZoominClick);
    Connect(wxID_ZOOM_OUT, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::OnAuiToolBarItem_ZoomOutClick);
    Connect(ID_MENUITEM5, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::ResetToolbarLocations);
    Connect(ID_MNU_SHOWRAMPS, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::OnMenuItem_ShowACRampsSelected);
    Connect(ID_MENUITEM_SAVE_PERSPECTIVE, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::OnMenuItemViewSavePerspectiveSelected);
    Connect(ID_MENUITEM_SAVE_AS_PERSPECTIVE, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::OnMenuItemViewSaveAsPerspectiveSelected);
    Connect(ID_MENUITEM_LOAD_PERSPECTIVE, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::OnMenuItemLoadEditPerspectiveSelected);
    Connect(ID_MNU_PERSPECTIVES_AUTOSAVE, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::OnMenuItem_PerspectiveAutosaveSelected);
    Connect(ID_MENUITEM_DISPLAY_ELEMENTS, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::ShowHideDisplayElementsWindow);
    Connect(ID_MENU_TOGGLE_MODEL_PREVIEW, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::ShowHideModelPreview);
    Connect(ID_MENU_TOGGLE_HOUSE_PREVIEW, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::ShowHideHousePreview);
    Connect(ID_MENUITEM14, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::ShowHideEffectSettingsWindow);
    Connect(ID_MENUITEM15, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::ShowHideColorWindow);
    Connect(ID_MENUITEM16, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::ShowHideLayerBlendingWindow);
    Connect(ID_MENUITEM9, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::ShowHideBufferSettingsWindow);
    Connect(ID_MENUITEM17, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::ShowHideEffectDropper);
    Connect(ID_MNU_VALUECURVES, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::OnMenuItem_ValueCurvesSelected);
    Connect(ID_MNU_COLOURDROPPER, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::OnMenuItem_ColourDropperSelected);
    Connect(ID_MENUITEM_EFFECT_ASSIST_WINDOW, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::ShowHideEffectAssistWindow);
    Connect(ID_MENUITEM_EFFECT_PRESETS, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::ShowHideEffectPresetsWindow);
    Connect(ID_MENUITEM_SELECT_EFFECT, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::OnMenuItemSelectEffectSelected);
    Connect(ID_MENUITEM_SEARCH_EFFECTS, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::OnMenuItemSearchEffectsSelected);
    Connect(ID_MENUITEM_VIDEOPREVIEW, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::OnMenuItemShowHideVideoPreview);
    Connect(ID_MNU_JUKEBOX, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::OnMenuItem_JukeboxSelected);
    Connect(ID_MNU_FINDDATA, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::OnMenuItemFindDataSelected);
    Connect(ID_MNU_SUPPRESSDOCK_HP, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::OnMenuItem_SuppressDock);
    Connect(ID_MNU_SUPPRESSDOCK_MP, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::OnMenuItem_SuppressDock);
    Connect(ID_MENUITEM_WINDOWS_PERSPECTIVE, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::ShowHidePerspectivesWindow);
    Connect(ID_MENUITEM_WINDOWS_DOCKALL, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::OnMenuDockAllSelected);
    Connect(ID_MENUITEM11, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::ResetWindowsToDefaultPositions);
    Connect(ID_PLAY_FULL, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::SetPlaySpeed);
    Connect(ID_MNU_1POINT5SPEED, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::SetPlaySpeed);
    Connect(ID_MN_2SPEED, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::SetPlaySpeed);
    Connect(ID_MNU_3SPEED, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::SetPlaySpeed);
    Connect(ID_MNU_4SPEED, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::SetPlaySpeed);
    Connect(ID_PLAY_3_4, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::SetPlaySpeed);
    Connect(ID_PLAY_1_2, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::SetPlaySpeed);
    Connect(ID_PLAY_1_4, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::SetPlaySpeed);
    Connect(ID_MNU_LOUDVOLUME, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::OnMenuItem_LoudVolSelected);
    Connect(ID_MNU_MEDVOLUME, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::OnMenuItem_MedVolSelected);
    Connect(ID_MNU_QUIET, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::OnMenuItem_QuietVolSelected);
    Connect(ID_MNU_SUPERQUIET, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::OnMenuItem_VQuietVolSelected);
    Connect(ID_MNU_SILENT, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::OnMenuItem_SilentVolSelected);
    Connect(ID_IMPORT_EFFECTS, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::OnMenuItemImportEffects);
    Connect(ID_MNU_FIND_COMMAND, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::OnCommandPalette);
    Connect(ID_MNU_TOD, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::OnMenuItem_TODSelected);
    Connect(ID_MNU_MANUAL, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::OnMenuItem_UserManualSelected);
    Connect(ID_MNU_ZOOM, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::OnMenuItem_ZoomSelected);
    Connect(ID_MENUITEM1, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::OnMenuItem_ShowKeyBindingsSelected);
    Connect(idMenuHelpContent, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::OnBitmapButtonTabInfoClick);
    Connect(ID_MENU_HELP_FORMUM, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::OnMenuItem_Help_ForumSelected);
    Connect(ID_MNU_VIDEOS, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::OnMenuItem_VideoTutorialsSelected);
    Connect(ID_MENU_HELP_DOWNLOAD, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::OnMenuItem_Help_DownloadSelected);
    Connect(ID_MNU_HELP_RELEASE_NOTES, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::OnMenuItem_Help_ReleaseNotesSelected);
    Connect(ID_MENU_HELP_ISSUE, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::OnMenuItem_Help_Isue_TrackerSelected);
    Connect(ID_MENU_HELP_FACEBOOK, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::OnMenuItem_Help_FacebookSelected);
    Connect(ID_MNU_DONATE, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::OnMenuItem_DonateSelected);
    Connect(ID_MNU_UPDATE, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::OnMenuItem_UpdateSelected);
    Connect(wxID_ABOUT, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::OnAbout);
    Connect(ID_TIMER_OutputTimer, wxEVT_TIMER, (wxObjectEventFunction)&xLightsFrame::OnOutputTimerTrigger);
    Connect(ID_TIMER_AutoSave, wxEVT_TIMER, (wxObjectEventFunction)&xLightsFrame::OnTimer_AutoSaveTrigger);
    Connect(ID_TIMER_EFFECT_SETTINGS, wxEVT_TIMER, (wxObjectEventFunction)&xLightsFrame::OnEffectSettingsTimerTrigger);
    Connect(ID_TIMER_RENDERSTATUS, wxEVT_TIMER, (wxObjectEventFunction)&xLightsFrame::OnRenderStatusTimerTrigger);
    Connect(wxID_ANY, wxEVT_CLOSE_WINDOW, (wxObjectEventFunction)&xLightsFrame::OnClose);
    Connect(wxEVT_CHAR, (wxObjectEventFunction)&xLightsFrame::OnChar);
    //*)

    // Right-click anywhere on the Effects toolbar jumps to Preferences >
    // Toolbars. wxEVT_CONTEXT_MENU (unlike a raw right-click mouse event)
    // propagates up from the individual DragEffectBitmapButton children to
    // this handler when they don't handle it themselves, so one Bind here
    // covers both the toolbar background and its buttons.
    EffectsToolBar->Bind(wxEVT_CONTEXT_MENU, &xLightsFrame::OnEffectsToolBarContextMenu, this);
    BuildToolbarsMenu();

    MainAuiManager->GetPane("Tools Tool Bar").Hide();
    MainAuiManager->Update();

    Notebook1->SetArtProvider(new wxAuiGenericTabArt());

    wxTheApp->Bind(wxEVT_ACTIVATE_APP, &xLightsFrame::OnActivateApp, this);

    auto* config = GetXLightsConfig();
    if (config == nullptr) {
        spdlog::error("Null config ... this wont end well.");
    }

    wxString dir;
    dir.clear();
    bool ok = true;
    bool showDirFromCommandLine = false;
    if (!xLightsApp::showDir.IsNull()) {
        wxString t;
        config->Read("LastDir", &t);

        if (t != xLightsApp::showDir) {
            showDirFromCommandLine = true;
        }
        dir = xLightsApp::showDir;
    } else {
        ok = config->Read("LastDir", &dir);
    }
    spdlog::debug("Show directory {}.", (const char*)dir.c_str());

#ifndef __WXMSW__
    _tod = new TipOfTheDayDialog("", this);
#endif
#if !defined(_DEBUG)
    _fetchTips = !renderOnlyMode && !checkSequenceMode;
    _showStartupTip = !renderOnlyMode && !unattended;
    _startupTipTimer.Bind(wxEVT_TIMER, [this](wxTimerEvent&) { ShowStartupTip(); });
#endif
    Connect(wxEVT_HELP, (wxObjectEventFunction)&xLightsFrame::OnHelp);
    Notebook1->Connect(wxEVT_HELP, (wxObjectEventFunction)&xLightsFrame::OnHelp, 0, this);

    spdlog::debug("xLightsFrame constructor UI code done.");

    StatusBarSizer->GetItem((size_t)0)->SetMinSize(FromDIP(wxSize(8, 0)));
    StatusBarSizer->GetItem(StatusText)->SetBorder(FromDIP(2));
    StatusBarSizer->GetItem(FileNameText)->SetBorder(FromDIP(2));
    // The bar is higher than the text, to have room for the notices' buttons.
    StatusBarSizer->GetItem(StatusText)->SetFlag(wxALL | wxEXPAND | wxALIGN_CENTER_VERTICAL);
    StatusBarSizer->GetItem(FileNameText)->SetFlag(wxALL | wxEXPAND | wxALIGN_CENTER_VERTICAL);

    GaugeSizer->Fit(Panel1);
    GaugeSizer->SetSizeHints(Panel1);
    StatusBarSizer->Fit(AUIStatusBar);
    StatusBarSizer->SetSizeHints(AUIStatusBar);

    LoadDockable();

    Connect(wxID_ANY, wxEVT_CHAR_HOOK, wxKeyEventHandler(xLightsFrame::OnCharHook), nullptr, this);

    // Suppress OSX display of a warning when reading config ... "entry %s appears more than once in group '%s'
    wxLogNull logNo;

    // need to direct these menu items to different places depending on what is active
    Connect(wxID_UNDO, wxEVT_MENU, (wxObjectEventFunction)&xLightsFrame::DoMenuAction);
    Connect(wxID_REDO, wxEVT_MENU, (wxObjectEventFunction)&xLightsFrame::DoMenuAction);
    Connect(wxID_CUT, wxEVT_MENU, (wxObjectEventFunction)&xLightsFrame::DoMenuAction);
    Connect(wxID_COPY, wxEVT_MENU, (wxObjectEventFunction)&xLightsFrame::DoMenuAction);
    Connect(wxID_PASTE, wxEVT_MENU, (wxObjectEventFunction)&xLightsFrame::DoMenuAction);

    SetPanelSequencerLabel("");

    _outputModelManager.SetCallbacks(
        [this]() { CallAfter(&xLightsFrame::DoASAPWork); },
        [this](uint32_t work, const std::string& type, BaseObject* m, const std::string& selectedModel) {
            DoWork(work, type, m, selectedModel);
        });

    mRendering = false;

    _appProgress = std::make_unique<wxAppProgressIndicator>(this);
    _appProgress->SetRange(100);
    _appProgress->Reset();

    {
        std::vector<std::string> allEffectNames;
        allEffectNames.reserve(effectManager.size());
        for (size_t i = 0; i < effectManager.size(); ++i) {
            allEffectNames.push_back(effectManager.GetEffectName(i));
        }
        _effectsToolbarLayout = LoadToolbarLayout(GetXLightsConfig(), "EffectsToolbarLayout", allEffectNames);
    }
    //make sure we read the mIconSize before rebuilding the toolbar
    config->Read("xLightsIconSize", &mIconSize, 16);
    RebuildEffectsToolbar();

    wxToolTip::SetAutoPop(20000); // globally set tooltips stay on screen for a long time - may not work on all platforms per wxWidgets documentation

    SetTitle(xlights_base_name + xlights_qualifier + " (Ver " + GetDisplayVersionString() + ") " + xlights_build_date);

    CheckBoxLightOutput = new AUIToolbarButtonWrapper(PlayToolBar, ID_CHECKBOX_LIGHT_OUTPUT);
    ButtonPasteByTime = new AUIToolbarButtonWrapper(EditToolBar, ID_PASTE_BY_TIME);
    ButtonPasteByCell = new AUIToolbarButtonWrapper(EditToolBar, ID_PASTE_BY_CELL);

    Button_ACDisabled = new AUIToolbarButtonWrapper(ACToolbar, ID_AUITOOLBARITEM_ACDISABLED);
    Button_ACDisabled->SetValue(false);
    Button_ACSelect = new AUIToolbarButtonWrapper(ACToolbar, ID_AUITOOLBARITEM_ACSELECT);
    Button_ACSelect->SetValue(true);
    Button_ACOn = new AUIToolbarButtonWrapper(ACToolbar, ID_AUITOOLBARITEM_ACON);
    Button_ACOn->SetValue(false);
    Button_ACOff = new AUIToolbarButtonWrapper(ACToolbar, ID_AUITOOLBARITEM_ACOFF);
    Button_ACOff->SetValue(false);
    Button_ACTwinkle = new AUIToolbarButtonWrapper(ACToolbar, ID_AUITOOLBARITEM_ACTWINKLE);
    Button_ACTwinkle->SetValue(false);
    Button_ACShimmer = new AUIToolbarButtonWrapper(ACToolbar, ID_AUITOOLBARITEM_ACSHIMMER);
    Button_ACShimmer->SetValue(false);

    Button_ACIntensity = new AUIToolbarButtonWrapper(ACToolbar, ID_AUITOOLBARITEM_ACINTENSITY);
    Button_ACIntensity->SetValue(true);
    Button_ACRampUp = new AUIToolbarButtonWrapper(ACToolbar, ID_AUITOOLBARITEM_ACRAMPUP);
    Button_ACRampUp->SetValue(false);
    Button_ACRampDown = new AUIToolbarButtonWrapper(ACToolbar, ID_AUITOOLBARITEM_ACRAMPDOWN);
    Button_ACRampDown->SetValue(false);
    Button_ACRampUpDown = new AUIToolbarButtonWrapper(ACToolbar, ID_AUITOOLBARITEM_ACRAMPUPDOWN);
    Button_ACRampUpDown->SetValue(false);

    Button_ACFill = new AUIToolbarButtonWrapper(ACToolbar, ID_AUITOOLBARITEM_ACFILL);
    Button_ACFill->SetValue(false);
    Button_ACCascade = new AUIToolbarButtonWrapper(ACToolbar, ID_AUITOOLBARITEM_ACCASCADE);
    Button_ACCascade->SetValue(false);

    Button_ACForeground = new AUIToolbarButtonWrapper(ACToolbar, ID_AUITOOLBARITEM_ACFOREGROUND);
    Button_ACForeground->SetValue(false);
    Button_ACBackground = new AUIToolbarButtonWrapper(ACToolbar, ID_AUITOOLBARITEM_ACBACKGROUND);
    Button_ACBackground->SetValue(false);

    ButtonPasteByTime->SetValue(true);
    ButtonPasteByCell->SetValue(false);
    mResetToolbars = false;
    mRenderOnSave = true;
    mSaveFseqOnSave = true;
    mBackupOnSave = false;
    mBackupOnLaunch = true;
    mSuppressFadeHints = false;
    mSuppressColorWarn = false;
    me131Sync = false;
    mAltBackupDir = "";
    mIconSize = 16;
    _modelHandleSize = 1;
    _crosshairSize = 1;

    _acParm1Intensity = 100;
    _acParm1RampUp = 0;
    _acParm2RampUp = 100;
    _acParm1RampDown = 0;
    _acParm2RampDown = 100;
    _acParm1RampUpDown = 0;
    _acParm2RampUpDown = 100;
    ChoiceParm1->SetStringSelection("100");
    ChoiceParm2->SetStringSelection("100");

    // Who else is editing the layout or controllers in a shared show folder.
    _presenceHint = new wxStaticText(AUIStatusBar, wxID_ANY, wxEmptyString);
    _presenceHint->SetForegroundColour(NoticeOrange());
    _presenceHint->Hide();
    StatusBarSizer->Add(_presenceHint, wxGBPosition(0, 4), wxDefaultSpan, wxALL | wxALIGN_CENTER_VERTICAL, FromDIP(2));
    CreateShowFileBanner();
    _collab = std::make_unique<DesktopCollab>(this);
    _collab->CreateUI(MenuFile, MenuItem_File_Close_Sequence);
    _automationConsent = std::make_unique<DesktopAutomationConsent>(this);
    _automationConsent->CreateUI(Menu1);
    if (_agentBar != nullptr) {
        _agentBar->Hook();
    }
    StatusBarSizer->AddGrowableCol(1, 2);
    StatusBarSizer->AddGrowableCol(3, 1);
    ProgressBar->Connect(wxEVT_LEFT_DOWN, (wxObjectEventFunction)&xLightsFrame::OnProgressBarDoubleClick, nullptr, this);
    ProgressBar->Hide();
    selectedEffectPalette = "";
    selectedEffect = nullptr;
    playStartTime = playEndTime = 0;
    replaySection = false;
    playType = 0;
    playModel = nullptr;
    mLoopAudio = false;
    playSpeed = 1.0;
    playVolume = 100;
    playAnimation = false;
    UnsavedNetworkChanges = false;

    UnsavedRgbEffectsChanges = false;
    UnsavedPresetChanges = false;
    mStoredLayoutGroup = "Default";

    modelsChangeCount = 0;

    spdlog::debug("Config: AppName '{}' Path '{}' Entries {} Groups {} Style {} Vendor {}.",
                      (const char*)config->GetAppName().c_str(),
                      (const char*)config->GetPath().c_str(),
                      (int)config->GetNumberOfEntries(),
                      (int)config->GetNumberOfGroups(),
                      config->GetStyle(),
                      (const char*)config->GetVendorName().c_str());

    xlColourData::INSTANCE.Load(config);
    config->Read("xLightsPlayControlsOnPreview", &_playControlsOnPreview, false);
    spdlog::debug("Play Controls On Preview: {}.", toStr(_playControlsOnPreview));

    config->Read("xLightsShowBaseFolder", &_showBaseShowFolder, false);
    spdlog::debug("Show base show folder controls: {}.", toStr(_showBaseShowFolder));
    SetShowBaseShowFolder(_showBaseShowFolder);

    config->Read("xLightsAutoShowHousePreview", &_autoShowHousePreview, false);
    spdlog::debug("Autoshow House Preview: {}.", toStr(_autoShowHousePreview));

    config->Read("xLightsHousePreviewKeepOnTop", &_housePreviewKeepOnTop, false);
    spdlog::debug("House Preview Keep on Top: {}.", toStr(_housePreviewKeepOnTop));

    config->Read("xLightsZoomMethodToCursor", &_zoomMethodToCursor, true);
    spdlog::debug("Zoom Method To Cursor: {}.", toStr(_zoomMethodToCursor));

    config->Read("xLights3DNavigationStyle", &_navigation3DStyle, 0);
    Set3DNavigationStyle(_navigation3DStyle);
    spdlog::debug("3D Navigation Style: {}.", _navigation3DStyle);

    config->Read("xLightsHidePresetPreview", &_hidePresetPreview, false);
    spdlog::debug("Hide Preset Preview: {}.", toStr(_hidePresetPreview));

    config->Read("xLightsSmallWaveform", &_smallWaveform, false);
    spdlog::debug("Small Waveform: {}.", toStr(_smallWaveform));

    config->Read("xLightsRenderBell", &_renderBellEnabled, false);
    spdlog::debug("Render Bell Enabled: {}.", toStr(_renderBellEnabled));

    config->Read("xLightsPasteAsLayers", &_pasteAsLayers, false);
    spdlog::debug("Paste As Layers: {}.", toStr(_pasteAsLayers));

    config->Read("xLightsModelBlendDefaultOff", &_modelBlendDefaultOff, false);
    spdlog::debug("Model Blend Default Off: {}.", toStr(_modelBlendDefaultOff));

    config->Read("xLightsLowDefinitionRender", &_lowDefinitionRender, false);
    spdlog::debug("Low Defintion Render: {}.", toStr(_lowDefinitionRender));

    config->Read("xLightsSnapToTimingMarks", &_snapToTimingMarks, false);
    spdlog::debug("Snap To Timing Marks: {}.", toStr(_snapToTimingMarks));

    config->Read("xLightsFSEQVersion", &_fseqVersion, 5);
    spdlog::debug("FSEQ Save Version: {}.", _fseqVersion);

    // If upgrading from a version older than 2026.03.3, reset FSEQ version to 5 (V2 ZSTD/sparse)
    wxString prevVersion;
    config->Read("xLightsVersion", &prevVersion, "");
    if (prevVersion.empty() || IsVersionOlder("2026.03.3", prevVersion.ToStdString())) {
        _fseqVersion = 5;
        spdlog::info("Reset FSEQ version to 5 (V2 ZSTD/sparse) due to upgrade from version '{}'.", prevVersion.ToStdString());
    }

    config->Read("xLightsDisableKeyAccelerations", &_disableKeyAcceleration, false);
    spdlog::debug("Disable Key Accelerations: {}.", _disableKeyAcceleration ? "Y": "N");

    int playheadMode = 0;
    config->Read("xLightsPlayheadMode", &playheadMode, 0);
    SetPlayheadMode(playheadMode);
    spdlog::debug("Playhead Mode: {}.", _playheadMode);

    config->Read("xLightsTimelineZooming", &_timelineZooming, 0);
    config->Read("xLightsPlayVolume", &playVolume, 100);
    MenuItem_LoudVol->Check(playVolume == 100);
    MenuItem_MedVol->Check(playVolume == 66);
    MenuItem_QuietVol->Check(playVolume == 33);
    MenuItem_VQuietVol->Check(playVolume == 10);
    MenuItem_SilentVol->Check(playVolume == 0);
    AudioManager::GetAudioManager()->SetGlobalVolume(playVolume);

    wxString randomEffects = "";
    config->Read("xLightsRandomEffects", &randomEffects);
    if (randomEffects.IsEmpty()) {
        for (int i = 0; i < (int)effectManager.size(); i++) {
            if (effectManager[i]->CanBeRandom()) {
                _randomEffectsToUse.Add(effectManager[i]->Name());
            }
        }
        randomEffects = wxJoin(_randomEffectsToUse, ',');
        config->Write("xLightsRandomEffects", randomEffects);
    } else {
        _randomEffectsToUse = wxSplit(randomEffects, ',');
    }

    spdlog::debug("xLightsFrame constructor creating sequencer.");
    ReportLoadStatus(_("Setting up the Sequencer tab..."), 10);

    CreateSequencer();
    UpdateViewMenu();
    // Maximizing a panel hides the other docked ones, but only after this event.
    auto updateLater = [this](wxAuiManagerEvent& event) {
        CallAfter(&xLightsFrame::UpdateViewMenu);
        event.Skip();
    };
    m_mgr->Bind(wxEVT_AUI_PANE_MAXIMIZE, updateLater);
    m_mgr->Bind(wxEVT_AUI_PANE_RESTORE, updateLater);

    spdlog::debug("xLightsFrame constructor sequencer creation done.");

    ReportLoadStatus(_("Setting up the Layout tab..."), 35);
    layoutPanel = new LayoutPanel(PanelPreview, this, PanelSequencer);
    spdlog::debug("LayoutPanel creation done.");
    layoutPanel->LabelDirectoriesFooter->SetToolTip("Click to change the show folder. Shift+click to open it in the file manager.");
    layoutPanel->LabelDirectoriesFooter->SetCursor(wxCursor(wxCURSOR_HAND));
    layoutPanel->LabelDirectoriesFooter->Bind(wxEVT_LEFT_UP,
                             [this](wxMouseEvent& e) {
                                                  if (e.ShiftDown()) {
                                                      wxLaunchDefaultApplication(showDirectory);
                                                  } else {
                                                      OpenShowDirectoriesDialog();
                                                  }
                             });
    FlexGridSizerPreview->Add(layoutPanel, 1, wxALL | wxEXPAND, 5);
    FlexGridSizerPreview->Fit(PanelPreview);
    FlexGridSizerPreview->SetSizeHints(PanelPreview);

    modelPreview = layoutPanel->GetMainPreview();
    spdlog::debug("LayoutPanel setup done.");

    playIcon = wxBitmap(control_play_blue_icon);
    pauseIcon = wxBitmap(control_pause_blue_icon);

    Grid1HasFocus = false; // set this before grid gets any events -DJ

    SetIcons(wxArtProvider::GetIconBundle("xlART_xLights_Icons", wxART_FRAME_ICON));
    spdlog::debug("IconBundle creation done.");

    SetName("xLights");
    if (!wxPersistenceManager::Get().RegisterAndRestore(this)) {
        // First start: the size set above is in pixels and may not fit the screen.
        const wxRect screen = wxDisplay(this).GetClientArea();
        wxSize size = FromDIP(GetSize());
        const bool fillsScreen = size.x >= screen.width && size.y >= screen.height;
        size.DecTo(screen.GetSize());
        SetSize(wxRect(size).CentreIn(screen));
        if (fillsScreen) {
            Maximize();
        }
    }
    spdlog::debug("Window Location Restored.");

    effGridPrevX = 0;
    effGridPrevY = 0;
    mSavedChangeCount = 0;
    mLastAutosaveCount = 0;

    // get list of most recently used directories
    wxString dirmru;
    for (int i = 0; i < MRUD_LENGTH; i++) {
        std::string mru_name = "mru" + std::to_string(i);
        dirmru.clear();
        if (config->Read(mru_name, &dirmru)) {
            if (!dirmru.IsEmpty()) {
                int idx = mruDirectories.Index(dirmru);
                if (idx == wxNOT_FOUND)
                    mruDirectories.Add(dirmru);
            }
        }
        mrud_MenuItem[i] = nullptr;
    }
    for (int i = 0; i < MRUF_LENGTH; i++) {
        mruf_MenuItem[i] = nullptr;
    }
    MenuFile->FindItem(ID_MENUITEM_RECENTFOLDERS)->SetBitmap(GetMenuItemBitmapBundle("wxART_FOLDER_OPEN"));
    MenuFile->FindItem(ID_MENUITEM_FAVFOLDERS)->SetBitmap(GetMenuItemBitmapBundle("wxART_FOLDER_OPEN"));
    RebuildFavoriteShowFoldersMenu();
    MenuFile->FindItem(ID_MENUITEM_OPENRECENTSEQUENCE)->SetBitmap(GetMenuItemBitmapBundle("wxART_FILE_OPEN"));

    spdlog::debug("xLightsFrame constructor loading config.");

    wxString md;

    if (!xLightsApp::mediaDir.IsNull()) {
        md = xLightsApp::mediaDir;
        spdlog::debug("Media directory {}.", (const char*)md.c_str());
        if (!ObtainAccessToURL(md)) {
            std::string mds = md;
            PromptForDirectorySelection("Reselect Media Directory", mds);
        }
        mediaDirectories.push_back(md);
    } else if (config->Read("MediaDir", &md)) {
        wxArrayString entries = wxSplit(md, '|', '\0');
        for (auto& d : entries) {
            std::string dstd = d.ToStdString();
            if (!ObtainAccessToURL(dstd)) {
                PromptForDirectorySelection("Reselect Media Directory", dstd);
            }
            if (std::find(mediaDirectories.begin(), mediaDirectories.end(), dstd) == mediaDirectories.end()) {
                mediaDirectories.push_back(dstd);
            }
        }
    }
    FileUtils::SetFixFileDirectories(mediaDirectories);
    wxString tbData = wxString(config->Read("ToolbarLocations"));
    const int statusBarHeight = std::max(AUIStatusBar->GetSize().GetHeight(), GetStatusBarMinHeight());
    if (tbData.StartsWith(TOOLBAR_SAVE_VERSION)) {
        MainAuiManager->LoadPerspective(ToDisplayScale(tbData.Right(tbData.size() - 5), this, true));
    }
    wxAuiPaneInfo& statusBar = MainAuiManager->GetPane("Status Bar");
    statusBar.MinSize(-1, statusBarHeight).BestSize(statusBar.best_size.x, statusBarHeight);
    MainAuiManager->Update();
    UpdateToolbarsMenu();
    spdlog::debug("Perspectives loaded.");

    config->Read("xLightsBackupSubdirectories", &_backupSubfolders, true);
    spdlog::debug("Backup subdirectories: {}.", toStr(_backupSubfolders));

    // Previously `xLightsExcludePresetsPkgSeq` — that option stripped
    // the `<effects>` node from packaged rgbeffects, but presets now
    // live under a different element so the strip was a no-op. Replaced
    // with "Exclude Videos" which covers the legitimate concern
    // (copyright) that the old label was trying to address. Old config
    // value is silently discarded — semantics don't translate.
    config->Read("xLightsExcludeVideosPkgSeq", &_excludeVideosFromPackagedSequences, false);
    spdlog::debug("Exclude Videos From Packaged Sequences: {}.", toStr(_excludeVideosFromPackagedSequences));

    if (!_disablePromptBatchRenderIssues) {
        config->Read("xLightsPromptBatchRenderIssues", &_promptBatchRenderIssues, true);
    }
    spdlog::debug("Prompt for issues during batch render: {}.", toStr(_promptBatchRenderIssues));

    // I was willing to default this off ... but after multiple attempts to sneak this in ... this will default off in windows and if it is changed
    // again it will be totally and permanently disabled in windows.
#ifdef __WXMSW__
    bool defVMR = true;
#else
    bool defVMR = false;
#endif
    config->Read("xLightsIgnoreVendorModelRecommendations2", &_ignoreVendorModelRecommendations, defVMR);
    spdlog::debug("Ignore vendor model recommendations: {}.", toStr(_ignoreVendorModelRecommendations));

    config->Read("xLightsControllerPingInterval", &_controllerPingInterval, 0);
    if (_controllerPingInterval > 0) {
        _pingTimer->Start(_controllerPingInterval * 1000);
    }
    spdlog::debug("Controller ping interval in seconds: {}.", toStr(_controllerPingInterval));

    config->Read("xLightsPurgeDownloadCacheOnStart", &_purgeDownloadCacheOnStart, false);
    spdlog::debug("Purge download cache on start: {}.", toStr(_purgeDownloadCacheOnStart));
    config->Read("xLightsEnablePositionZones", &_enablePositionZones, true);
    SetEnableSFXOutput(config->ReadBool("xLightsEnableSFXOutput", false));
    config->Read("xLightsShowZoneIndicator", &_showZoneIndicator, false);

    // Read before the initial SetDir() call below so the preference is honored on the first show folder load.
    config->Read("xLightsKeybindingsLocation", &_keybindingsLocation, "Show Folder");
    spdlog::debug("Keybindings location: {}.", _keybindingsLocation.ToStdString());

    config->Read("xLightsVideoExportCodec", &_videoExportCodec, "H.264");
    spdlog::debug("Video Export Codec: {}.", (const char*)_videoExportCodec.c_str());

    config->Read("xLightsVideoExportBitrate", &_videoExportBitrate, 0);
    spdlog::debug("Video Export Bitrate: {}.", _videoExportBitrate);

    config->Read("xLightsExcludeAudioPkgSeq", &_excludeAudioFromPackagedSequences, false);
    spdlog::debug("Exclude Audio From Packaged Sequences: {}.", toStr(_excludeAudioFromPackagedSequences));

    config->Read("xLightsShowACRamps", &_showACRamps, false);
    MenuItem_ShowACRamps->Check(_showACRamps);
    spdlog::debug("Show AC Ramps: {}.", toStr(_showACRamps));

    config->Read("xLightsEnableRenderCache", &_enableRenderCache, _("Locked Only"));
    spdlog::debug("Enable Render Cache: {}.", (const char*)_enableRenderCache.c_str());
    _renderCache.Enable(_enableRenderCache);

    config->Read("xLightsRenderCacheMaxSizeMB", &_renderCacheMaximumSizeMB, 20 * 1024);
    spdlog::debug("Render Cache Maximum Size: {}MB.", _renderCacheMaximumSizeMB);
    _renderCache.SetMaximumSizeMB(_renderCacheMaximumSizeMB);

    config->Read("xLightsAutoSavePerspectives", &_autoSavePerspecive, false);
    MenuItem_PerspectiveAutosave->Check(_autoSavePerspecive);
    spdlog::debug("Autosave perspectives: {}.", toStr(_autoSavePerspecive));

    config->Read("xLightsRenderOnSave", &mRenderOnSave, false);
    spdlog::debug("Render on save: {}.", toStr(mRenderOnSave));

    config->Read("xLightsSaveFseqOnSave", &mSaveFseqOnSave, true);
    spdlog::debug("Save Fseq on save: {}.", toStr(mSaveFseqOnSave));

    if (!mSaveFseqOnSave) {
        spdlog::debug("Render on save changed to false, because Save Fseq on save is false.");
        mRenderOnSave = false;
    }

    config->Read("xLightsModelHandleSize", &_modelHandleSize, 1);
    spdlog::debug("Model Handle Size: {}.", _modelHandleSize);

    config->Read("xLightsCrosshairSize", &_crosshairSize, 1);
    spdlog::debug("Group View Crosshair Size: {}.", _crosshairSize);

    config->Read("xLightsBackupOnSave", &mBackupOnSave, false);
    spdlog::debug("Backup on save: {}.", toStr(mBackupOnSave));

    config->Read("xLightsBackupOnLaunch", &mBackupOnLaunch, true);
    spdlog::debug("Backup on launch: {}.", toStr(mBackupOnLaunch));

    config->Read("xLightsSuppressFadeHints", &mSuppressFadeHints, false);
    spdlog::debug("Suppress Transition Hints: {}.", toStr(mSuppressFadeHints));

    config->Read("xLightsSuppressColorWarn", &mSuppressColorWarn, false);
    spdlog::debug("Suppress Color Warning: {}.", toStr(mSuppressColorWarn));

    config->Read("xLightsAltBackupDir", &mAltBackupDir);
    spdlog::debug("Alternate Backup Dir: '{}'.", (const char*)mAltBackupDir.c_str());

    if (_purgeDownloadCacheOnStart) {
        PurgeDownloadCache();
    }

    if (wxDir::Exists(mAltBackupDir)) {
        if (!ObtainAccessToURL(mAltBackupDir, true)) {
            std::string orig = mAltBackupDir;
            PromptForDirectorySelection("Reselect Alternate Backup Directory", orig);
            if (orig != mAltBackupDir) {
                mAltBackupDir = orig;
                config->Write("xLightsAltBackupDir", mAltBackupDir);
            }
        }
        mAltBackupMenuItem->SetHelp(mAltBackupDir);
    } else {
        mAltBackupMenuItem->SetHelp("");
    }

    config->Read("xLightsIconSize", &mIconSize, 16);
    mIconSizePreference = mIconSize;
    SetToolIconSize(mIconSize);
    spdlog::debug("Icon size: {}.", mIconSize);

    config->Read("AutoSaveInterval", &mAutoSaveInterval, 3);
    SetAutoSaveInterval(mAutoSaveInterval);
    spdlog::debug("Autosave interval: {}.", mAutoSaveInterval);

    // Identifies this install's autosaves in a show folder others share.
    {
        wxString storedId;
        config->Read("InstallId", &storedId, "");
        const std::string installId = ShowAutosave::ValidInstallIdOr(storedId.ToStdString());
        if (installId != storedId.ToStdString()) {
            config->Write("InstallId", wxString(installId));
        }
        wxString device = wxGetHostName();
        if (device.empty()) {
            device = wxGetUserId();
        }
        ShowAutosave::SetIdentity(installId, device.ToStdString(), xlights_version_string);

        wxString user = wxGetUserName();
        if (user.empty()) {
            user = wxGetUserId();
        }
        auto& presence = ShowPresencePublisher::Instance();
        presence.SetIdentity(installId, user.ToStdString(), device.ToStdString(), ShowPresence::ThisPlatform(), xlights_version_string);
        // A render-and-exit run is not someone working in the show folder.
        presence.Enable(!_renderMode);
        if (presence.IsEnabled()) {
            _presenceTimer.Bind(wxEVT_TIMER, [this](wxTimerEvent&) { UpdatePresence(); });
            _presenceTimer.Start(10000);
            StartShowFileWatch();
        }
    }

    config->Read("xFadePort", &_xFadePort, 0);
    config->Read("AutomationEditApproval", &_automationApproval, 0);
    config->Read("AutomationAllowNetwork", &_automationAllowNetwork, false);

    // overide ab setting from command line
    if (ab != 0) {
        _xFadePort = ab;
    }

    spdlog::debug("xFadePort: {}.", _xFadePort == 0 ? "Disabled" : ((_xFadePort == 1) ? "A" : "B"));
    StartAutomationListener();

    config->Read("BackupPurgeDays", &BackupPurgeDays, 0);
    spdlog::debug("Backup purge age: {} days.", BackupPurgeDays);

    if (!config->Read("xLightsGridSpacingDIP", &mGridSpacing)) {
        // 2026.24 and older kept the size in pixels of the screen.
        int pixels = 0;
        mGridSpacing = config->Read("xLightsGridSpacing", &pixels) ? GridSpacingFromPixels(pixels) : 16;
    }
    mGridSpacingPreference = mGridSpacing;
    SetGridSpacing(mGridSpacing);
    spdlog::debug("Grid spacing: {}.", mGridSpacing);

    config->Read("xLightsGridIconBackgrounds", &mGridIconBackgrounds, true);
    SetGridIconBackgrounds(mGridIconBackgrounds);
    spdlog::debug("Grid icon backgrounds: {}.", toStr(mGridIconBackgrounds));

    config->Read("xLightsShowAlternateTimingFormat", &mShowAlternateTimingFormat, false);
    SetShowAlternateTimingFormat(mShowAlternateTimingFormat);
    spdlog::debug("Show Alternate Timing Format: {}.", toStr(mShowAlternateTimingFormat));

    config->Read("xLightsGroupEffectIndicator", &mShowGroupEffectIndicator, true);
    SetShowGroupEffectIndicator(mShowGroupEffectIndicator);
    spdlog::debug("Group Effect Indicators: {}.", toStr(mShowGroupEffectIndicator));

    config->Read("xLightsTimingPlayOnDClick", &mTimingPlayOnDClick, true);
    SetTimingPlayOnDClick(mTimingPlayOnDClick);
    spdlog::debug("Timing Play on DClick: {}.", toStr(mTimingPlayOnDClick));

    config->Read("xLightsGridNodeValues", &mGridNodeValues, true);
    SetGridNodeValues(mGridNodeValues);
    spdlog::debug("Grid node values: {}.", toStr(mGridNodeValues));

    config->Read("xLightsEffectAssistMode", &mEffectAssistMode, EFFECT_ASSIST_TOGGLE_MODE);
    if (mEffectAssistMode < 0 || mEffectAssistMode > EFFECT_ASSIST_TOGGLE_MODE) {
        mEffectAssistMode = EFFECT_ASSIST_TOGGLE_MODE;
    }
    tempEffectAssistMode = mEffectAssistMode;
    spdlog::debug("Effect Assist Mode: {}.", mEffectAssistMode);
    if (mEffectAssistMode == EFFECT_ASSIST_ALWAYS_ON) {
        SetEffectAssistWindowState(true);
    } else {
        SetEffectAssistWindowState(false);
    }

    InitEffectsPanel(EffectsPanel1);
    spdlog::debug("Effects panel initialised.");

    _serviceSettingsStore = std::make_unique<WxServiceSettingsStore>();
    {
        wxFileName exePath(wxStandardPaths::Get().GetExecutablePath());
        std::string pluginDir = (exePath.GetPath() + wxFILE_SEP_PATH + "ai_plugins").ToStdString();
        // ServiceManager registers all built-in services (chatGPT,
        // Claude, Ollama, Gemini, GenericClient, plus AppleIntelligence
        // on Apple Silicon) and loads any plugin DLLs in `pluginDir`.
        _serviceManager = std::make_unique<ServiceManager>(_serviceSettingsStore.get(), pluginDir);
    }

    // Helper lambda: convert wxImage to xlImage (handles both alpha and mask transparency)
    auto wxToXl = [](const wxImage& img) -> xlImage {
        return wxImageToXlImage(img);
    };

    // Register WebP animation loader (GIF loading is handled by the core stb_image loader).
    // Before the show folder is loaded, since a model remembers whether its background picture loaded.
    ImageCacheEntry::SetWebPLoader([wxToXl](const uint8_t* data, size_t len, const std::string&) -> AnimatedImageData {
        AnimatedImageData result;
        wxMemoryInputStream stream(data, len);
        std::vector<wxWebPAnimationFrame> frames;
        wxWEBPHandler handler;
        if (handler.LoadAnimation(frames, stream)) {
            for (const auto& frame : frames) {
                result.frames.push_back(wxToXl(frame.image));
                result.frameTimes.push_back(frame.duration);
            }
            if (!frames.empty()) {
                result.width = frames[0].image.GetWidth();
                result.height = frames[0].image.GetHeight();
                result.backgroundColor = xlColor(frames[0].bgColour.Red(), frames[0].bgColour.Green(), frames[0].bgColour.Blue());
            }
        }
        return result;
    });

    starttime = wxDateTime::UNow();
    ResetEffectsXml();
    EnableSequenceControls(true);
    if (ok && !dir.IsEmpty()) {
        ReportLoadStatus(wxString::Format(_("Loading show folder %s..."), dir), 40);
        CloudShowFolderAnswer answer = (renderOnlyMode || unattended) ? CloudShowFolderAnswer::Ready : CheckShowFolderDownloaded(dir, splash);
        if (answer == CloudShowFolderAnswer::Quit) {
            CurrentDir = "";
            wxExit();
            return;
        }
        // A folder picked instead of this one gets the same check before
        // PromptForShowDirectory's own FileExists waits on its files.
        bool quitRequested = false;
        auto checkPickedFolder = [&](const wxString& picked) {
            switch (CheckShowFolderDownloaded(picked, splash)) {
            case CloudShowFolderAnswer::ChooseOther:
                return PickedFolderAction::PickAgain;
            case CloudShowFolderAnswer::Quit:
                quitRequested = true;
                return PickedFolderAction::Abort;
            default:
                return PickedFolderAction::Accept;
            }
        };
        if (answer == CloudShowFolderAnswer::ChooseOther || !SetDir(dir, !showDirFromCommandLine)) {
            CurrentDir = "";
            if (!PromptForShowDirectory(true, dir, checkPickedFolder)) {
                CurrentDir = "";
                splash.Hide();
                if (!quitRequested) {
                    wxMessageBox("Exiting as setting a show folder is not optional.");
                }
                wxExit();
                return;
            }
        } else {
            if (ShowFolderIsInBackup(dir.ToStdString())) {
                DisplayWarning("WARNING: Opening a show folder inside a backup folder. This is generally a very very bad idea.", this);
            }
#ifdef __WXMSW__
            else if (ShowFolderIsInProgramFiles(dir.ToStdString())) {
                DisplayWarning("ERROR: Show folder inside your Program Files folder either just wont work or will cause you security issues.", this);
            }
#endif
        }
    } else {
        if (!OfferDefaultShowDirectory(true)) {
            CurrentDir = "";
            splash.Hide();
            wxMessageBox("Exiting as setting a show folder is not optional.");
            wxExit();
            return;
        }
    }
    ReportLoadStatus(_("Finishing startup..."), 95);

    // This is for keith ... I like my debug version to be distinctive so I can tell it apart from the prior version
#ifndef NDEBUG
    spdlog::debug("xLights Crash Menu item not removed.");
#ifdef _MSC_VER
    if (IsDarkMode()) {
        Notebook1->SetBackgroundColour(wxColour(0x006000));
    } else {
        Notebook1->SetBackgroundColour(*wxGREEN);
    }
#endif
#else
    // only keep the crash option if the special option is set
    if (::Lower(SpecialOptions::GetOption("EnableCrash", "false")) == "false") {
        MenuItem_CrashXLights->GetMenu()->Remove(MenuItem_CrashXLights);
        MenuItem_CrashXLights = nullptr;
        MenuItem_LogRenderState->GetMenu()->Remove(MenuItem_LogRenderState);
        MenuItem_LogRenderState = nullptr;
    } else {
        spdlog::debug("xLights Crash Menu item not removed.");
    }
#endif

#ifdef __WXOSX__
    MenuItem_Update->GetMenu()->Remove(MenuItem_Update);
    MenuItem_Update = nullptr;
#endif

    _valueCurvesPanel->UpdateValueCurveButtons(false);
    _coloursPanel->UpdateColourButtons(false, this);

    MixTypeChanged = true;

    // This is used by xSchedule
    Notebook1->SetLabel("XLIGHTS_NOTEBOOK");

    Notebook1->ChangeSelection(LAYOUTTAB);
    EnableNetworkChanges();

    wxImage::AddHandler(new wxGIFHandler);
    wxImage::AddHandler(new wxWEBPHandler);

    config->Read("xLightse131Sync", &me131Sync, false);
    _outputManager.SetSyncEnabled(me131Sync);
    spdlog::debug("Sync: {}.", toStr(me131Sync));

    // this is no longer used ... as it is now stored in the networks file
    wxString tmpString;
    config->Read("xLightsLocalIP", &tmpString, "");
    if (ip_utils::IsValidLocalIP(tmpString) && tmpString != "") {
        _outputManager.SetGlobalForceLocalIP(tmpString);
        config->DeleteEntry("xLightsLocalIP");
    }

    UpdateACToolbar();
    // Saved sizes can be from another scaling or from the other of light and dark mode.
    // Only now, because UpdateACToolbar() moves toolbars by the change of a saved size.
    FitToolbarPanes();
    MainAuiManager->Update();

    DoBackupPurge();

    // start out with 50ms timer, once we load a file or create a new one, we'll reset
    // to whatever the timing that is selected.   If the timer triggers and is then not
    // needed, it will be turned off later
    OutputTimer.Start(50, wxTIMER_CONTINUOUS);

    // Before the sequence below is opened: opening one starts rendering, and a
    // Text effect needs the text backend to be registered by then.
    bool gpuRendering = true;
    config->Read("xLightsGPURendering", &gpuRendering, true);
    GPURenderUtils::SetEnabled(gpuRendering);
#ifdef __WXMSW__
    // make sure Direct2DRenderer is created on the main thread before the other threads need it
    wxGraphicsRenderer::GetDirect2DRenderer();

    bool bgShaders = false;
    config->Read("xLightsShadersOnBackgroundThreads", &bgShaders, false);
    ShaderEffect::SetBackgroundRender(bgShaders);
#endif

    RegisterPlatformTextDrawingContext();

    // Render jobs suspend and requeue instead of blocking a thread while they
    // wait on overlapping models (plans/render-scheduler.md), so the pool only
    // needs cpu + gpu + slack threads (see RenderEngine::RecommendedPoolSize).
    jobPool.Start(RenderEngine::RecommendedPoolSize());
#ifdef __APPLE__
    StartMemoryPressureMonitor();
#endif

    // -cs opens each sequence itself once startup is done.
    if (!xLightsApp::sequenceFiles.IsEmpty() && !_checkSequenceMode) {
        spdlog::debug("Opening sequence: {}.", (const char*)xLightsApp::sequenceFiles[0].c_str());
        // In -r mode OpenRenderAndSaveSequences reopens and re-renders this same
        // sequence immediately, so reading its fseq here is wasted.
        OpenSequence(xLightsApp::sequenceFiles[0], nullptr, "", _renderMode);
    }

    SetAudioControls();

    UpdateSaveCommands();

#ifdef __WXOSX__
    revertToMenu = new wxMenu;
    revertToMenu->Append(wxID_ANY, "Last Saved");
    revertToMenuItem = MenuFile->Insert(5, ID_MENUITEM_REVERTTO, _("Revert To..."), revertToMenu, wxEmptyString);
    MenuFile->Bind(wxEVT_MENU_OPEN, [&](wxMenuEvent& event) {
        event.Skip();
        if (CurrentSeqXmlFile && CurrentSeqXmlFile->GetSequenceLoaded()) {
            revertToMenuItem->Enable(true);
            while (revertToMenu->GetMenuItemCount() > 1) {
                revertToMenu->Remove(revertToMenu->FindItemByPosition(1));
            }
            for (auto &r : GetFileRevisions(CurrentSeqXmlFile->GetFullPath())) {
                revertToMenu->Append(wxID_ANY, r);
            }
        } else {
            revertToMenuItem->Enable(false);
        }
    });
    revertToMenu->Bind(wxEVT_COMMAND_MENU_SELECTED, [&](wxCommandEvent &event) {
        if (CurrentSeqXmlFile) {
            wxString rev = revertToMenu->GetLabelText(event.GetId());
            std::string origUrl = CurrentSeqXmlFile->GetFullPath();
            std::string newUrl = GetURLForRevision(origUrl, rev);
            if (CloseSequence()) {
                OpenSequence(origUrl, nullptr, newUrl);
            }
            if (newUrl != origUrl) {
                wxRemoveFile(newUrl);
            }
        }
    });


    config->Read("xLightsVideoReaderAccelerated", &_hwVideoAccleration, true);
    VideoReader::SetHardwareAcceleratedVideo(_hwVideoAccleration);
    VideoReader::InitHWAcceleration();


    MenuFile->AppendSeparator();
    const long newInstId = wxNewId();
    wxMenuItem* newInst = new wxMenuItem(MenuFile, newInstId, _("Open New xLights Instance"), wxEmptyString, wxITEM_NORMAL);
    MenuFile->Append(newInst);

    Connect(newInstId, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::OnMenuItem_File_NewXLightsInstance);

    _taskBarIcon = std::make_unique<xlMacDockIcon>(this);
#else
    config->Read("xLightsVideoReaderAccelerated", &_hwVideoAccleration, true);
    config->Read("xLightsVideoReaderRenderer", &_hwVideoRenderer, 0);
    VideoReader::SetHardwareAcceleratedVideo(_hwVideoAccleration);
    VideoReader::SetHardwareRenderType(_hwVideoRenderer);
#endif

    SetupGitMenu();

    ReportLoadStatus(_("Finishing startup..."), 100);
    splash.Hide();

    config->Read("xLightsUserEmail", &_userEmail, "");

    config->Read("xLightsLinkedControllerUpload", &_linkedControllerUpload, "Inputs and Outputs");
    spdlog::debug("Linked controller upload: {}.", (const char*)_linkedControllerUpload.c_str());

    config->Read("xLightsModelRename", &_aliasRenameBehavior, "Always Prompt");
    spdlog::debug("Model Rename Behavior: {}.", (const char*)_aliasRenameBehavior.c_str());

    config->Read("xLightsLayoutDoubleClickAction", &_layoutDoubleClickAction, "Faces/States/Submodels");
    spdlog::debug("Layout double-click action: {}.", (const char*)_layoutDoubleClickAction.c_str());

    _postStartupTimer.Bind(wxEVT_TIMER, [this](wxTimerEvent&) { DoPostStartupCommands(); });
    _postStartupTimer.StartOnce(3000);
    wxIdleEvent::SetMode(wxIDLE_PROCESS_SPECIFIED);

    // The sequence's change count moves in core code, without an event for it.
    SetExtraStyle(GetExtraStyle() | wxWS_EX_PROCESS_IDLE);
    Bind(wxEVT_IDLE, [this](wxIdleEvent& event) {
        UpdateUnsavedMarks();
        event.Skip();
    });

    UpdateLayoutSave();

    if (renderOnlyMode) {
        DisablePromptBatchRenderIssues();
    }

    GetOutputModelManager()->DisableASAPWork(false);

    spdlog::debug("xLightsFrame construction complete.");
}

xLightsFrame::~xLightsFrame()
{
    
    static bool reenter = false;

    if (reenter) {
        spdlog::error("~xLightsFrame re-entered ... this wont end well ... so bailing now.");
        return;
    }
    reenter = true;
    AppCallbacks::SetDisplayMessageCallback(nullptr);
    // make sure we abort any render that is going on or we could crash as things get destroyed
    // however, only wait 2000ms to avoid complete hang on shutdown if a
    // render thread is completely stuck
#ifdef __APPLE__
    StopMemoryPressureMonitor();
#endif
    AbortRender(2000);

    _collab.reset();

    delete _presetModel;
    _presetModel = nullptr;
    delete _presetModelManager;
    _presetModelManager = nullptr;

    AutoSaveTimer.Stop();
    EffectSettingsTimer.Stop();
    OutputTimer.Stop();
    RenderStatusTimer.Stop();
    _presenceTimer.Stop();
    _postStartupTimer.Stop();
    _startupTipTimer.Stop();
    StopShowFileWatch();
    TextDrawingContext::CleanUp();
    EffectIconCache::Clear();

    if (_pingTimer != nullptr) {
        _pingTimer->Stop();
        delete _pingTimer;
        _pingTimer = nullptr;
    }

    if (_automationServer != nullptr) {
        _automationServer->Stop();
        delete _automationServer;
        _automationServer = nullptr;
    }

    selectedEffect = nullptr;
    _outputManager.AllOff();
    _outputManager.StopOutput();
    SetConfigBool("OutputActive", false);

    auto* config = GetXLightsConfig();
    if (mResetToolbars) {
        config->DeleteEntry("ToolbarLocations");
    } else {
        config->Write("ToolbarLocations", TOOLBAR_SAVE_VERSION + WithDisplayScale(MainAuiManager->SavePerspective(), this));
    }
    config->Write("xLightsIconSize", mIconSizePreference);
    SaveToolbarLayout(config, "EffectsToolbarLayout", _effectsToolbarLayout);
    config->Write("xLightsGridSpacingDIP", mGridSpacingPreference);
    config->Write("xLightsGridIconBackgrounds", mGridIconBackgrounds);
    config->Write("xLightsShowAlternateTimingFormat", mShowAlternateTimingFormat);
    config->Write("xLightsGroupEffectIndicator", mShowGroupEffectIndicator);
    config->Write("xLightsTimingPlayOnDClick", mTimingPlayOnDClick);
    config->Write("xLightsGridNodeValues", mGridNodeValues);
    config->Write("xLightsRenderOnSave", mRenderOnSave);
    config->Write("xLightsSaveFseqOnSave", mSaveFseqOnSave);
    config->Write("xLightsBackupSubdirectories", _backupSubfolders);
    config->Write("xLightsExcludeVideosPkgSeq", _excludeVideosFromPackagedSequences);
    if (!_disablePromptBatchRenderIssues) {
        // Off only for this command line run; keep the user's preference.
        config->Write("xLightsPromptBatchRenderIssues", _promptBatchRenderIssues);
    }
    config->Write("xLightsIgnoreVendorModelRecommendations2", _ignoreVendorModelRecommendations);
    config->Write("xLightsControllerPingInterval", _controllerPingInterval);
    config->Write("xLightsPurgeDownloadCacheOnStart", _purgeDownloadCacheOnStart);
    config->Write("xLightsEnablePositionZones", _enablePositionZones);
    config->Write("xLightsEnableSFXOutput", GetEnableSFXOutput());
    config->Write("xLightsShowZoneIndicator", _showZoneIndicator);
    config->Write("xLightsExcludeAudioPkgSeq", _excludeAudioFromPackagedSequences);
    config->Write("xLightsShowACRamps", _showACRamps);
    config->Write("xLightsEnableRenderCache", _enableRenderCache);
    config->Write("xLightsRenderCacheMaxSizeMB", _renderCacheMaximumSizeMB);
    config->Write("xLightsPlayControlsOnPreview", _playControlsOnPreview);
    config->Write("xLightsShowBaseFolder", _showBaseShowFolder);
    config->Write("xLightsAutoShowHousePreview", _autoShowHousePreview);
    config->Write("xLightsZoomMethodToCursor", _zoomMethodToCursor);
    config->Write("xLights3DNavigationStyle", _navigation3DStyle);
    config->Write("xLightsHidePresetPreview", _hidePresetPreview);
    config->Write("xLightsSmallWaveform", _smallWaveform);
    config->Write("xLightsRenderBell", _renderBellEnabled);
    config->Write("xLightsPasteAsLayers", _pasteAsLayers);
    config->Write("xLightsModelBlendDefaultOff", _modelBlendDefaultOff);
    config->Write("xLightsLowDefinitionRender", _lowDefinitionRender);
    config->Write("xLightsTimelineZooming", _timelineZooming);
    config->Write("xLightsPlayheadMode", _playheadMode);
    config->Write("xLightsSnapToTimingMarks", _snapToTimingMarks);
    config->Write("xLightsFSEQVersion", _fseqVersion);
    config->Write("xLightsVersion", xlights_version_string);
    config->Write("xLightsDisableKeyAccelerations", _disableKeyAcceleration);
    config->Write("xLightsAutoSavePerspectives", _autoSavePerspecive);
    config->Write("xLightsBackupOnSave", mBackupOnSave);
    config->Write("xLightsBackupOnLaunch", mBackupOnLaunch);
    config->Write("xLightsSuppressFadeHints", mSuppressFadeHints);
    config->Write("xLightsSuppressColorWarn", mSuppressColorWarn);
    config->Write("xLightse131Sync", me131Sync);
    config->Write("xLightsEffectAssistMode", mEffectAssistMode);
    config->Write("xLightsAltBackupDir", mAltBackupDir);
    config->Write("xFadePort", _xFadePort);
    config->Write("AutomationEditApproval", _automationApproval);
    config->Write("AutomationAllowNetwork", _automationAllowNetwork);
    config->Write("xLightsModelHandleSize", _modelHandleSize);
    config->Write("xLightsCrosshairSize", _crosshairSize);
    config->Write("xLightsPlayVolume", playVolume);
    config->Write("xLightsVideoExportCodec", _videoExportCodec);
    config->Write("xLightsVideoExportBitrate", _videoExportBitrate);

    SaveDockable();

    if (layoutPanel != nullptr) {
        layoutPanel->SaveLayoutPerspective();
        layoutPanel->SaveModelsListColumns();
        if (layoutPanel->GetControllerListPanel() != nullptr) {
            layoutPanel->GetControllerListPanel()->SaveColumnOrder();
        }
    }

    xlColourData::INSTANCE.Save(config);

    // definitely not outputting data anymore
    config->Write("OutputActive", false);

    config->Flush();

    // must call these or the app will crash on exit
    m_mgr->UnInit();
    MainAuiManager->UnInit();

    // unconnect these as the call to DeleteAllPages will cause pages to change and the page numbers to possibly not match
    Disconnect(ID_NOTEBOOK1, wxEVT_COMMAND_AUINOTEBOOK_PAGE_CHANGED, (wxObjectEventFunction)&xLightsFrame::OnNotebook1PageChanged1);
    Disconnect(ID_NOTEBOOK1, wxEVT_COMMAND_AUINOTEBOOK_PAGE_CHANGING, (wxObjectEventFunction)&xLightsFrame::OnNotebook1PageChanging);

    // I still have examples where this crashes ... maybe we should just not delete them
    Notebook1->DeleteAllPages();

    delete m_mgr;
    delete MainAuiManager;

    waitForPingsToComplete();
    _outputManager.DeleteAllControllers();
    ip_utils::shutdownResolvePool();

    if (CurrentSeqXmlFile) {
        delete CurrentSeqXmlFile;
        CurrentSeqXmlFile = nullptr;
    }

    delete CheckBoxLightOutput;
    delete ButtonPasteByTime;
    delete ButtonPasteByCell;

    delete Button_ACDisabled;
    delete Button_ACSelect;
    delete Button_ACOn;
    delete Button_ACOff;
    delete Button_ACTwinkle;
    delete Button_ACShimmer;
    delete Button_ACIntensity;
    delete Button_ACRampUp;
    delete Button_ACRampDown;
    delete Button_ACRampUpDown;
    delete Button_ACFill;
    delete Button_ACCascade;
    delete Button_ACForeground;
    delete Button_ACBackground;
    
#ifndef __WXMSW__
    if (_tod != nullptr)
        delete _tod;
#endif

    //(*Destroy(xLightsFrame)
    //*)

    if (_logfile != nullptr) {
        wxLog::SetActiveTarget(nullptr);
        fclose(_logfile);
        _logfile = nullptr;
        wxLog::SetLogLevel(wxLogLevelValues::wxLOG_Error);
    }

    reenter = false;
}

bool xLightsFrame::IsCheckSequenceOptionDisabledS(const std::string& option)
{
    auto* config = GetXLightsConfig();
    if (config == nullptr) {
        return false;
    }
    bool value = false;
    config->Read("xLightsCS" + option, &value, false);
    return value;
}

void xLightsFrame::SetCheckSequenceOptionDisable(const std::string& option, bool value)
{
    auto* config = GetXLightsConfig();
    if (config != nullptr) {
        config->Write("xLightsCS" + option, value);
    }
}

AudioManager* xLightsFrame::GetCurrentMediaManager() const
{
    if (CurrentSeqXmlFile == nullptr) {
        return nullptr;
    }
    return CurrentSeqXmlFile->GetMedia();
}

AudioManager* xLightsFrame::GetPlaybackAudio() const
{
    if (CurrentSeqXmlFile == nullptr) {
        return nullptr;
    }
    if (mainSequencer != nullptr) {
        int trackIdx = mainSequencer->GetActiveAudioTrackIndex();
        if (trackIdx > 0) {
            AudioManager* alt = CurrentSeqXmlFile->GetAltTrackMedia(trackIdx - 1);
            if (alt != nullptr) {
                return alt;
            }
        }
    }
    return CurrentSeqXmlFile->GetMedia();
}

void xLightsFrame::ReleaseAudio(AudioManager* audio)
{
    if (audio == nullptr || mainSequencer == nullptr) {
        return;
    }
    if (playType != PLAY_TYPE_STOPPED && GetPlaybackAudio() == audio) {
        DoStopSequence();
    }
    if (mainSequencer->PanelWaveForm->GetMedia() == audio) {
        mainSequencer->PanelWaveForm->CloseMedia();
    }
}

// Whenever the open sequence is about to delete an AudioManager, stop whatever
// still uses it. The waveform is reopened on the replacement once the change that
// deleted it has finished, and a render that had to be stopped is restarted.
void xLightsFrame::WatchSequenceAudio(SequenceFile* sf)
{
    sf->SetAudioReleasingCallback([this, sf](AudioManager* audio) {
        int numThreadsAborted = 0;
        AbortRender(60000, &numThreadsAborted);
        ReleaseAudio(audio);
        CallAfter([this, sf, numThreadsAborted]() {
            if (CurrentSeqXmlFile != sf || mainSequencer == nullptr) {
                return;
            }
            if (mainSequencer->PanelWaveForm->GetMedia() == nullptr) {
                if (AudioManager* playback = GetPlaybackAudio(); playback != nullptr) {
                    wxString error;
                    mainSequencer->PanelWaveForm->OpenfileMedia(playback, error);
                }
            }
            if (numThreadsAborted > 0) {
                RenderAll();
            }
        });
    });
}

void xLightsFrame::ReleaseAltAudioTrack(int altIndex, bool removing)
{
    if (CurrentSeqXmlFile == nullptr || mainSequencer == nullptr) {
        return;
    }
    ReleaseAudio(CurrentSeqXmlFile->GetAltTrackMedia(altIndex));
    if (!removing) {
        return;
    }
    Waveform* waveform = mainSequencer->PanelWaveForm;
    int active = waveform->GetActiveAudioTrackIndex();
    int removed = altIndex + 1;
    if (active == removed) {
        waveform->SetActiveAudioTrackIndex(0);
    } else if (active > removed) {
        waveform->SetActiveAudioTrackIndex(active - 1);
    }
}

const std::string& xLightsFrame::GetHeaderInfo(HEADER_INFO_TYPES type) const
{
    static const std::string empty;
    if (CurrentSeqXmlFile == nullptr) {
        return empty;
    }
    return CurrentSeqXmlFile->GetHeaderInfo(type);
}

// ---- UICallbacks implementation ----

void xLightsFrame::ShowMessage(const std::string& message,
                               const std::string& caption) const {
    wxMessageBox(message, caption);
}

bool xLightsFrame::PromptYesNo(const std::string& message,
                               const std::string& caption) const {
    return wxMessageBox(message, caption, wxYES_NO | wxICON_QUESTION) == wxYES;
}

bool xLightsFrame::PromptYesNoAll(const std::string& message,
                                   const std::string& caption,
                                   bool& acceptAll,
                                   bool& rejectAll) const {
    if (acceptAll) return true;
    if (rejectAll) return false;

    wxDialog dlg(const_cast<xLightsFrame*>(this), wxID_ANY, caption,
                 wxDefaultPosition, wxDefaultSize,
                 wxDEFAULT_DIALOG_STYLE | wxCAPTION | wxRESIZE_BORDER);

    auto* outer = new wxBoxSizer(wxVERTICAL);
    auto* messageText = new wxStaticText(&dlg, wxID_ANY, message, wxDefaultPosition, wxDefaultSize, wxST_NO_AUTORESIZE);
    messageText->Wrap(500);
    outer->Add(messageText, 0, wxALL | wxEXPAND, 15);

    auto* btnSizer = new wxStdDialogButtonSizer();
    auto* btnYes    = new wxButton(&dlg, wxID_YES,  "Yes");
    auto* btnYesAll = new wxButton(&dlg, wxID_ANY,  "Yes to All");
    auto* btnNo     = new wxButton(&dlg, wxID_NO,   "No");
    auto* btnNoAll  = new wxButton(&dlg, wxID_ANY,  "No to All");
    btnSizer->Add(btnYes,    0, wxALL, 4);
    btnSizer->Add(btnYesAll, 0, wxALL, 4);
    btnSizer->Add(btnNo,     0, wxALL, 4);
    btnSizer->Add(btnNoAll,  0, wxALL, 4);
    btnSizer->Realize();
    outer->Add(btnSizer, 0, wxALIGN_CENTER | wxBOTTOM, 10);

    dlg.SetSizerAndFit(outer);
    dlg.CenterOnParent();

    int result = wxID_NO;
    btnYes->Bind(wxEVT_BUTTON,    [&](wxCommandEvent&) { result = wxID_YES; dlg.EndModal(wxID_OK); });
    btnYesAll->Bind(wxEVT_BUTTON, [&](wxCommandEvent&) { result = wxID_YES; acceptAll = true; dlg.EndModal(wxID_OK); });
    btnNo->Bind(wxEVT_BUTTON,     [&](wxCommandEvent&) { result = wxID_NO;  dlg.EndModal(wxID_OK); });
    btnNoAll->Bind(wxEVT_BUTTON,  [&](wxCommandEvent&) { result = wxID_NO;  rejectAll = true; dlg.EndModal(wxID_OK); });

    dlg.ShowModal();
    return result == wxID_YES;
}

std::string xLightsFrame::PromptForDirectory(const std::string& message,
                                             const std::string& defaultPath) const {
    wxDirDialog dlg(nullptr, message, defaultPath);
    if (dlg.ShowModal() == wxID_OK) {
        return ToStdString(dlg.GetPath());
    }
    return {};
}

std::string xLightsFrame::PromptForFile(const std::string& message,
                                        const std::string& wildcard,
                                        const std::string& defaultPath) const {
    wxString result = wxFileSelector(message, defaultPath, wxEmptyString,
                                     wxEmptyString, wildcard, wxFD_OPEN);
    return ToStdString(result);
}

long xLightsFrame::PromptForNumber(const std::string& message,
                                   const std::string& caption,
                                   long defaultValue,
                                   long min, long max) const {
    return wxGetNumberFromUser(message, "", caption, defaultValue, min, max);
}

std::string xLightsFrame::PromptForText(const std::string& message,
                                        const std::string& caption,
                                        const std::string& defaultValue) const {
    wxTextEntryDialog ted(const_cast<xLightsFrame*>(this), message, caption, defaultValue);
    if (ted.ShowModal() == wxID_OK) {
        return ted.GetValue().ToStdString();
    }
    return defaultValue;
}

std::vector<std::string> xLightsFrame::ChooseFromList(
    const std::string& prompt,
    const std::vector<std::string>& options) const {
    wxArrayString wxOptions;
    for (const auto& opt : options) {
        wxOptions.push_back(opt);
    }
    OptionChooser dlg(const_cast<xLightsFrame*>(this));
    dlg.SetInstructionText(prompt);
    dlg.SetOptions(wxOptions);
    if (dlg.ShowModal() == wxID_OK) {
        wxArrayString selected;
        dlg.GetSelectedOptions(selected);
        std::vector<std::string> result;
        result.reserve(selected.size());
        for (const auto& s : selected) {
            result.push_back(s.ToStdString());
        }
        return result;
    }
    return {};
}

std::vector<std::string> xLightsFrame::ChooseFromList(
    const std::string& prompt,
    const std::vector<std::string>& options,
    const std::vector<std::string>& preSelected) const {
    wxArrayString wxOptions;
    for (const auto& opt : options) {
        wxOptions.push_back(opt);
    }
    wxArrayString wxPreSelected;
    for (const auto& ps : preSelected) {
        wxPreSelected.push_back(ps);
    }
    CheckboxSelectDialog dlg(const_cast<xLightsFrame*>(this), _("Select Items"), wxOptions, wxPreSelected, prompt);
    if (dlg.ShowModal() == wxID_OK) {
        wxArrayString selected = dlg.GetSelectedItems();
        std::vector<std::string> result;
        result.reserve(selected.size());
        for (const auto& s : selected) {
            result.push_back(s.ToStdString());
        }
        return result;
    }
    return {};
}

UICallbacks::ProgressToken xLightsFrame::BeginProgress(const std::string& message,
                                                       int maximum) {
    auto* dlg = new wxProgressDialog(message, "", maximum, this,
                                     wxPD_APP_MODAL | wxPD_AUTO_HIDE);
    ProgressToken token = _nextProgressToken++;
    _progressDialogs[token] = dlg;
    return token;
}

void xLightsFrame::UpdateProgress(ProgressToken token, int value,
                                  const std::string& newMessage) {
    auto it = _progressDialogs.find(token);
    if (it != _progressDialogs.end()) {
        it->second->Update(value, newMessage);
    }
}

void xLightsFrame::EndProgress(ProgressToken token) {
    auto it = _progressDialogs.find(token);
    if (it != _progressDialogs.end()) {
        delete it->second;
        _progressDialogs.erase(it);
    }
}

void xLightsFrame::OnHelp(wxHelpEvent& event)
{
    // deliberately do nothing
}

void xLightsFrame::DoPostStartupCommands()
{
    
    spdlog::debug("In Post Startup");

    // dont check for updates if batch rendering
    if (!_renderMode && !_checkSequenceMode) {
// Don't bother checking for updates when debugging.
#if !defined(_DEBUG) || defined(SIMULATE_UPGRADE)
#ifndef __WXOSX__
        // Packaged (MSIX/Store/App Installer) builds are updated by Windows, not
        // by the GitHub-download self-updater - skip the automatic check there.
        if (!IsRunningPackaged()) {
            CheckForUpdate(1, true, false);
        }
#endif
#endif
        if (_userEmail == "" && !_unattended)
            CollectUserEmail();
        // Not from the constructor: opening a sequence there writes to the status bar too.
        ShowAutomationPortProblem();
        if (_userEmail != "noone@nowhere.xlights.org")
            spdlog::debug("User email address: <email>{}</email>", (const char*)_userEmail.c_str());

#ifdef __WXMSW__
        int verMaj = -1;
        int verMin = -1;
        wxOperatingSystemId o = wxGetOsVersion(&verMaj, &verMin);
        static bool hasWarned = false;
        if (verMaj < 8 && !hasWarned && !_unattended) {
            hasWarned = true;
            wxMessageBox("Windows 7 has known issues rendering some effects.  Support for Windows 7 may be removed entirely soon.",
                         "Windows Version",
                         wxICON_INFORMATION | wxCENTER | wxOK);
        }
#endif
#ifdef __WXOSX__
        if (!_unattended && hasFullDiskAccess()) {
            wxMessageBox("xLights has been granted \"Full Disk Access\" in System settings.  This is strongly discouraged.",
                         "Full Disk Access Detected",
                         wxICON_INFORMATION | wxCENTER | wxOK);
        }
#endif
    }
    // Not from the constructor: it exits if no show folder is chosen, and
    // nothing waits for the download thread.
    if (_fetchTips) {
#ifdef __WXMSW__
        _tod.PrepTipOfDay(this);
#else
        _tod->PrepTipOfDay(this);
#endif
    }
}

void xLightsFrame::DoMenuAction(wxMenuEvent& evt)
{
    static bool inMenuAction = false;
    if (inMenuAction) {
        return;
    }
    inMenuAction = true;
    wxWindow* w = FindFocus();
    evt.Skip();
    if (w != nullptr && w->GetEventHandler() != nullptr) {
        w->GetEventHandler()->ProcessEventLocally(evt);
    }
    inMenuAction = false;
}

void xLightsFrame::OnQuit(wxCommandEvent& event)
{
    static bool inQuit = false;

    if (inQuit)
        return;

    inQuit = true;

    
    spdlog::info("Quit");
    wxCloseEvent evt;
    if (QuitMenuItem->IsEnabled()) {
        OnClose(evt);
    }

    inQuit = false;
}

void xLightsFrame::InitEffectsPanel(EffectsPanel* panel)
{
    panel->CurrentDir = &CurrentDir;
}

void xLightsFrame::LogPerspective(const wxString& perspective) const
{
    
    wxArrayString entries = wxSplit(perspective, '|');
    for (const auto& it : entries) {
        TraceLog::AddTraceMessage(it.ToStdString());
        spdlog::debug("    {}", (const char*)it.c_str());
    }
}

void xLightsFrame::OnAbout(wxCommandEvent& event)
{
    wxString hdg = wxString::Format(_(L"About xLights\u2122 %s"), GetDisplayVersionString());
    wxString ver = wxString::Format(_("Version: %s\n%s"), GetDisplayVersionString(), wxVERSION_STRING);
#if defined(_MSC_VER)
    ver += wxString::Format("\nVisual C++ %d" ,_MSC_VER);
#endif
#if defined(__clang_version__)
    ver += wxString::Format("\nClang %s", __clang_version__);
#else
#if defined(__GNUC__)//clang also defines this
    ver += wxString::Format("\nGCC %d.%d.%d", __GNUC__, __GNUC_MINOR__, __GNUC_PATCHLEVEL__);
#endif
#endif
    const wxIconBundle icons = wxArtProvider::GetIconBundle("xlART_xLights_Icons", wxART_FRAME_ICON);
    wxBitmap icon, icon2x;
    icon.CopyFromIcon(icons.GetIcon(wxSize(64, 64)));
    icon2x.CopyFromIcon(icons.GetIcon(wxSize(128, 128)));

    AboutDialog dlg(this, hdg, wxBitmapBundle::FromBitmaps(icon, icon2x), ver, XLIGHTS_LICENSE,
                    IsFromAppStore() ? "http://kulplights.com/xlights/eula.html" : "");
    dlg.ShowModal();
}

void xLightsFrame::OnOutputTimerTrigger(wxTimerEvent& event)
{
    PushTraceContext();
    wxTimeSpan ts = wxDateTime::UNow() - starttime;
    long curtime = ts.GetMilliseconds().ToLong();
    bool needTimer = false;
    AddTraceMessage("OutputTimer");
    if (Notebook1 != nullptr) {
        switch (Notebook1->GetSelection()) {
        case NEWSEQUENCER:
            if (playAnimation) {
                needTimer |= TimerRgbSeq(curtime * playSpeed);
            } else {
                needTimer |= TimerRgbSeq(curtime);
            }
            break;
        default:
            if (_outputManager.IsOutputting()) {
                needTimer = true;
                _outputManager.StartFrame(curtime);
                _outputManager.EndFrame();
            }
            // Other participants' edits waiting for a quiet moment render on
            // every tab, not only once the sequencer is shown again.
            needTimer |= RemoteRendersIdle((uint64_t)std::chrono::duration_cast<std::chrono::milliseconds>(
                                               std::chrono::steady_clock::now().time_since_epoch())
                                               .count());
            break;
        }
    }
    if (!needTimer) {
        // printf("Stopping timer\n");
        StopOutputTimer();
    }
    PopTraceContext();
}

void xLightsFrame::OnBitmapButtonTabInfoClick(wxCommandEvent& event)
{
    event.Skip();

    wxString caption, msg;

    switch (Notebook1->GetSelection()) {
    case LAYOUTTAB:
        caption = _("Layout Tab");
        msg = _("Create display elements by clicking on the Models buttons. You can drag your cursor across the preview area to move the element. Don't forget to click the Save button to save your preview!\n\nClick the Open button to select an xLights sequence to be previewed. Note that any xLights sequence can be previewed, not just those created on the Sequencer tab. Click Play to start preview playback. Use the Pause button to stop play, and then the Play button to resume. You can drag the slider that appears across the top of the preview area to move playback to any spot in your sequence. The Stop Now button in the upper left will also stop playback.");
        break;
    case NEWSEQUENCER:
        caption = _("Sequencer Tab");
        msg = _("The Sequencer tab can be used to create RGB sequences. First, create a model of your RGB display element(s) by clicking on the Models button. Then try the different effects and settings until you create something you like. You can save the settings as a preset by clicking the New Preset button. From then on, that preset will be available in the presets drop-down list. You can combine effects by creating a second effect in the Effect 2 area, then choosing a Layering Method. To create a series of effects that will be used in a sequence, click the open file icon to open an xLights sequence. Choose which display elements/models you will use in this sequence. Then click the insert rows icon and type in the start time in seconds when that effect should begin. Rows will automatically sort by start time. To add an effect to the sequence, click on the grid cell in the desired display model column and the desired start time row, then click the Update button. When you are done creating effects for the sequence, click the save icon and the xLights sequence will be updated with the effects you stored in the grid.");
        break;
    default:
        break;
    }
    wxMessageBox(msg, caption, 5L, this);
}

void xLightsFrame::ResetAllSequencerWindows()
{
    wxAuiPaneInfoArray& info = m_mgr->GetAllPanes();
    bool update = false;
    for (size_t x = 0; x < info.size(); x++) {
        if (info[x].IsFloating() && info[x].IsShown()) {
            info[x].Dock();
            update = true;
        }
    }
    if (update) {
        m_mgr->Update();
    }
}

void xLightsFrame::SyncFloatingPanePositions()
{
    if (m_mgr == nullptr) return;
    wxAuiPaneInfoArray& info = m_mgr->GetAllPanes();
    for (size_t x = 0; x < info.size(); x++) {
        if (info[x].IsOk() && info[x].IsFloating() && info[x].frame != nullptr && info[x].frame->IsShown()) {
            info[x].floating_pos = info[x].frame->GetPosition();
            info[x].floating_size = info[x].frame->GetSize();
        }
    }
}

void xLightsFrame::ShowHideAllSequencerWindows(bool show)
{

    // this logging is extra until we find out why this function crashes
    spdlog::debug("xLightsFrame::ShowHideAllSequencerWindows");

    if (m_mgr == nullptr) {
        spdlog::critical("ShowHideAllSequencerWindows m_mgr is null ... nothing to show or hide");
        return;
    }
    SyncFloatingPanePositions();
    wxAuiPaneInfoArray& info = m_mgr->GetAllPanes();
    bool update = false;
    if (show) {
        if (savedPaneShown.size() > 0) {
            spdlog::debug("xLightsFrame::ShowHideAllSequencerWindows - show {} {}", (int)info.size(), (int)savedPaneShown.size());
            for (size_t x = 0; x < info.size(); x++) {
                spdlog::debug("     {}", (const char*)info[x].name.c_str());
                if (info[x].IsOk() &&
                    savedPaneShown.find(info[x].name) != savedPaneShown.end() &&
                    savedPaneShown[info[x].name]) {
                    if (info[x].frame != nullptr) {
                        // Mirror of the Hide() above - restore the pane state too, or
                        // Update() below would immediately re-hide the frame.
                        info[x].Show();
                        info[x].frame->Show();
                        // On macOS, Cocoa repositions native floating frames during
                        // Hide()/Show() cycles. Mark update=true so m_mgr->Update()
                        // reapplies floating_pos/floating_size from the pane info.
                        update = true;
                    }
                }
            }
            savedPaneShown.clear();
        }
    } else {
        savedPaneShown.clear();
        spdlog::debug("xLightsFrame::ShowHideAllSequencerWindows - hide {}", (int)info.size());
        for (size_t x = 0; x < info.size(); x++) {
            spdlog::debug("     {}", (const char*)info[x].name.c_str());
            savedPaneShown[info[x].name] = false;
            if (info[x].IsOk()) {
                if (info[x].frame != nullptr) {
                    if (info[x].IsFloating() && info[x].IsShown()) {
                        savedPaneShown[info[x].name] = true;
                    }
                    info[x].frame->Hide();
                    // Keep the pane's own state in step with the native frame we
                    // just hid. Leaving it marked shown makes the next Update()
                    // (any pane toggle, possibly from another tab) believe every
                    // floating window needs re-showing and repositioning, which
                    // pumps native events back through the manager mid-layout.
                    info[x].Hide();
                }
            } else {
                spdlog::warn("Pane {} was not valid ... ShowHideAllSequencerWindows", x);
            }
        }
    }

    if (update) {
        spdlog::debug("xLightsFrame::ShowHideAllSequencerWindows - update");
        SyncFloatingPanePositions();
        m_mgr->Update();
    }

    // show/hide Layout Previews
    spdlog::debug("xLightsFrame::ShowHideAllSequencerWindows - layout previews");
    for (const auto& [name, grp] : LayoutGroups) {
        if (grp->GetMenuItem() == nullptr) {
            spdlog::critical("ShowHideAllSequencerWindows grp->GetMenuItem() is null ... this is going to crash");
        }
        if (grp->GetMenuItem() && grp->GetMenuItem()->IsChecked()) {
            grp->SetPreviewActive(show);
        }
    }

    // Handle the effect Assist. When hiding, the loop above already hid it with
    // the other panes; applying the mode here would show it again on Layout.
    if (show) {
        if (tempEffectAssistMode == EFFECT_ASSIST_TOGGLE_MODE) {
            if (sEffectAssist->GetPanel() != sEffectAssist->GetDefaultAssistPanel() && sEffectAssist->GetPanel() != nullptr) {
                SetEffectAssistWindowState(true);
            } else {
                SetEffectAssistWindowState(false);
            }
        } else if (tempEffectAssistMode == EFFECT_ASSIST_ALWAYS_ON) {
            SetEffectAssistWindowState(true);
        } else {
            SetEffectAssistWindowState(false);
        }
    }
    UpdateViewMenu();

    spdlog::debug("xLightsFrame::ShowHideAllSequencerWindows - layout previews - done");
}

void xLightsFrame::RecalcModels()
{
    auto logger_work = spdlog::get("work");
    logger_work->debug("        RecalcModels.");

    if (IsExiting())
        return;

    SetCursor(wxCURSOR_WAIT);

    // abort any render as it will crash if the model changes
    AbortRender();
    if (AllModels.RecalcStartChannels()) {
        // Now notify the layout as the model start numbers may have been impacted
        GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_MODELS_REWORK_STARTCHANNELS, "RecalcModels");
        GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_RELOAD_MODELLIST, "RecalcModels");
    }

    SetCursor(wxCURSOR_ARROW);
}

void xLightsFrame::OnNotebook1PageChanging(wxAuiNotebookEvent& event)
{
    static bool isChanging = false;
    if (layoutPanel == nullptr) {
        event.Veto();
        return;
    }

    // In some cases on OSX, the ShowHideAllSequencerWindows can cause this
    // method ot be re-called recursively and thus trigger a stack overflow eventually.
    // If we are already changing, we'll bail.
    if (isChanging) {
        event.Veto();
        return;
    }
    isChanging = true;
    if (event.GetOldSelection() == NEWSEQUENCER) {
        layoutPanel->Set3d(_housePreviewPanel->Is3d());
        ShowHideAllSequencerWindows(false);
    } else if (event.GetOldSelection() == LAYOUTTAB) {
        _housePreviewPanel->Set3d(layoutPanel->Is3d());
        layoutPanel->HideFloatingPanes();
    }
    if (event.GetSelection() == LAYOUTTAB) {
        DoLayoutWork();
    }
    isChanging = false;
}

void xLightsFrame::RenderLayout()
{
    layoutPanel->RenderLayout();
}

void xLightsFrame::OnNotebook1PageChanged1(wxAuiNotebookEvent& event)
{
    // On macOS, re-showing a floating sequencer pane below makes it first
    // responder; its child-focus event bubbles through PanelSequencer into the
    // notebook, which re-selects the Sequencer page and lands back here before
    // InitSequencer has marked itself done -- recursing until the stack overflows.
    static bool isChanged = false;
    if (isChanged) {
        return;
    }
    isChanged = true;
    struct ResetChanged {
        ~ResetChanged() { isChanged = false; }
    } resetChanged;

    int pagenum = event.GetSelection(); // Notebook1->GetSelection();

    // The Layout tab writes coordinates, or nothing, over a render's text.
    // Before InitSequencer, which may ask for a Render All.
    const wxString status = StatusText->GetLabel();
    // Render on Save and Batch Render don't set mRendering.
    if (mRendering || (!_sequenceControlsEnabled && !_renderEngine->GetRenderProgressInfo().empty())) {
        if (status.empty() || status.StartsWith("x=")) {
            SetStatusText(_("Rendering ..."));
        }
    } else if (status.StartsWith("x=") || (_sequenceControlsEnabled && pagenum != NEWSEQUENCER)) {
        SetStatusText("");
    }

    if (pagenum == LAYOUTTAB) {
        GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW, "OnNotebook1PageChanged");
        layoutPanel->RestoreFloatingPanes();
        if (IsControllerListVisible()) {
            RefreshControllerStatusNow();
        }
    } else if (pagenum == NEWSEQUENCER) {
        InitSequencer();
        ShowHideAllSequencerWindows(true);
        if (!_effectPresetsInitialized && EffectTreeDlg != nullptr && m_mgr->GetPane("EffectPresets").IsShown()) {
            EffectTreeDlg->InitItems(_effectPresetManager);
            _effectPresetsInitialized = true;
        }
        EffectSettingsTimer.Start(50, wxTIMER_ONE_SHOT);
    } else {
    }
    UpdateSaveCommands();
    SetAudioControls();
}

void xLightsFrame::CycleOutputsIfOn()
{
    if (_outputManager.IsOutputting()) {
        _outputManager.StopOutput();
        SetConfigBool("OutputActive", false);
        EnableSleepModes();
        ForceEnableOutputs();
    }
}

bool xLightsFrame::UploadControllerForImmediateOutput(Controller* controller)
{
    auto ip = controller->GetResolvedIP();
    if (ip.empty() || ip == "MULTICAST" || controller->GetProtocol() == OUTPUT_ZCPP) {
        return false;
    }
    BaseController* bc = BaseController::CreateBaseController(controller);
    bool ok = false;
    if (bc != nullptr && bc->IsConnected()) {
        ok = bc->UploadForImmediateOutput(&AllModels, &_outputManager, controller, this);
        SetStatusText(controller->GetName() + (ok ? " Upload Complete." : " Upload Failed."));
    } else {
        SetStatusText(controller->GetName() + " Upload Failed. Unable to connect");
    }
    delete bc;
    return ok;
}

bool xLightsFrame::ForceEnableOutputs(bool startTimer, bool skipAutoUpload)
{
    bool outputting = false;
    if (std::string why = CollabHostOnlyReason("output to lights"); !why.empty()) {
        spdlog::info("{}", why);
        SetStatusText(wxString::FromUTF8(why));
        return false;
    }
    if (!_outputManager.IsOutputting()) {
        DisableSleepModes();
        outputting = _outputManager.StartOutput();
        if (outputting) SetConfigBool("OutputActive", true);
        if (startTimer) {
            StartOutputTimer();
        }
        if (outputting && !skipAutoUpload) {
            std::vector<std::string> toUpload;
            for (const auto& controller : _outputManager.GetControllers()) {
                if (controller->IsActive() && controller->IsAutoUpload() && controller->SupportsAutoUpload()) {
                    toUpload.push_back(controller->GetName());
                }
            }
            if (!toUpload.empty()) {
                // The uploads' HTTP calls pump the event loop (CurlManager's yield), and a show
                // folder change or controller delete handled there frees the Controller being
                // uploaded. Block user input for the duration, and re-resolve each controller by
                // name in case a non-UI path (Finder open, automation) removed it in between.
                wxWindowDisabler disableAll;
                wxBusyCursor busy;
                for (const auto& name : toUpload) {
                    Controller* controller = _outputManager.GetController(name);
                    if (controller != nullptr) {
                        UploadControllerForImmediateOutput(controller);
                    }
                }
            }
        }
    }
    return outputting;
}

bool xLightsFrame::EnableOutputs(bool ignoreCheck)
{
    if (!ignoreCheck && GetConfigBool("OutputActive", false)) {
        DisplayWarning("Another process seems to be outputting to lights right now. This may not generate the result expected.", this);
    }
    bool ok = ForceEnableOutputs();
    if (ok) {
        CheckBoxLightOutput->SetBitmap(GetToolbarBitmapBundle("xlART_OUTPUT_LIGHTS_ON"));
        CheckBoxLightOutput->SetValue(true);
    } else {
        CheckBoxLightOutput->SetBitmap(GetToolbarBitmapBundle("xlART_OUTPUT_LIGHTS"));
        CheckBoxLightOutput->SetValue(false);
    }
    EnableNetworkChanges();
    return ok;
}
bool xLightsFrame::DisableOutputs()
{
    if (_outputManager.IsOutputting()) {
        _outputManager.AllOff();
        _outputManager.StopOutput();
        SetConfigBool("OutputActive", false);
        EnableSleepModes();

        // for (auto &controller : _outputManager.GetControllers()) {
        //     if (controller->IsActive() && controller->IsAutoUpload() && controller->SupportsAutoUpload()) {
        //         auto ip = controller->GetResolvedIP();
        //         if (ip == "" || ip == "MULTICAST" || controller->GetProtocol() == OUTPUT_ZCPP) {
        //             continue;
        //         }
        //         BaseController* bc = BaseController::CreateBaseController(controller);
        //         if (bc != nullptr && bc->IsConnected()) {
        //             bc->ResetAfterOutput(&_outputManager, controller, this);
        //         }
        //         if (bc) {
        //             delete bc;
        //         }
        //     }
        // }
    }
    CheckBoxLightOutput->SetBitmap(GetToolbarBitmapBundle("xlART_OUTPUT_LIGHTS"));
    CheckBoxLightOutput->SetValue(false);
    EnableNetworkChanges();
    return true;
}
bool xLightsFrame::ToggleOutputs(bool ignoreCheck)
{
    if (CheckBoxLightOutput->IsChecked()) {
        return DisableOutputs();
    }
    return EnableOutputs(ignoreCheck);
}

void xLightsFrame::OnCheckBoxLightOutputClick(wxCommandEvent& event)
{
    if (event.GetInt()) {
        if (RefuseIfCollabHostOnly("output to lights")) {
            DisableOutputs();
            return;
        }
        EnableOutputs();
    } else {
        DisableOutputs();
    }
}

// factored out from below so it can be reused by play/pause button -DJ
void xLightsFrame::StopNow()
{
    int actTab = Notebook1->GetSelection();
    if (CurrentSeqXmlFile != nullptr && CurrentSeqXmlFile->GetMedia() != nullptr) {
        CurrentSeqXmlFile->GetMedia()->Stop();
    }
    starttime = wxDateTime::UNow();
    switch (actTab) {
    case NEWSEQUENCER: {
        wxCommandEvent playEvent(EVT_STOP_SEQUENCE);
        wxPostEvent(this, playEvent);
    } break;
    default:
        break;
    }
}

bool xLightsFrame::ShowFolderIsInBackup(const std::string showdir)
{
    int i = showdir.length() - 1;
    wxString dir = "";
    while (i >= 0) {
        if (showdir[i] == '\\' || showdir == "/") {
            if (dir.Lower() == "backup") {
                return true;
            }
            dir = "";
        } else if (showdir[i] == ':') {
            return false;
        } else {
            dir = showdir[i] + dir;
        }
        i--;
    }

    return false;
}

bool xLightsFrame::ShowFolderIsInProgramFiles(const std::string showdir)
{
#ifdef __WXMSW__
    wxString sd(showdir);
    wxString first = sd.AfterFirst('\\').BeforeFirst('\\');
    if (first == "Program Files" || first == "Program Files (x86)") {
        return true;
    }
#endif

    return false;
}

// make these static so they can be accessed outside of xLightsFrame: -DJ
// NOTE: this assumes there will only be one xLightsMain object
wxString xLightsFrame::CurrentDir = "";
wxString xLightsFrame::FseqDir = "";
wxString xLightsFrame::PlaybackMarker = "";
wxString xLightsFrame::xlightsFilename = "";
SequenceFile* xLightsFrame::CurrentSeqXmlFile = nullptr;

void xLightsFrame::OnClose(wxCloseEvent& event)
{
    if (!QuitMenuItem->IsEnabled()) {
        // Refusing the close, so say so — the veto path below does. Without
        // this, anything inspecting GetVeto() reads the refusal as success.
        if (event.CanVeto()) {
            event.Veto();
        }
        return;
    }

    static bool inClose = false;

    if (inClose || IsBeingDeleted())
        return;

    inClose = true;

    spdlog::info("xLights Closing");

    // Mark the frame as exiting up front so the teardown that CloseSequence drives
    // (e.g. EffectsGrid::SetRCToolTip touching an already half-destroyed window/peer)
    // can bail. Reset it if the close is vetoed below.
    _exiting = true;

    StopNow();

    if (!CloseSequence()) {
        spdlog::info("Closing aborted.");
        _exiting = false;
        event.Veto();
        inClose = false;
        return;
    }
    if (_collab) {
        _collab->Shutdown();
    }

    selectedEffect = nullptr;

    CheckUnsavedChanges();

    if (BackgroundFileCopy::Instance().IsBusy()) {
        SetStatusText("Finishing the show folder backup...");
        BackgroundFileCopy::Instance().Finish();
    }

    StopShowFileWatch();
    _presenceTimer.Stop();
    {
        std::lock_guard<std::mutex> l(_presenceLink->lock);
        _presenceLink->alive = false;
    }
    // Disable, not just Clear: an update still running on its worker then
    // can't write the file again, and removes it if it already had.
    ShowPresencePublisher::Instance().Enable(false);
    for (int i = 0; i < 100 && _presenceLink->busy; ++i) {
        // Give a worker a moment to finish; one stuck on a dead share is left.
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }

    // Release GL resources from all models while contexts are still alive.
    // Must happen before ShowHideAllSequencerWindows: hiding canvases causes
    // IsShownOnScreen()==false which makes SetCurrentGLContext() a no-op, so
    // any glDeleteBuffers calls after that point run with no current context
    // and corrupt the heap on some drivers (AMD in particular).
    AllModels.clearUIObjects();

    ShowHideAllSequencerWindows(false);

    spdlog::debug("Destroying {} preview windows.", (int)PreviewWindows.size());
    // destroy preview windows
    for (const auto& it : PreviewWindows) {
        ModelPreview* preview = it;
        delete preview;
    }

    spdlog::debug("Heartbeat exit.");

    if (xLightsApp::cleanupDir != "") {
        spdlog::info("Cleaning up temp folder {}", (const char*)xLightsApp::cleanupDir.c_str());
        wxDir::Remove(xLightsApp::cleanupDir, wxPATH_RMDIR_RECURSIVE);
    }

    Destroy();
    spdlog::info("xLights Closed.");
    // inClose stays set: the frame lives on until idle-time deletion, and a second
    // close arriving in that window must not run CloseSequence on torn-down state.
}

void xLightsFrame::DoBackup(bool prompt, bool startup, bool forceallfiles)
{
    
    time_t cur;
    time(&cur);
    wxFileName newDirH;
    wxDateTime curTime(cur);

    //  first make sure there is a Backup sub directory
    if (_backupDirectory == "") {
        wxMessageBox("Backup directory has not been set. Aborting backup.");
        return;
    }

    wxString newDirBackup = _backupDirectory + GetPathSeparator() + "Backup";

    if (!wxDirExists(newDirBackup) && !newDirH.Mkdir(newDirBackup)) {
        DisplayError(wxString::Format("Unable to create backup directory '%s'!", newDirBackup).ToStdString());
        return;
    }

    wxString newDir = wxString::Format("%s%c%s-%s",
                                       newDirBackup, wxFileName::GetPathSeparator(),
                                       curTime.FormatISODate(), curTime.Format("%H%M%S"));
    if (startup) {
        newDir += "_OnStart";
    }

    int tries = 0;
    while (wxDirExists(newDir) && tries < 11) {
        spdlog::warn("Backup directory '{}' already existed ... trying again", (const char*)newDir.c_str());

        newDir = wxString::Format("%s%c%s-%s",
                                  newDirBackup, wxFileName::GetPathSeparator(),
                                  curTime.FormatISODate(), curTime.Format("%H%M%S")) +
                 "_" + char(65 + tries);
        if (startup) {
            newDir += "_OnStart";
        }

        tries++;
    }

    if (tries == 11) {
        DisplayError("Unable to find a unique name for backup directory! Backup failed.");
        return;
    }

    if (prompt) {
        if (wxNO == wxMessageBox("All xml & xsq files under " + wxString::Format("%i", MAXBACKUPFILE_MB) + "MB in your xlights directory will be backed up to \"" +
                                     newDir + "\". Proceed?",
                                 "Backup", wxICON_QUESTION | wxYES_NO)) {
            return;
        }
    }

    if (!newDirH.Mkdir(newDir)) {
        DisplayError(wxString::Format("Unable to create directory '%s'! Backup failed.", newDir).ToStdString());
        return;
    } else {
        spdlog::info("Backup directory '{}' created", (const char*)newDir.c_str());
    }

    std::string errors = "";
    std::vector<BackgroundFileCopy::Job> deferred;
    // At startup only the sequences can wait: loading the show does not write them.
    _deferredBackupJobs = startup ? &deferred : nullptr;
    BackupDirectory(CurrentDir, newDir, newDir, forceallfiles, _backupSubfolders, errors);
    _deferredBackupJobs = nullptr;

    // Key bindings can live in the show folder and/or AppData
    {
        bool useAppData = (GetKeybindingsLocation() == "AppData-shared");
        wxFileName preferredKbf;
        preferredKbf.AssignDir(useAppData ? wxString(GetSettingsFilePath().parent_path().wstring()) : CurrentDir);
        preferredKbf.SetFullName(XLIGHTS_KEYBINDING_FILE);
        wxFileName otherKbf;
        otherKbf.AssignDir(useAppData ? CurrentDir : wxString(GetSettingsFilePath().parent_path().wstring()));
        otherKbf.SetFullName(XLIGHTS_KEYBINDING_FILE);

        wxFileName backupSource = FileExists(preferredKbf) ? preferredKbf : otherKbf;
        if (FileExists(backupSource)) {
            wxString kbfDest = newDir + GetPathSeparator() + XLIGHTS_KEYBINDING_FILE;
            if (!wxCopyFile(backupSource.GetFullPath(), kbfDest)) {
                spdlog::warn("Failed to backup key bindings from {}", backupSource.GetFullPath().ToStdString());
            }
        }
    }

    if (errors != "") {
        DisplayError(errors, this);
    }

    if (!deferred.empty()) {
        spdlog::info("Backing up {} sequences in the background.", deferred.size());
        BackgroundFileCopy::Instance().Add(deferred, [this, count = deferred.size()](const std::vector<std::string>& failed) {
            spdlog::info("Background backup of {} sequences finished, {} failed.", count, failed.size());
            std::string message;
            for (const auto& f : failed) {
                message += f + "\n";
            }
            CallAfter([this, message]() {
                if (message.empty()) {
                    SetStatusText("Show folder backup finished.");
                } else {
                    DisplayError(message, this);
                }
            });
        });
    }
}

void xLightsFrame::OnMenuItemBackupSelected(wxCommandEvent& event)
{
    SaveWorking();

    DoBackup(true);
}

void xLightsFrame::CreateMissingDirectories(wxString targetDirName, wxString lastCreatedDirectory, std::string& errors)
{

    if (wxDir::Exists(targetDirName))
        return;
    if (!wxDir::Exists(lastCreatedDirectory))
        return;

    if (targetDirName.Length() > 256) {
        spdlog::warn("Target directory {} is {} characters long. This may be an issue on your operating system.", (const char*)targetDirName.c_str(), targetDirName.Length());
    }

    wxFileName tgt(targetDirName);
    wxFileName lst(lastCreatedDirectory);

    if (!tgt.GetFullPath().StartsWith(lst.GetFullPath()))
        return;

    spdlog::debug("Create missing directories. Target {}. Last Created {}.", (const char*)tgt.GetFullPath().c_str(), (const char*)lst.GetFullPath().c_str());

    wxArrayString tgtd = wxSplit(targetDirName, wxFileName::GetPathSeparator());
    wxArrayString lstd = wxSplit(lastCreatedDirectory, wxFileName::GetPathSeparator());
    wxString newDir = lastCreatedDirectory;

    bool cont = true;
    for (size_t i = lstd.Count(); cont && i < tgtd.Count(); i++) {
        wxDir dir(newDir);
        newDir += wxFileName::GetPathSeparator() + tgtd[i];
        if (!wxDir::Exists(newDir)) {
            spdlog::debug("    Create folder '{}'.", (const char*)newDir.c_str());
            if (!dir.Make(newDir)) {
                cont = false;
                errors += wxString::Format("Failed to create folder %s\n", newDir);
                spdlog::error("        Folder Create failed.");
            }
        }
    }
}

bool xLightsFrame::CopyFiles(const wxString& wildcard, wxDir& srcDir, wxString& targetDirName, wxString lastCreatedDirectory, bool forceallfiles, std::string& errors)
{
    
    bool res = false;
    wxFileName srcFile;
    srcFile.SetPath(srcDir.GetNameWithSep());

    wxArrayString files;
    GetAllFilesInDir(srcDir.GetNameWithSep(), files, wildcard);
    for (auto& file : files) {
        auto const fname = wxFileName(file).GetFullName();
        srcFile.SetFullName(file);
        const bool defer = _deferredBackupJobs != nullptr && wildcard == "*.xsq";
        // checking if exists will force it to be downloaded if in the cloud; a
        // deferred file is checked when it is copied
        if (defer || FileExists(srcFile.GetFullPath())) {
            spdlog::debug("Backing up file {}.", (const char*)(srcFile.GetFullPath()).c_str());
            res = true;

            CreateMissingDirectories(targetDirName, lastCreatedDirectory, errors);

            wxULongLong fsize = srcFile.GetSize();
            if (!forceallfiles && fsize > MAXBACKUPFILE_MB * 1024 * 1024) // skip any xml files > MAXBACKUPFILE_MB mbytes, they are something other than xml files
            {
                spdlog::warn("    Skipping file as it is too large.");
                continue;
            }

            wxString dstFullPath = targetDirName + wxFileName::GetPathSeparator() + fname;
            spdlog::debug("    to {}.", (const char*)dstFullPath.c_str());
            if (defer) {
                _deferredBackupJobs->push_back({ srcFile.GetFullPath().ToStdString(), dstFullPath.ToStdString() });
                continue;
            }
            SetStatusText("Copying File \"" + srcFile.GetFullPath());
            std::error_code ec;
            std::filesystem::copy_file(std::filesystem::path(srcFile.GetFullPath().ToStdString()),
                                       std::filesystem::path(dstFullPath.ToStdString()),
                                       std::filesystem::copy_options::overwrite_existing,
                                       ec);
            if (ec) {
                spdlog::error("    Copy Failed: '{}' -> '{}': {} (errno {})",
                              srcFile.GetFullPath().ToStdString(),
                              dstFullPath.ToStdString(),
                              ec.message(),
                              ec.value());
                errors += "Unable to copy file \"" + srcDir.GetNameWithSep() + fname + "\": " + ec.message() + "\n";
                if (srcDir.GetNameWithSep().length() + fname.length() > 225) {
                    errors += "Consider shortening the directory path or filename.\n";
                }
            }
        }
    }

    return res;
}

void xLightsFrame::BackupDirectory(wxString sourceDir, wxString targetDirName, wxString lastCreatedDirectory, bool forceallfiles, bool backupSubfolders, std::string& errors)
{
    wxDir srcDir(sourceDir);

    if (!srcDir.IsOpened()) {
        return;
    }

    if (CopyFiles("*.xsq", srcDir, targetDirName, lastCreatedDirectory, forceallfiles, errors) +
            CopyFiles("*.xml", srcDir, targetDirName, lastCreatedDirectory, forceallfiles, errors) +
            CopyFiles("*.xbkp", srcDir, targetDirName, lastCreatedDirectory, forceallfiles, errors) +
            CopyFiles("*.json", srcDir, targetDirName, lastCreatedDirectory, forceallfiles, errors) +
            CopyFiles("*.jbkp", srcDir, targetDirName, lastCreatedDirectory, forceallfiles, errors) +
            CopyFiles("*.xmap", srcDir, targetDirName, lastCreatedDirectory, forceallfiles, errors) +
            CopyFiles("*.xschedule", srcDir, targetDirName, lastCreatedDirectory, forceallfiles, errors) >
        0) {
        lastCreatedDirectory = targetDirName;
    }

    // recurse through all directories but folders named Backup
    if (backupSubfolders) {
        wxString dir;
        // I dont think backup should follow symbolic links
        bool cont = srcDir.GetFirst(&dir, "", wxDIR_DIRS | wxDIR_NO_FOLLOW);
        while (cont) {
            if (dir.Lower() != "backup" && !ShowAutosave::IsShowStateDirName(dir.ToStdString())) {
                wxDir subdir(srcDir.GetNameWithSep() + dir);
                BackupDirectory(subdir.GetNameWithSep(), targetDirName + wxFileName::GetPathSeparator() + dir, lastCreatedDirectory, forceallfiles, backupSubfolders, errors);
            }
            cont = srcDir.GetNext(&dir);
        }
    }

    SetStatusText("All xml files backed up.");
}

namespace
{
    // Recursively stages every file under dir whose size is <= maxBytes,
    // skipping .git and Backup folders (mirrors BackupDirectory's subfolder
    // skip above). Larger files are left unstaged rather than failing the
    // commit outright.
    void GitAddFilesUnderLimit(wxString const& dir, wxULongLong const& maxBytes)
    {
        wxDir d(dir);
        if (!d.IsOpened()) {
            return;
        }

        wxString file;
        bool cont = d.GetFirst(&file, "", wxDIR_FILES);
        while (cont) {
            wxFileName fn(d.GetNameWithSep() + file);
            wxULongLong size = fn.GetSize();
            if (size != wxInvalidSize && size > maxBytes) {
                spdlog::warn("Git Commit: skipping file over the 100MB limit: {}.", fn.GetFullPath().ToStdString());
            } else {
                GitUtils::Instance().AddFile(fn.GetFullPath().ToStdString());
            }
            cont = d.GetNext(&file);
        }

        wxString subdir;
        cont = d.GetFirst(&subdir, "", wxDIR_DIRS | wxDIR_NO_FOLLOW);
        while (cont) {
            if (subdir.Lower() != "backup" && subdir.Lower() != ".git") {
                GitAddFilesUnderLimit(d.GetNameWithSep() + subdir, maxBytes);
            }
            cont = d.GetNext(&subdir);
        }
    }
}

void xLightsFrame::SetupGitMenu()
{
    if (!GitUtils::Instance().IsGitInstalled()) {
        return;
    }

    size_t pos = MenuFile->GetMenuItemCount();
    wxMenuItemList const& items = MenuFile->GetMenuItems();
    for (size_t i = 0; i < items.size(); ++i) {
        if (items[i]->GetId() == wxID_EXIT) {
            pos = i;
            break;
        }
    }

    // Insert the separator first, then the submenu before it, so growing
    // list stays "...Alternate Backup, Git >, ---sep---, Quit".
    MenuFile->InsertSeparator(pos);

    wxMenu* gitMenu = new wxMenu();
    const long gitCommitId = wxNewId();
    const long gitPushId = wxNewId();
    const long gitPullId = wxNewId();
    gitMenu->Append(gitCommitId, _("Commit..."));
    gitMenu->Append(gitPushId, _("Push"));
    gitMenu->Append(gitPullId, _("Pull"));

    MenuFile->Insert(pos, wxNewId(), _("Git"), gitMenu, wxEmptyString);

    Connect(gitCommitId, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::OnGitCommit);
    Connect(gitPushId, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::OnGitPush);
    Connect(gitPullId, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::OnGitPull);
}

void xLightsFrame::OnGitCommit(wxCommandEvent& event)
{
    GitUtils& git = GitUtils::Instance();
    if (!git.IsFolderInGit()) {
        if (!git.InitRepo()) {
            DisplayError("Unable to initialize a git repository in the show folder.", this);
            return;
        }
    }

    static const wxULongLong GIT_MAX_FILE_BYTES = 100ull * 1024 * 1024;
    GitAddFilesUnderLimit(CurrentDir, GIT_MAX_FILE_BYTES);

    wxTextEntryDialog dlg(this, "Commit message:", "Git Commit", "xLights show update");
    if (dlg.ShowModal() != wxID_OK) {
        return;
    }

    if (git.CommitAll(dlg.GetValue().ToStdString())) {
        SetStatusText("Git commit completed.");
    } else {
        DisplayError("Git commit failed - there may be nothing new to commit.", this);
    }
}

void xLightsFrame::OnGitPush(wxCommandEvent& event)
{
    std::string output;
    if (GitUtils::Instance().Push(output)) {
        SetStatusText("Git push completed.");
    } else {
        DisplayError("Git push failed:\n" + output, this);
    }
}

void xLightsFrame::OnGitPull(wxCommandEvent& event)
{
    BackgroundFileCopy::Instance().Finish();
    std::string output;
    if (GitUtils::Instance().Pull(output)) {
        SetStatusText("Git pull completed.");
    } else {
        DisplayError("Git pull failed:\n" + output, this);
    }
}

bool xLightsFrame::isRandom_(wxControl* ctl, const char* debug)
{
    bool retval = (buttonState[std::string(ctl->GetName())] != Locked);
    return retval;
}

void xLightsFrame::OnEffectsPanel1Paint(wxPaintEvent& event)
{}

void xLightsFrame::OnGrid1SetFocus(wxFocusEvent& event)
{
    Grid1HasFocus = true;
}

void xLightsFrame::OnGrid1KillFocus(wxFocusEvent& event)
{
    Grid1HasFocus = false;
}

void xLightsFrame::OntxtCtrlSparkleFreqText(wxCommandEvent& event)
{}

ModelGroup* xLightsFrame::GetSelectedModelGroup() const
{
    if (Notebook1->GetSelection() != LAYOUTTAB)
        return nullptr;
    return layoutPanel->GetSelectedModelGroup();
}

// LoadJukebox(wxXmlNode*) removed — SequenceElements now calls JukeboxPanel::Load(pugi::xml_node) directly

// sigh; a function like this should have been built into wxWidgets
pugi::xml_node xLightsFrame::FindNode(pugi::xml_node parent, const std::string& tag, const std::string& attr, const std::string& value, bool create /*= false*/)
{
    return FindXmlNode(parent, tag, attr, value, create);
}

bool xLightsFrame::SetPreviewSize(int width, int height)
{
    SetXmlSetting("previewWidth", std::to_string(width));
    SetXmlSetting("previewHeight", std::to_string(height));
    modelPreview->SetCanvasSize(width, height);
    modelPreview->Refresh();
    _housePreviewPanel->GetModelPreview()->SetVirtualCanvasSize(width, height);
    _housePreviewPanel->Refresh();
    if (width == AllModels.GetPreviewWidth() && height == AllModels.GetPreviewHeight()) {
        return false;
    }
    AbortRender();
    return AllModels.SetPreviewSize(width, height);
}

void xLightsFrame::SetXmlSetting(const std::string& settingName, const std::string& value)
{
    auto& entry = _xmlSettings[settingName];
    if (entry != value) {
        if (settingName == "xlightsVersion") {
            UnsavedRgbEffectsChanges = { true, "layout was last saved by xLights " + (entry.empty() ? std::string("<unknown>") : entry) + ", now " + value };
        } else {
            UnsavedRgbEffectsChanges = { true, "setting '" + settingName + "' changed" };
        }
        entry = value;
    }
}

std::string xLightsFrame::GetXmlSetting(const std::string& settingName, const std::string& defaultValue) const
{
    auto it = _xmlSettings.find(settingName);
    if (it != _xmlSettings.end()) {
        return it->second;
    }
    return defaultValue;
}

bool xLightsFrame::NeedsBaseRgbEffectsUpdate() const
{
    std::string baseDir = _outputManager.GetBaseShowDir();
    if (baseDir.empty()) return false;

    std::string baseFile = baseDir + GetPathSeparator() + XLIGHTS_RGBEFFECTS_FILE;
    return FileUtils::NeedsBaseFileUpdate(baseFile, GetXmlSetting("BaseRgbEffectsSyncedTime", ""), "model/view-object merge");
}

void xLightsFrame::MarkBaseRgbEffectsSynced(bool markDirty)
{
    std::string baseDir = _outputManager.GetBaseShowDir();
    if (baseDir.empty()) return;

    std::string baseFile = baseDir + GetPathSeparator() + XLIGHTS_RGBEFFECTS_FILE;
    auto baseTicks = FileUtils::GetFileModTimeTicks(baseFile);
    if (baseTicks) {
        if (markDirty) {
            SetXmlSetting("BaseRgbEffectsSyncedTime", std::to_string(*baseTicks));
        } else {
            // Nothing was merged: the checkpoint rides along with the next real save.
            _xmlSettings["BaseRgbEffectsSyncedTime"] = std::to_string(*baseTicks);
        }
    }
}

void xLightsFrame::OnButtonClickSaveAs(wxCommandEvent& event)
{
    SaveAsSequence();
}

wxString xLightsFrame::GetSeqXmlFileName()
{
    if (CurrentSeqXmlFile == nullptr)
        return "";

    return CurrentSeqXmlFile->GetFullPath();
}

void xLightsFrame::ShowSequenceSettings()
{
    if (xLightsFrame::CurrentSeqXmlFile == nullptr)
        return;

    // abort any in progress render ... it may be using media or we may change the sequence length ... and that would be bad
    int numThreadsAborted = 0;
    AbortRender(60000, &numThreadsAborted);

    // populate dialog
    SeqSettingsDialog dialog(this, xLightsFrame::CurrentSeqXmlFile, &_sequenceElements, mediaDirectories, wxEmptyString, wxEmptyString);
    if (std::string frozen = SequenceSettingsFreezeReason(); !frozen.empty()) {
        dialog.SetReadOnly(frozen);
    }
    // Constrain before Fit() so Fit() → SetSize() → DoSetSize() clips to the max.
    // Setting max size here is the reliable cross-platform approach: DoSetSize()
    // checks GetMaxSize() and won't exceed it, even on Wayland where post-Fit
    // SetSize() calls may be ignored until the window is first mapped.
    {
        // wxDisplay(window) falls back to the primary display when the frame is on none
        wxRect usable = wxDisplay(this).GetClientArea();
        // Reserve ~40px each side for window decorations / compositor shadows.
        dialog.SetMaxSize(wxSize(usable.GetWidth() - 40, usable.GetHeight() - 40));
    }
    dialog.Fit();
    dialog.Centre();
    int ret_code = dialog.ShowModal();
    UpdateImportFromOriginalMenu();

    if (ret_code == NEEDS_RENDER || numThreadsAborted > 0) {
        RenderAll();
    }

    if (mainSequencer != nullptr && mainSequencer->PanelWaveForm->GetMedia() == nullptr) {
        AudioManager* playback = GetPlaybackAudio();
        if (playback != nullptr) {
            wxString error;
            mainSequencer->PanelWaveForm->OpenfileMedia(playback, error);
        }
    }

    if (ret_code != wxID_OK)
        return; // user pressed cancel

    if (CurrentSeqXmlFile->GetSequenceType() == "Animation" || CurrentSeqXmlFile->GetSequenceType() == "Effect") {
        mediaFilename = "";
        CurrentSeqXmlFile->ClearMediaFile();
        wxString error;
        GetMainSequencer()->PanelWaveForm->OpenfileMedia(nullptr, error);
    } else if (CurrentSeqXmlFile->GetMedia() != nullptr) {
        if (CurrentSeqXmlFile->GetMedia()->GetFrameInterval() < 0) {
            CurrentSeqXmlFile->GetMedia()->SetFrameInterval(CurrentSeqXmlFile->GetFrameMS());
        }
    }

    SetAudioControls();

    if (dialog.HasSettingsChanged()) {
        _sequenceElements.IncrementChangeCount(nullptr);
    }
}

void xLightsFrame::OnMenu_Settings_SequenceSelected(wxCommandEvent& event)
{
    ShowSequenceSettings();
}

void xLightsFrame::OnAuiToolBarItemPlayButtonClick(wxCommandEvent& event)
{
    // if (Notebook1->GetSelection() == NEWSEQUENCER)
    {
        wxCommandEvent playEvent(EVT_PLAY_SEQUENCE);
        wxPostEvent(this, playEvent);
    }
}

void xLightsFrame::EnableToolbarButton(wxAuiToolBar* toolbar, int id, bool enable)
{
    wxAuiToolBarItem* button = toolbar->FindTool(id);
    if (button != nullptr) {
        int state = enable ? wxAUI_BUTTON_STATE_NORMAL : wxAUI_BUTTON_STATE_DISABLED;
        button->SetState(state);
        toolbar->Refresh();
    }
}

void xLightsFrame::OnAuiToolBarItemPauseButtonClick(wxCommandEvent& event)
{
    // if (Notebook1->GetSelection() == NEWSEQUENCER)
    {
        wxCommandEvent playEvent(EVT_PAUSE_SEQUENCE);
        wxPostEvent(this, playEvent);
    }
}

void xLightsFrame::OnAuiToolBarItemStopClick(wxCommandEvent& event)
{
    // if (Notebook1->GetSelection() == NEWSEQUENCER)
    {
        // playStartTime = playEndTime = 0;
        wxCommandEvent playEvent(EVT_STOP_SEQUENCE);
        wxPostEvent(this, playEvent);
    }
}

void xLightsFrame::OnAuiToolBarFirstFrameClick(wxCommandEvent& event)
{
    // if (Notebook1->GetSelection() == NEWSEQUENCER)
    {
        wxCommandEvent playEvent(EVT_SEQUENCE_FIRST_FRAME);
        wxPostEvent(this, playEvent);
    }
}

void xLightsFrame::OnAuiToolBarLastFrameClick(wxCommandEvent& event)
{
    // if (Notebook1->GetSelection() == NEWSEQUENCER)
    {
        wxCommandEvent playEvent(EVT_SEQUENCE_LAST_FRAME);
        wxPostEvent(this, playEvent);
    }
}

void xLightsFrame::OnAuiToolBarItemReplaySectionClick(wxCommandEvent& event)
{
    // if (Notebook1->GetSelection() == NEWSEQUENCER)
    {
        wxCommandEvent playEvent(EVT_SEQUENCE_REPLAY_SECTION);
        wxPostEvent(this, playEvent);
    }
}

void xLightsFrame::OnAuiToolBarItemZoominClick(wxCommandEvent& event)
{
    if (Notebook1->GetSelection() == NEWSEQUENCER) {
        mainSequencer->PanelTimeLine->ZoomIn();
    }
}

void xLightsFrame::OnAuiToolBarItem_ZoomOutClick(wxCommandEvent& event)
{
    if (Notebook1->GetSelection() == NEWSEQUENCER) {
        mainSequencer->PanelTimeLine->ZoomOut();
    }
}

void xLightsFrame::OnMenuItem_File_Open_SequenceSelected(wxCommandEvent& event)
{
    if (readOnlyMode) {
        DisplayError("Sequences cannot be opened in read only mode!", this);
        return;
    }

    OpenSequence("", nullptr);
}

void xLightsFrame::OnMenuItem_File_SaveAs_SequenceSelected(wxCommandEvent& event)
{
    SaveAsSequence();
}

void xLightsFrame::AskCloseSequence()
{
    
    spdlog::info("Closing sequence.");
    if (!CloseSequence()) {
        spdlog::info("Sequence not closed.");
        return;
    }
    spdlog::info("Sequence closed.");

    // force refreshes since grid has been cleared
    mainSequencer->PanelTimeLine->RaiseChangeTimeline();
    wxCommandEvent eventRowHeaderChanged(EVT_ROW_HEADINGS_CHANGED);
    wxPostEvent(this, eventRowHeaderChanged);
}

void xLightsFrame::OnMenuItem_File_Close_SequenceSelected(wxCommandEvent& event)
{
    AskCloseSequence();
}

void xLightsFrame::OnMenuItem_File_Export_VideoSelected(wxCommandEvent& event)
{
    ModelPreview* housePreview = _housePreviewPanel->GetModelPreview();
    if (housePreview == nullptr) {
        return;
    }

    // Say so now rather than after every setting has been chosen.
    if (const std::string problem = FramesProblem(); !problem.empty()) {
        DisplayError("The House Preview video can't be exported yet.  " + problem, this);
        return;
    }

    HousePreviewFrameGrabber grabber = [this](int frame, double lightScale, int bg, std::vector<uint8_t>& rgb, int& w, int& h, std::string& problem) {
        return GrabHousePreviewFrame(frame, lightScale, bg, rgb, w, h, problem);
    };
    const int frameTime = _seqData.FrameTime() > 0 ? _seqData.FrameTime() : 50;
    // Stopping playback clears the play marker.
    int markerMS = mainSequencer->PanelTimeLine->GetCurrentPlayMarkerMS();
    if (markerMS < 0) {
        markerMS = mainSequencer->PanelTimeLine->GetSelectedPositionStartMS();
    }
    const int startFrame = std::max(0, markerMS) / frameTime;
    const int shownMS = housePreview->GetShownFrameMS();
    // The export is sized in pixels, not in the window's logical units.
    const wxSize paneSize = housePreview->GetPixelSize();
    HousePreviewExportOptionsDialog optionsDlg(this, paneSize.GetWidth(), paneSize.GetHeight(),
                                               !housePreview->Is3D() && housePreview->HasBackgroundImage() ? housePreview->GetBackgroundBrightness() : -1, grabber,
                                               (int)_seqData.NumFrames(), frameTime, startFrame);
    const bool accepted = optionsDlg.ShowModal() == wxID_OK;
    // The preview kept its offscreen surface while the dialog was open, and its
    // frames left the models showing the moment picked there.
    housePreview->releaseCapture();
    if (shownMS >= 0 && _seqData.FrameTime() > 0 && shownMS / _seqData.FrameTime() < _seqData.NumFrames()) {
        housePreview->Render(shownMS, _seqData, shownMS / _seqData.FrameTime());
    }
    // An automation request can close the sequence while the dialog is open.
    if (!accepted || CurrentSeqXmlFile == nullptr) {
        return;
    }
    const HousePreviewExportOptions options = optionsDlg.GetOptions();

    const char wildcard[] = "MP4 files (*.mp4)|*.mp4";
    std::string path = CurrentSeqXmlFile->GetName() + ".mp4";
    wxFileDialog pExportDlg(this, _("Export House Preview Video"), wxEmptyString, path, wildcard, wxFD_SAVE | wxFD_OVERWRITE_PROMPT);
    int exportChoice = pExportDlg.ShowModal();

    if (exportChoice != wxID_OK) {
        return;
    }

    ExportVideoPreview(pExportDlg.GetPath(), options.width, options.height, 0, -1, nullptr, false, &options);
}

bool xLightsFrame::GrabHousePreviewFrame(int requestedFrame, double lightScale, int backgroundBrightness, std::vector<uint8_t>& rgb, int& width, int& height,
                                        std::string& problem)
{
    problem.clear();
    ModelPreview* housePreview = _housePreviewPanel->GetModelPreview();
    if (housePreview == nullptr || CurrentSeqXmlFile == nullptr || _seqData.NumFrames() == 0 || _seqData.FrameTime() <= 0) {
        return false;
    }
    // A render can start while the dialog is open.
    problem = FramesProblem();
    if (!problem.empty()) {
        return false;
    }
    // Same pixel size as the pane, drawn offscreen the way the export is.
    const wxSize paneSize = housePreview->GetPixelSize();
    width = paneSize.GetWidth();
    height = paneSize.GetHeight();
    if (width < 16 || height < 16) {
        housePreview->GetVirtualCanvasSize(width, height);
    }
    if (width <= 0 || height <= 0) {
        return false;
    }
    const unsigned frame = std::min<unsigned>((unsigned)std::max(0, requestedFrame), _seqData.NumFrames() - 1);

    const auto oldScale = housePreview->GetExportPointScale();
    const int oldBg = housePreview->GetBackgroundBrightness();
    const int oldAlpha = housePreview->GetBackgroundAlpha();
    const PreviewCamera oldCamera = housePreview->GetActiveCamera();
    ModelPreview::ExportPointScale pointScale;
    pointScale.light = lightScale;
    if (housePreview->Is3D()) {
        pointScale.display = housePreview->mapLogicalToAbsolute(1.0);
    }
    housePreview->SetExportPointScale(pointScale);
    if (backgroundBrightness >= 0) {
        housePreview->SetBackgroundBrightness(backgroundBrightness, oldAlpha);
    }
    if (!housePreview->Is3D()) {
        housePreview->Fit2DViewToWindow();
    }

    rgb.assign((size_t)width * height * 3, 0);
    VideoWriterFrame vf;
    vf.width = width;
    vf.height = height;
    vf.rgbBuffer = rgb.data();
    vf.rgbBufferSize = (int)rgb.size();
    bool ok = housePreview->renderOffscreen(width, height, [&]() {
        housePreview->Render(frame * _seqData.FrameTime(), _seqData, (int)frame, false);
    });
    ok = ok && housePreview->getFrameForExport(vf);
    // The surface is kept for the next preview frame; the dialog's owner
    // releases it when the dialog closes.

    housePreview->SetActiveCamera(oldCamera);
    housePreview->SetExportPointScale(oldScale);
    housePreview->SetBackgroundBrightness(oldBg, oldAlpha);
    housePreview->Refresh();
    return ok;
}

bool xLightsFrame::ExportVideoPreview(wxString const& path, int desiredWidth, int desiredHeight, int startFrame, int frameCount, std::string* error, bool wholeLayout,
                                      const HousePreviewExportOptions* options)
{
    // With `error` (automation) a failure is reported there; nobody may be
    // around to close a message box, and the request waits until it closes.
    auto fail = [this, error](const std::string& msg) {
        spdlog::error("Exporting house preview video failed: {}", msg);
        if (error != nullptr) {
            *error = msg;
        } else {
            DisplayError("Exporting house preview video failed.  " + msg, this);
        }
        return false;
    };
    if (error != nullptr) {
        error->clear();
    }
    const int numFrames = (int)_seqData.NumFrames();
    if (CurrentSeqXmlFile == nullptr || numFrames == 0) {
        return fail("The sequence has no frames to export.");
    }
    if (startFrame < 0 || startFrame >= numFrames) {
        return fail("The first frame to export is outside the sequence.");
    }
    if (const std::string problem = FramesProblem(); !problem.empty()) {
        return fail(problem);
    }
    if (frameCount <= 0 || frameCount > numFrames - startFrame) {
        frameCount = numFrames - startFrame;
    }

    // Ensure all pending work is done before we do anything
    DoAllWork();
    // The progress dialog runs the event loop, where automation requests are served.
    SequenceBusyScope busy(this, "Export House Preview Video");

    ModelPreview* housePreview = _housePreviewPanel->GetModelPreview();
    if (housePreview == nullptr) {
        return fail("The House Preview is not available.");
    }

    int playStatus = GetPlayStatus();
    SetPlayStatus(PLAY_TYPE_STOPPED);

    wxStopWatch sw;


    spdlog::debug("Writing house-preview video to {}.", (const char*)path.c_str());

    // Rendered straight into an offscreen target of the video's size, in pixels;
    // the pane keeps its size and need not be on screen.
    const wxSize paneSize = housePreview->GetPixelSize();
    const double paneScale = housePreview->GetContentScaleFactor();
    int width = desiredWidth;
    int height = desiredHeight;
    if (width <= 0 || height <= 0) {
        width = paneSize.GetWidth();
        height = paneSize.GetHeight();
        if (width < 16 || height < 16) {
            // A pane that was never shown has no size of its own.
            housePreview->GetVirtualCanvasSize(width, height);
        }
    }
    // The encoders round odd sizes up; render that size so every pixel is drawn.
    width = std::max(16, width + width % 2);
    height = std::max(16, height + height % 2);
    spdlog::info("ExportVideoPreview: desired {}x{}, rendering {}x{}, House Preview pane currently {}x{}",
                 desiredWidth, desiredHeight, width, height, housePreview->getWidth(), housePreview->getHeight());

    // Read before anything is drawn offscreen, where it is 1.
    const double displayScale = housePreview->mapLogicalToAbsolute(1.0);
    // Set for each frame (below) and put back after it, like the light size.
    const int exportBackground = options != nullptr ? options->backgroundBrightness : -1;

    int audioChannelCount = 0;
    int audioSampleRate = 0;
    AudioManager* audioMgr = CurrentSeqXmlFile->GetMedia();
    if (audioMgr != nullptr) {
        audioSampleRate = audioMgr->GetRate();
        audioChannelCount = audioMgr->GetChannels();
    }
    // Audio starts at the same moment as the first exported frame.
    int audioFrameIndex = (int)((long long)startFrame * _seqData.FrameTime() * audioSampleRate / 1000);
    bool exportStatus = false;
    bool canceled = false;
    std::string emsg;
    VideoShowcase showcase;
    const bool useShowcase = options != nullptr && options->look.enabled && !options->look.IsNeutral();
    if (useShowcase) {
        showcase.SetSettings(options->look);
    }
    VideoWriterParams::ColorRange colorRange = VideoWriterParams::ColorRange::Default;
    if (options != nullptr) {
        colorRange = options->limitedRange ? VideoWriterParams::ColorRange::Limited : VideoWriterParams::ColorRange::Full;
    }
    // The grade works on the CPU RGB frame; on macOS that means giving up the
    // zero-copy GPU surface path. Other platforms always read back to the CPU.
#ifdef __APPLE__
    const bool cpuFrames = useShowcase;
#else
    const bool cpuFrames = false;
#endif
    try {
        VideoExporter videoExporter(this, width, height, 1.0, _seqData.FrameTime(), frameCount,
                                    audioChannelCount, audioSampleRate, path, _videoExportCodec, _videoExportBitrate,
                                    colorRange, cpuFrames);

        auto audioLambda = [audioMgr, &audioFrameIndex](float* leftCh, float* rightCh, int frameSize) {
            int trackSize = audioMgr->GetTrackSize();
            int clampedSize = std::clamp(trackSize - audioFrameIndex, 0, frameSize);
            if (clampedSize > 0) {
                const float* leftptr = audioMgr->GetRawLeftDataPtr(audioFrameIndex);
                const float* rightptr = audioMgr->GetRawRightDataPtr(audioFrameIndex);
                if (rightptr == nullptr) {
                    rightptr = leftptr; // mono
                }

                if (leftptr != nullptr) {
                    std::memcpy(leftCh, leftptr, clampedSize * sizeof(float));
                    std::memcpy(rightCh, rightptr, clampedSize * sizeof(float));
                } else {
                    clampedSize = 0;
                }
            }
            // Past the end of the audio (or before it loads) the encoder's
            // buffers would otherwise keep the last samples.
            std::fill(leftCh + clampedSize, leftCh + frameSize, 0.0f);
            std::fill(rightCh + clampedSize, rightCh + frameSize, 0.0f);
            audioFrameIndex += frameSize;
            return true;
        };

        if (audioMgr != nullptr) {
            videoExporter.setGetAudioCallback(audioLambda);
        }
        // The event loop runs during the export, so a collaboration session can still change the layout.
        auto layoutState = [this, housePreview]() {
            return std::make_tuple(LayoutGeneration(), PreviewModelsGeneration, housePreview->Is3D(), housePreview->IsOrthographic());
        };
        std::optional<std::pair<decltype(layoutState()), PreviewCamera>> wholeCamera;
        auto videoLambda = [=, this, &wholeCamera, &showcase](VideoWriterFrame& frame, unsigned frameIndex) {
            const unsigned seqFrame = (unsigned)startFrame + frameIndex;
            // Per frame: the pane can repaint itself between frames, and must
            // show its own camera, light size and background when it does.
            struct RestorePreview {
                ModelPreview* preview;
                const PreviewCamera camera;
                const ModelPreview::ExportPointScale pointScale;
                const int brightness;
                const int alpha;
                ~RestorePreview() {
                    preview->SetActiveCamera(camera);
                    preview->SetExportPointScale(pointScale);
                    preview->SetBackgroundBrightness(brightness, alpha);
                }
            } restorePreview{ housePreview, housePreview->GetActiveCamera(), housePreview->GetExportPointScale(),
                              housePreview->GetBackgroundBrightness(), housePreview->GetBackgroundAlpha() };
            if (options != nullptr) {
                // In 3D, Square/Smooth lights are a fixed number of pixels, so at
                // a larger export size they shrink relative to the house; scale
                // them by the size change so the video matches the pane. (2D
                // offscreen rendering already scales them.)
                ModelPreview::ExportPointScale pointScale;
                pointScale.light = options->lightScale;
                if (options->matchPaneLightSize && housePreview->Is3D()) {
                    pointScale.display = displayScale;
                    pointScale.size = ExportLightSizeRatio(height, paneSize.GetHeight(), paneScale);
                }
                housePreview->SetExportPointScale(pointScale);
                if (exportBackground >= 0) {
                    housePreview->SetBackgroundBrightness(exportBackground, restorePreview.alpha);
                }
            }
            auto draw = [&]() {
                return housePreview->renderOffscreen(width, height, [&]() {
                    housePreview->Render(seqFrame * this->_seqData.FrameTime(), this->_seqData, (int)seqFrame, false);
                });
            };
            if (wholeLayout) {
                if (auto state = layoutState(); !wholeCamera || wholeCamera->first != state) {
                    // Drawing a DMX model loads its meshes, which the fit needs. One still downloading
                    // is waited for, within reason, so that the view doesn't jump when it arrives.
                    if (housePreview->Is3D()) {
                        const auto giveUp = std::chrono::steady_clock::now() + std::chrono::seconds(30);
                        while (draw() && housePreview->IsWaitingForModelFiles() && std::chrono::steady_clock::now() < giveUp) {
                            std::this_thread::sleep_for(std::chrono::milliseconds(50));
                        }
                    }
                    wholeCamera.emplace(std::move(state), housePreview->GetWholeLayoutCamera(width, height));
                }
                housePreview->SetActiveCamera(wholeCamera->second);
            } else if (!housePreview->Is3D()) {
                housePreview->Fit2DViewToWindow();
            }
            const bool drawn = draw();
            if (!drawn) {
                throw std::runtime_error("The House Preview could not be rendered.");
            }
            const bool cpuFilled = housePreview->getFrameForExport(frame);
            if (cpuFilled && useShowcase && frame.rgbBuffer != nullptr &&
                (size_t)frame.rgbBufferSize >= (size_t)frame.width * frame.height * 3) {
                showcase.Process(frame.rgbBuffer, frame.width, frame.height);
            }
            return cpuFilled;
        };
        videoExporter.setGetVideoCallback(videoLambda);

        exportStatus = videoExporter.Export(_appProgress.get(), emsg, canceled);
    } catch (const std::exception& re) {
        emsg = (const char*)re.what();
        spdlog::error("Error exporting video : {}", (const char*)re.what());
        exportStatus = false;
    }

    housePreview->releaseCapture();

    SetPlayStatus(playStatus);

    if (exportStatus) {
        spdlog::debug("Finished writing house-preview video.");
        float elapsedTime = sw.Time() / 1000.0; // msec => sec
        SetStatusText(wxString::Format("'%s' exported in %4.3f sec.", path.c_str(), elapsedTime));
    } else if (canceled) {
        // The partial file would not play. The writer was given this narrow
        // string, which FFmpeg reads as UTF-8.
        try {
            const std::string narrow = path.ToStdString();
            std::error_code ec;
            std::filesystem::remove(std::filesystem::path(std::u8string(narrow.begin(), narrow.end())), ec);
        } catch (const std::exception&) {
        }
        SetStatusText("House preview video export canceled.");
        if (error != nullptr) {
            *error = emsg;
        }
    } else {
        return fail(emsg.empty() ? std::string("See the log for details.") : emsg);
    }
    return exportStatus;
}

void xLightsFrame::OnAuiToolBarItemRenderAllClick(wxCommandEvent& event)
{
    RenderAll();
}

bool AUIToolbarButtonWrapper::IsChecked()
{
    return toolbar->GetToolToggled(id);
}

void AUIToolbarButtonWrapper::SetValue(bool b)
{
    toolbar->ToggleTool(id, b);
}

void AUIToolbarButtonWrapper::SetBitmap(const wxBitmapBundle& bmp)
{
    toolbar->SetToolBitmap(id, bmp);
    toolbar->Refresh();
}

void AUIToolbarButtonWrapper::Enable(bool b)
{
    toolbar->EnableTool(id, b);
}

void xLightsFrame::SetGridSpacing(int size)
{
    mGridSpacing = size;
    DEFAULT_ROW_HEADING_HEIGHT = FromDIP(size + 6);
    ResizeMainSequencer();
}

int xLightsFrame::GridSpacingFromPixels(int pixels) const
{
    const int size = ToDIP(pixels);
    int nearest = 12;
    for (int step : { 16, 24, 32, 48 }) {
        if (std::abs(step - size) < std::abs(nearest - size)) {
            nearest = step;
        }
    }
    return nearest;
}

void xLightsFrame::ResetToolbarLocations(wxCommandEvent& event)
{
    DisplayInfo("Toolbar locations will reset to defaults upon restart.", this);
    mResetToolbars = true;
}

void xLightsFrame::SetToolIconSize(int size)
{
    mIconSize = size;
    size = FromDIP(size);
    for (size_t x = 0; x < EffectsToolBar->GetToolCount(); x++) {
        EffectsToolBar->FindToolByIndex(x)->GetWindow()->SetSizeHints(size, size, size, size);
        EffectsToolBar->FindToolByIndex(x)->SetMinSize(EffectsToolBar->FindToolByIndex(x)->GetWindow()->GetMinSize());
    }
    EffectsToolBar->Realize();
    wxSize sz = EffectsToolBar->GetSize();
    wxAuiPaneInfo& info = MainAuiManager->GetPane("EffectsToolBar");
    info.BestSize(sz);
    MainAuiManager->Update();

    const wxWindowList& lst = effectPalettePanel->GetChildren();
    for (size_t x = 0; x < lst.size(); x++) {
        lst[x]->SetSizeHints(size, size, size, size);
    }
    effectPalettePanel->Layout();
    effectsPnl->BitmapButtonSelectedEffect->SetSizeHints(size, size, size, size);
    effectsPnl->Layout();

    if (layoutPanel != nullptr) {
        layoutPanel->UpdateModelButtonSizes();
    }
}

void xLightsFrame::SetFrequency(int frequency)
{
    _sequenceElements.SetFrequency(frequency);
    mainSequencer->PanelTimeLine->SetTimeFrequency(frequency);
    mainSequencer->PanelWaveForm->SetTimeFrequency(frequency);
}

void xLightsFrame::SetGridIconBackgrounds(bool b)
{
    mGridIconBackgrounds = b;
    Effect::EnableBackgroundDisplayLists(b);
    mainSequencer->PanelEffectGrid->SetEffectIconBackground(mGridIconBackgrounds);
    mainSequencer->PanelEffectGrid->Refresh();
}

void xLightsFrame::SetShowAlternateTimingFormat(bool b)
{
    mShowAlternateTimingFormat = b;
    mainSequencer->PanelTimeLine->SetShowAlternateTimingFormat(mShowAlternateTimingFormat);
    mainSequencer->PanelTimeLine->Refresh();
    mainSequencer->SetShowAlternateTimingMark(mShowAlternateTimingFormat);
    mainSequencer->UpdateTimeDisplay(mainSequencer->PanelTimeLine->GetCurrentPlayMarkerMS(), {});
    mainSequencer->Refresh();
}

void xLightsFrame::SetShowGroupEffectIndicator(bool b)
{
    mShowGroupEffectIndicator = b;
    mainSequencer->PanelRowHeadings->SetShowGroupEffectIndicator(mShowGroupEffectIndicator);
    mainSequencer->PanelRowHeadings->Refresh();
}

void xLightsFrame::SetGridNodeValues(bool b)
{
    mGridNodeValues = b;
    mainSequencer->PanelEffectGrid->SetEffectNodeValues(mGridNodeValues);
    mainSequencer->PanelEffectGrid->Refresh();
}

float xLightsFrame::GetPlaySpeed() {
    return playSpeed;
}

void xLightsFrame::SetPlaySpeedTo(float speed)
{
    playAnimation = false;
    playSpeed = speed;

    xlCrashHandler::TraceNote("play speed", fmt::format("{:.2f}", speed));
    AudioManager::SetPlaybackRate(playSpeed);
    if (CurrentSeqXmlFile != nullptr) {
        if (CurrentSeqXmlFile->GetMedia() == nullptr) {
            playAnimation = true;
        }
    }

    if (speed == 1.0) {
        AudioMenu->Check(ID_PLAY_FULL, true);
    } else if (speed == 1.5) {
        AudioMenu->Check(ID_MNU_1POINT5SPEED, true);
    } else if (speed == 2) {
        AudioMenu->Check(ID_MN_2SPEED, true);
    } else if (speed == 3) {
        AudioMenu->Check(ID_MNU_3SPEED, true);
    } else if (speed == 4) {
        AudioMenu->Check(ID_MNU_4SPEED, true);
    } else if (speed == 0.75) {
        AudioMenu->Check(ID_PLAY_3_4, true);
    } else if (speed == 0.5) {
        AudioMenu->Check(ID_PLAY_1_2, true);
    } else if (speed == 0.25) {
        AudioMenu->Check(ID_PLAY_1_4, true);
    }
}

void xLightsFrame::SetPlaySpeed(wxCommandEvent& event)
{
    if (event.GetId() == ID_PLAY_FULL) {
        SetPlaySpeedTo(1.0);
    } else if (event.GetId() == ID_PLAY_3_4) {
        SetPlaySpeedTo(0.75);
    } else if (event.GetId() == ID_PLAY_1_2) {
        SetPlaySpeedTo(0.5);
    } else if (event.GetId() == ID_PLAY_1_4) {
        SetPlaySpeedTo(0.25);
    } else if (event.GetId() == ID_MNU_1POINT5SPEED) {
        SetPlaySpeedTo(1.5);
    } else if (event.GetId() == ID_MN_2SPEED) {
        SetPlaySpeedTo(2.0);
    } else if (event.GetId() == ID_MNU_3SPEED) {
        SetPlaySpeedTo(3.0);
    } else if (event.GetId() == ID_MNU_4SPEED) {
        SetPlaySpeedTo(4.0);
    } else {
        SetPlaySpeedTo(1.0);
    }
}

void xLightsFrame::SetRenderOnSave(bool b)
{
    if (mRenderOnSave != b) {
        mRenderOnSave = b;
        UpdateSaveCommands();
    }
}

// File > Save and the toolbar button both save the tab in front.
void xLightsFrame::UpdateSaveCommands()
{
    const bool layout = Notebook1->GetSelection() == LAYOUTTAB;
    // Like Save As, a sequence can only be saved once it is completely open.
    const bool enable = layout ? !readOnlyMode : MenuItem_File_SaveAs_Sequence->IsEnabled();

    MenuItem_File_Save->SetItemLabel(layout ? _("Save Layout\tCtrl+S") : _("Save Sequence\tCtrl+S"));
    MenuItem_File_Save->Enable(enable);

#ifdef __WXOSX__
    const wxString key = " (Cmd+S)";
#else
    const wxString key = " (Ctrl+S)";
#endif
    const wxString tip = layout ? _("Save Layout") : (mRenderOnSave ? _("Render All and Save Sequence") : _("Save Sequence"));
    MainToolBar->SetToolShortHelp(ID_AUITOOLBAR_SAVE, tip + key);
    MainToolBar->SetToolShortHelp(ID_AUITOOLBAR_SAVEAS, mRenderOnSave ? _("Render All and Save As") : _("Save As"));
    MainToolBar->EnableTool(ID_AUITOOLBAR_SAVE, enable);
    MainToolBar->Refresh();
}

// Whether the sequence has unsaved changes that didn't come only from opening it or selecting effects.
bool xLightsFrame::HasSequenceEdits() const
{
    const unsigned int count = _sequenceElements.GetChangeCount();
    return count != mSavedChangeCount && count != _selectionChangeCount;
}

// Puts a dot before the name of a tab that has unsaved changes.
void xLightsFrame::UpdateUnsavedMarks()
{
    auto mark = [this](size_t tab, const wxString& name, bool unsaved, bool& marked) {
        if (unsaved == marked) {
            return;
        }
        marked = unsaved;
        Notebook1->SetPageText(tab, unsaved ? wxString(L"\u2022 ") + name : name);
        Notebook1->SetPageToolTip(tab, unsaved ? _("Unsaved changes") : wxString());
    };
    mark(LAYOUTTAB, _("Layout"), HasUnsavedLayoutChanges(), _layoutMarkedUnsaved);
    // Opening and batch rendering move the change count without an edit.
    if (!IsSequenceBusy() && !_renderMode) {
        mark(NEWSEQUENCER, _("Sequencer"), CurrentSeqXmlFile != nullptr && HasSequenceEdits(), _sequenceMarkedUnsaved);
    }
}

void xLightsFrame::SetLowDefinitionRender(bool b)
{
    if (_lowDefinitionRender != b) {
        _lowDefinitionRender = b;
        // Models size their render buffers from this
        _outputModelManager.AddASAPWork(OutputModelManager::WORK_RELOAD_ALLMODELS, "SetLowDefinitionRender");
        _outputModelManager.AddASAPWork(OutputModelManager::WORK_MODELS_CHANGE_REQUIRING_RERENDER, "SetLowDefinitionRender");
    }
}

void xLightsFrame::RefreshUIColors()
{
    color_mgr.RefreshColors();
    mainSequencer->PanelEffectGrid->ForceRefresh();
    mainSequencer->PanelRowHeadings->Refresh();
    mainSequencer->PanelTimeLine->Refresh();
    mainSequencer->PanelWaveForm->Refresh();
}

void xLightsFrame::SetSaveFseqOnSave(bool b)
{
    bool const turnedOff = mSaveFseqOnSave && !b;
    mSaveFseqOnSave = b;
    if (!mSaveFseqOnSave) {
        SetRenderOnSave(false);
    }
    if (turnedOff) {
        DisplayWarning("Turning off save of the FSEQ is really not recommended. This will often require you to re-render a sequence every time you load it ... all to save yourself a couple of seconds save time.", this);
    }
}

void xLightsFrame::SetEffectAssistMode(int i)
{
    mEffectAssistMode = i;
    tempEffectAssistMode = i;
    if (mEffectAssistMode == EFFECT_ASSIST_ALWAYS_ON) {
        SetEffectAssistWindowState(true);
    } else if (mEffectAssistMode == EFFECT_ASSIST_ALWAYS_OFF) {
        SetEffectAssistWindowState(false);
    }
}

void xLightsFrame::SetEffectAssistWindowState(bool show)
{
    SetPaneVisibility("EffectAssist", show);
}

void xLightsFrame::UpdateEffectAssistWindow(Effect* effect, RenderableEffect* ren_effect)
{
    if (effect == nullptr || ren_effect == nullptr) {
        sEffectAssist->SetPanel(nullptr);
        return;
    }

    bool effect_is_supported = effectPanelManager.HasAssistPanel(ren_effect->GetId());

    if (tempEffectAssistMode == EFFECT_ASSIST_TOGGLE_MODE) {
        if (effect_is_supported) {
            SetEffectAssistWindowState(true);
        } else {
            SetEffectAssistWindowState(false);
        }
    }

    AssistPanel* panel;
    if (effect_is_supported) {
        panel = effectPanelManager.GetAssistPanel(ren_effect->GetId(), sEffectAssist, this);
    } else {
        panel = sEffectAssist->GetDefaultAssistPanel();
    }
    panel->SetEffectInfo(effect, this);
    sEffectAssist->SetPanel(panel);
}

void xLightsFrame::CheckUnsavedChanges()
{
    if (readOnlyMode) {
        return;
    }
    if (UnsavedRgbEffectsChanges) {
        // This is not necessary but it shows the user that the save button is red which I am hoping makes it clearer
        // to the user what this prompt is for
        Notebook1->SetSelection(LAYOUTTAB);

        if (wxYES == wxMessageBox("Save Models, Views, and Perspectives changes?",
                                  "Models, Views, and Perspectives Changes Confirmation", wxICON_QUESTION | wxYES_NO | wxNO_DEFAULT, this)) {
            SaveEffectsFile();
        } else {
            // Changes were explicitly discarded, so their autosave is not
            // offered back at the next load.
            ShowAutosave::RemoveIfMine(ShowAutosave::LayoutAutosavePath(CurrentDir.ToStdString(), XLIGHTS_RGBEFFECTS_FILE));
        }
    }

    if (UnsavedNetworkChanges) {
        // This is not necessary but it shows the user that the save button is red which I am hoping makes it clearer
        // to the user what this prompt is for
        Notebook1->SetSelection(LAYOUTTAB);

        if (wxYES == wxMessageBox("Save Network Setup changes?",
                                  "Networks Changes Confirmation", wxICON_QUESTION | wxYES_NO | wxNO_DEFAULT, this)) {
            SaveNetworksFile();
        }
    }

    if (UnsavedPresetChanges) {
        if (wxYES == wxMessageBox("Save Effect Preset changes?",
                                  "Effect Presets Changes Confirmation",
                                  wxICON_QUESTION | wxYES_NO | wxNO_DEFAULT, this)) {
            SavePresetsFile();
        } else {
            ShowAutosave::RemoveIfMine(ShowAutosave::LayoutAutosavePath(CurrentDir.ToStdString(), XLIGHTS_PRESETS_FILE));
        }
    }
}

static const char* DescribeUnsavedSource(std::string_view file)
{
    static const std::pair<std::string_view, const char*> areas[] = {
        { "LayoutPanel.cpp", "layout edit" },
        { "TabPreview.cpp", "layout edit" },
        { "tabSequencer.cpp", "sequencer view or perspective change" },
        { "TabSequence.cpp", "layout file update" },
        { "TabSetup.cpp", "controller change" },
        { "ColorManager.cpp", "color setting change" },
        { "xLightsAutomations.cpp", "automation command" },
        { "xLightsMain.cpp", "setting change" },
    };
    for (const auto& [f, area] : areas) {
        if (file == f) return area;
    }
    return "change";
}

void xlUnsavedFlag::LogChange(const Value& v) const
{
    std::string_view file = v.loc.file_name();
    auto slash = file.find_last_of("/\\");
    if (slash != std::string_view::npos) file.remove_prefix(slash + 1);
    if (!v.value) {
        spdlog::debug("Changes saved/discarded: {} ({}:{})", _name, file, v.loc.line());
        return;
    }
    const std::string why = !v.reason.empty() ? v.reason : (!_reason.empty() ? _reason : DescribeUnsavedSource(file));
    spdlog::info("Unsaved changes: {} - {}", _name, why);
    if (_detail.empty()) {
        spdlog::debug("    set at {}:{}", file, v.loc.line());
    } else {
        spdlog::debug("    set at {}:{} requested by {}", file, v.loc.line(), _detail);
    }
}

void xLightsFrame::MarkEffectsFileDirty(std::source_location loc)
{
    auto logger_work = spdlog::get("work");
    logger_work->debug("        MarkEffectsFileDirty.");
    spdlog::debug("MarkEffectsFileDirty called - UnsavedRgbEffectsChanges now true");

    layoutPanel->SetDirtyHiLight(true, loc);
}

void xLightsFrame::MarkPresetsDirty(std::source_location loc)
{
    UnsavedPresetChanges = { true, loc };
    UpdateLayoutSave();
}

void xLightsFrame::MarkModelsAsNeedingRender()
{
    auto logger_work = spdlog::get("work");
    logger_work->debug("        MarkModelsAsNeedingRender {}.", modelsChangeCount);
    modelsChangeCount++;
}

uint32_t xLightsFrame::GetMaxNumChannels()
{
    return std::max((uint32_t)_outputManager.GetTotalChannels(), (uint32_t)(AllModels.GetLastChannel() + 1));
}

void xLightsFrame::UpdateSequenceLength()
{
    if (CurrentSeqXmlFile->GetSequenceLoaded()) {
        wxString mss = CurrentSeqXmlFile->GetSequenceTiming();
        int ms = wxAtoi(mss);

        // Reallocating _seqData frees the channel buffer a live render job may
        // still be writing into. Only proceed if the render actually drained —
        // AbortRender() returns false if it timed out.
        if (AbortRender()) {
            ReinitSeqData(GetMaxNumChannels(), CurrentSeqXmlFile->GetSequenceDurationMS() / ms, ms);
            _sequenceElements.IncrementChangeCount(nullptr);
        } else {
            spdlog::error("Could not abort in-flight render before reallocating sequence data; skipping reallocation to avoid a crash.");
        }

        mainSequencer->PanelTimeLine->SetTimeLength(std::max(CurrentSeqXmlFile->GetSequenceDurationMS(), _sequenceElements.GetMaxEffectEndTimeMS() + 5000));
        mainSequencer->PanelTimeLine->Initialize();
        int maxZoom = mainSequencer->PanelTimeLine->GetMaxZoomLevel();
        mainSequencer->PanelTimeLine->SetFitZoom();
        mainSequencer->PanelWaveForm->SetZoomLevel(maxZoom);
        mainSequencer->PanelTimeLine->RaiseChangeTimeline();
        mainSequencer->PanelWaveForm->UpdatePlayMarker();
    }
}

// A command (automation, undo/redo, a collaborator) changed the duration or
// the alternate audio tracks.
void xLightsFrame::OnSequenceSettingsChanged(bool duration, bool altTracks)
{
    if (CurrentSeqXmlFile == nullptr || mainSequencer == nullptr) {
        return;
    }
    if (duration) {
        UpdateSequenceLength();
        SetSequenceEnd(CurrentSeqXmlFile->GetSequenceDurationMS());
    }
    if (altTracks) {
        Waveform* waveform = mainSequencer->PanelWaveForm;
        if (waveform->GetActiveAudioTrackIndex() > CurrentSeqXmlFile->GetAltTrackCount()) {
            waveform->SetActiveAudioTrackIndex(0);
        }
        if (waveform->GetMedia() == nullptr) {
            if (AudioManager* playback = GetPlaybackAudio(); playback != nullptr) {
                wxString error;
                waveform->OpenfileMedia(playback, error);
            }
        }
    }
}

void xLightsFrame::OnActionTestMenuItemSelected(wxCommandEvent& event)
{

    // save the media playing state and stop it if it is playing
    MEDIAPLAYINGSTATE mps = MEDIAPLAYINGSTATE::STOPPED;
    if (CurrentSeqXmlFile != nullptr && CurrentSeqXmlFile->GetMedia() != nullptr) {
        mps = CurrentSeqXmlFile->GetMedia()->GetPlayingState();
        if (mps == MEDIAPLAYINGSTATE::PLAYING) {
            spdlog::debug("Test: Suspending play.");
            CurrentSeqXmlFile->GetMedia()->Pause();
            SetAudioControls();
        }
    }

    bool timerRunning = OutputTimer.IsRunning();
    if (timerRunning) {
        OutputTimer.Stop();
    }

    // save the output state and turn it off
    bool output = CheckBoxLightOutput->IsChecked();
    if (output) {
        spdlog::debug("Test: Turning off output to lights.");
        DisableOutputs();
    }

    // creating the dialog can take some time so display an hourglass
    SetCursor(wxCURSOR_WAIT);

    // Make sure all the models in model groups are valid
    AllModels.ResetModelGroups();

    spdlog::debug("Test: Opening test dialog.");

    // display the test dialog
    PixelTestDialog dialog(this, &_outputManager, networkFile, &AllModels);
    dialog.ShowModal();

    spdlog::debug("Test: Test dialog closed.");

    SetCursor(wxCURSOR_DEFAULT);

    // resume output if it was set
    if (output) {
        spdlog::debug("Test: Turning back on output to lights.");
        EnableOutputs();
    }

    // Restart the timer without changing the interval
    if (timerRunning) {
        OutputTimer.Start();
    }

    // resume playing the media if it was playing
    if (mps == MEDIAPLAYINGSTATE::PLAYING) {
        spdlog::debug("Test: Resuming play.");
        CurrentSeqXmlFile->GetMedia()->Play();
        SetAudioControls();
    }
}

void xLightsFrame::SetPasteByCell()
{
    ButtonPasteByTime->SetValue(false);
    ButtonPasteByCell->SetValue(true);
    mainSequencer->SetPasteByCell(true);
    m_mgr->Update();
    EditToolBar->Refresh();
}

void xLightsFrame::SetPasteByTime()
{
    ButtonPasteByTime->SetValue(true);
    ButtonPasteByCell->SetValue(false);
    mainSequencer->SetPasteByCell(false);
    m_mgr->Update();
    EditToolBar->Refresh();
}

void xLightsFrame::OnAuiToolBarItemPasteByTimeClick(wxCommandEvent& event)
{
    SetPasteByTime();
}

void xLightsFrame::OnAuiToolBarItemPasteByCellClick(wxCommandEvent& event)
{
    SetPasteByCell();
}

void xLightsFrame::OnMenuItemConvertSelected(wxCommandEvent& event)
{
    UpdateChannelNames();
    ConvertDialog dialog(this, _seqData, &_outputManager, mediaFilename, ChannelNames, ChannelColors, ChNames);
    dialog.CenterOnParent();
    dialog.ShowModal();
}

void xLightsFrame::OnMenu_GenerateCustomModelSelected(wxCommandEvent& event)
{
    // save the media playing state and stop it if it is playing
    MEDIAPLAYINGSTATE mps = MEDIAPLAYINGSTATE::STOPPED;
    if (CurrentSeqXmlFile != nullptr && CurrentSeqXmlFile->GetMedia() != nullptr) {
        mps = CurrentSeqXmlFile->GetMedia()->GetPlayingState();
        if (mps == MEDIAPLAYINGSTATE::PLAYING) {
            CurrentSeqXmlFile->GetMedia()->Pause();
            SetAudioControls();
        }
    }

    bool timerRunning = OutputTimer.IsRunning();
    if (timerRunning) {
        OutputTimer.Stop();
    }

    // save the output state and turn it off
    bool output = CheckBoxLightOutput->IsChecked();
    if (output) {
        DisableOutputs();
    }

    // creating the dialog can take some time so display an hourglass
    SetCursor(wxCURSOR_WAIT);

    // KLightMapper scan offer: present the method picker so the user can
    // choose the classic flow, a local camera scan (Continuity Camera /
    // webcam on macOS, Media Foundation webcam on Windows), or a remote
    // RTSP/IP camera (which needs no local camera at all). The scan window
    // runs inside the KLightMapper framework (macOS) or klightmapper.dll
    // (Windows); klbridge has a backend for each. Previously gated on a
    // non-empty camera list; the Remote RTSP option makes the picker useful
    // even with no local camera.
    // The scan library can be present and loadable and still be unable to
    // record or decode: on Linux its codec tail is a companion library chosen
    // at runtime to match the host's FFmpeg, and a host with no FFmpeg runtime
    // has none to choose. Offering the picker anyway would open a scan window
    // that dies on the first frame, so fall through to the classic flow after
    // saying why — the reason names the packages to install.
    const std::string scanProblem = klbridge::ScanBackendProblem();
    const auto cams = scanProblem.empty() ? klbridge::DiscoverContinuityCameras()
                                          : std::vector<klbridge::CameraInfo>{};
    if (!scanProblem.empty()) {
        SetCursor(wxCURSOR_DEFAULT);
        DisplayWarning("Camera scanning is unavailable:\n\n" + scanProblem, this);
        SetCursor(wxCURSOR_WAIT);
    } else {
        CustomModelMethodPickerDialog picker(this, cams);
        picker.CenterOnParent();
        SetCursor(wxCURSOR_DEFAULT);
        const int picked = picker.ShowModal();
        SetCursor(wxCURSOR_WAIT);
        if (picked == wxID_OK &&
            picker.GetChoice() != CustomModelMethodPickerDialog::Choice::Classic) {
            SetCursor(wxCURSOR_DEFAULT);
            // The scan window is shown non-modally (NSWindow + SwiftUI),
            // so PresentScanWindow returns immediately. Output / timer /
            // media state stay paused for as long as the user is in the
            // scan flow because the scan pushes its own DDP traffic to
            // FPP; re-enabling outputs here would collide with that.
            // The completion (fires on the main thread once the user
            // closes the window) restores everything and adds the
            // produced .xmodel — if any — straight onto the layout via
            // the Import-Custom click-to-place flow.
            // Scan-dump persistence: each scan writes raw video +
            // per-pattern frames + state JSON into
            // <showDir>/MapFromLightsDebug/scan_<timestamp>/ so a
            // failed multi-view solve or underdetected scan can be
            // reproduced and debugged off-device.
            //
            // Pass the show folder directly — KLightMapper's
            // ScanFrameSaver.createScanDir appends "MapFromLightsDebug"
            // to whatever parent it's given. Passing an already-
            // suffixed path would produce
            // <showDir>/MapFromLightsDebug/MapFromLightsDebug/...
            const std::string& showDir = GetShowDirectory();
            const std::string scanDumpParent = showDir;
            // Shared completion: add the produced .xmodel onto the layout
            // and restore output / timer / media state. Reused by both the
            // local-camera and remote-RTSP scan entry points.
            std::function<void(std::optional<std::string>)> completion =
                [this, output, timerRunning, mps](std::optional<std::string> xmodelPath) {
                    // Add the mapped model straight onto the layout, like a
                    // vendor download: switch to the Layout tab and enter the
                    // Import-Custom click-to-place flow primed with the produced
                    // .xmodel, so the user clicks the layout to drop it. The temp
                    // file is read later, at that placement click, so it is NOT
                    // deleted here (it lives in the OS temp dir). Saving a copy is
                    // the scan window's optional "Save to File…" button's job.
                    if (xmodelPath.has_value() && !xmodelPath->empty() && layoutPanel != nullptr) {
                        Notebook1->SetSelection(LAYOUTTAB);
                        layoutPanel->BeginImportModelFromFile(*xmodelPath);
                    }
                    if (output) { EnableOutputs(); }
                    if (timerRunning) { OutputTimer.Start(); }
                    if (mps == MEDIAPLAYINGSTATE::PLAYING &&
                        CurrentSeqXmlFile != nullptr &&
                        CurrentSeqXmlFile->GetMedia() != nullptr) {
                        CurrentSeqXmlFile->GetMedia()->Play();
                        SetAudioControls();
                    }
                };
            if (picker.GetChoice() == CustomModelMethodPickerDialog::Choice::CameraScan &&
                !picker.GetSelectedCameraID().empty()) {
                klbridge::PresentScanWindow(
                    picker.GetSelectedCameraID(), scanDumpParent, completion);
                return;
            }
            if (picker.GetChoice() == CustomModelMethodPickerDialog::Choice::RTSPScan &&
                !picker.GetRTSPURL().empty()) {
                klbridge::PresentRTSPScanWindow(
                    picker.GetRTSPURL(),
                    picker.GetRTSPUsername(),
                    picker.GetRTSPPassword(),
                    scanDumpParent, completion);
                return;
            }
#ifdef XLIGHTS_HAVE_LIVE_CAMERA
            if (picker.GetChoice() == CustomModelMethodPickerDialog::Choice::WebcamTouchUp) {
                // Unlike CameraScan/RTSPScan, this drives an *existing*
                // model's nodes directly through the output system rather
                // than reconstructing a new one, so it is shown modally
                // here instead of via the async completion callback (#3791).
                {
                    CustomModelBuilderDialog dialog(this, &_outputManager, picker.GetSelectedWebcamSymbolicLink());
                    dialog.CenterOnParent();
                    dialog.ShowModal();
                }
                if (output) { EnableOutputs(); }
                if (timerRunning) { OutputTimer.Start(); }
                if (mps == MEDIAPLAYINGSTATE::PLAYING) {
                    CurrentSeqXmlFile->GetMedia()->Play();
                    SetAudioControls();
                }
                return;
            }
#endif
            // A scan was chosen but with no valid camera / URL — restore
            // and fall through to the classic dialog below.
        }
        if (picked != wxID_OK) {
            // User cancelled the picker entirely — same restore +
            // bail as the camera-scan branch.
            SetCursor(wxCURSOR_DEFAULT);
            if (output) { EnableOutputs(); }
            if (timerRunning) { OutputTimer.Start(); }
            if (mps == MEDIAPLAYINGSTATE::PLAYING) {
                CurrentSeqXmlFile->GetMedia()->Play();
                SetAudioControls();
            }
            return;
        }
        // Fell through with Classic chosen — continue to the
        // existing dialog below.
    }

    GenerateCustomModelDialog dialog(this, &_outputManager);
    dialog.CenterOnParent();
    dialog.ShowModal();

    SetCursor(wxCURSOR_DEFAULT);

    // resume output if it was set
    if (output) {
        EnableOutputs();
    }

    // restarts the timer without changing the interval
    if (timerRunning) {
        OutputTimer.Start();
    }

    // resume playing the media if it was playing
    if (mps == MEDIAPLAYINGSTATE::PLAYING) {
        CurrentSeqXmlFile->GetMedia()->Play();
        SetAudioControls();
    }
}

void xLightsFrame::OnPaneClose(wxAuiManagerEvent& event)
{
    SetFocus();
    if (event.pane != nullptr)
        event.pane->Hide();
    UpdateViewMenu();
}

#ifdef __APPLE__
static std::vector<std::filesystem::path> AddMetricKitPayloadsToReport(wxDebugReport& report);
#endif

#ifdef __WXMSW__
#ifndef WM_GETDPISCALEDSIZE
#define WM_GETDPISCALEDSIZE 0x02E4
#endif
WXLRESULT xLightsFrame::MSWWindowProc(WXUINT message, WXWPARAM wParam, WXLPARAM lParam)
{
    // Dragging the frame onto a monitor with a different scale factor: Windows would
    // grow or shrink it by the scale ratio, which can drop it back onto the previous
    // monitor and flip the DPI again and again, so the window looks stuck. Keep the
    // pixel size.
    if (message == WM_GETDPISCALEDSIZE && lParam != 0 && !IsMaximized()) {
        RECT rc;
        if (::GetWindowRect(GetHwnd(), &rc)) {
            SIZE* size = reinterpret_cast<SIZE*>(lParam);
            size->cx = rc.right - rc.left;
            size->cy = rc.bottom - rc.top;
            return TRUE;
        }
    }
    return xlFrame::MSWWindowProc(message, wParam, lParam);
}
#endif

void xLightsFrame::CreateDebugReport(xlCrashHandler* crashHandler)
{

    wxDebugReportCompress* const report = &crashHandler->GetDebugReport();

    report->SetCompressedFileDirectory(CurrentDir);

    // machine_config.txt and report.json are attached by
    // xlCrashHandler::AddSessionMetadata before this runs, so that the paths
    // that never reach here - headless, no top window, a main thread too wedged
    // to build the report - carry them too.

    wxFileName fn(CurrentDir, OutputManager::GetNetworksFileName());
    if (FileExists(fn)) {
        report->AddFile(fn.GetFullPath(), OutputManager::GetNetworksFileName());
    }
    if (FileExists(wxFileName(CurrentDir, "xlights_rgbeffects.xml"))) {
        report->AddFile(wxFileName(CurrentDir, "xlights_rgbeffects.xml").GetFullPath(), "xlights_rgbeffects.xml");
    }
    if (UnsavedRgbEffectsChanges) {
        const std::string layoutAutosave = ShowAutosave::LayoutAutosavePath(CurrentDir.ToStdString(), XLIGHTS_RGBEFFECTS_FILE);
        if (FileExists(layoutAutosave)) {
            report->AddFile(layoutAutosave, XLIGHTS_RGBEFFECTS_FILE_BACKUP);
        }
    }

    if (GetSeqXmlFileName() != "") {
        wxFileName fn2(GetSeqXmlFileName());
        if (FileExists(fn2) && !fn2.IsDir()) {
            report->AddFile(GetSeqXmlFileName(), fn2.GetName());
            wxFileName fnb(fn2.GetPath() + "/" + fn2.GetName() + ".xbkp");
            if (FileExists(fnb)) {
                report->AddFile(fnb.GetFullPath(), fnb.GetName());
            }
        } else {
            wxFileName fnb(CurrentDir + "/" + "__.xbkp");
            if (FileExists(fnb)) {
                report->AddFile(fnb.GetFullPath(), fnb.GetName());
            }
        }
    } else {
        wxFileName fnb(CurrentDir + "/" + "__.xbkp");
        if (FileExists(fnb)) {
            report->AddFile(fnb.GetFullPath(), fnb.GetName());
        }
    }

    std::string threadStatus = "User Email: " + _userEmail.ToStdString() + "\n";

    threadStatus += "\n";
    threadStatus += "Render Pool:\n";
    threadStatus += GetThreadStatusReport();

    threadStatus += "\n";
    threadStatus += "Parallel Job Pool:\n";
    threadStatus += ParallelForPool().GetStatus();

    threadStatus += "\n";
    threadStatus += "Thread traces:\n";
    std::list<std::string> traceMessages;
    TraceLog::GetTraceMessages(traceMessages);
    for (auto& a : traceMessages) {
        threadStatus += a;
        threadStatus += "\n";
    }

    report->AddText("threads.txt", threadStatus, "Threads Status");
    spdlog::critical("{}", (const char*)threadStatus.c_str());

#ifdef __APPLE__
    auto metricKitPaths = AddMetricKitPayloadsToReport(*report);
#endif

    crashHandler->ProcessCrashReport(xlCrashHandler::SendReportOptions::ASK_USER_TO_SEND);

#ifdef __APPLE__
    // ProcessCrashReport ran Process() on the wxDebugReport, so the
    // JSONs are now durable inside the compressed zip on disk
    // (uploaded too, unless the user canceled the preview). Delete the
    // sources so they don't reship in every subsequent crash zip and
    // inflate per-payload counts on the server.
    {
        std::error_code rmEc;
        for (auto const& p : metricKitPaths) {
            std::filesystem::remove(p, rmEc);
        }
    }
#endif
}

void xLightsFrame::OnMenuItemPackageDebugFiles(wxCommandEvent& event)
{
    PackageDebugFiles();
}

std::string xLightsFrame::PackageDebugFiles(bool showDialog)
{

    wxString zipFileName{ "xLightsProblem.zip" };
    wxString zipDir{ CurrentDir };

    wxLogNull logNo; // kludge: avoid "error 0" message from wxWidgets after new file is written

    if (showDialog) {
        wxFileDialog fd(this, "Zip file to create.", zipDir, zipFileName, "zip file(*.zip)|*.zip", wxFD_SAVE | wxFD_OVERWRITE_PROMPT);
        if (fd.ShowModal() == wxID_CANCEL) {
            return "";
        }
        zipFileName = fd.GetFilename();
        zipDir = fd.GetDirectory();
    }

    // make sure everything is up to date
    if (Notebook1->GetSelection() != LAYOUTTAB) {
        layoutPanel->UnSelectAllModels();
    }
    RecalcModels();

    // check the current sequence to ensure this analysis is in the log
    CheckSequence(false, false);

    spdlog::debug("Dumping registry configuration:");
    auto* config = GetXLightsConfig();
    std::string key;
    long index;
    bool ce = config->GetFirstEntry(key, index);

    while (ce) {
        std::string value = "<UNKNOWN>";
        std::string type = "<UNREAD>";
        switch (config->GetEntryType(key)) {
        case XLightsConfigAdapter::EntryType::String:
            type = "String";
            config->Read(key, &value);
            break;
        case XLightsConfigAdapter::EntryType::Boolean:
            type = "Boolean";
            value = wxString::Format("%s", config->ReadBool(key, false) ? "True" : "False").ToStdString();
            break;
        case XLightsConfigAdapter::EntryType::Integer:
            type = "Integer";
            value = wxString::Format("%ld", config->ReadLong(key, 0)).ToStdString();
            break;
        case XLightsConfigAdapter::EntryType::Float:
            type = "Float";
            value = wxString::Format("%f", config->ReadDouble(key, 0.0)).ToStdString();
            break;
        case XLightsConfigAdapter::EntryType::StringList:
            type = "StringList";
            value = nlohmann::json(config->ReadStringList(key)).dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
            break;
        case XLightsConfigAdapter::EntryType::Unknown:
            type = "Unknown";
            break;
        default:
            break;
        }

        spdlog::debug("      '{}' ({}) ='{}'", (const char*)key.c_str(), (const char*)type.c_str(), (const char*)value.c_str());

        ce = config->GetNextEntry(key, index);
    }

    wxDebugReportCompress report;
    report.SetCompressedFileBaseName(wxFileName(zipFileName).GetName());
    report.SetCompressedFileDirectory(zipDir);
    AddDebugFilesToReport(report);

    // export the models to an easy to read file
    wxString filename = wxFileName::CreateTempFileName("Models") + ".xlsx";
    std::string exportError; // automation (no dialogs): the package goes without it
    ExportModels(filename, showDialog ? nullptr : &exportError);
    wxFileName fn(filename);
    report.AddFile(fn.GetFullPath(), "All Models");

    // export the effects to an easy to read file
    if (CurrentSeqXmlFile != nullptr) {
        wxString filenamee = wxFileName::CreateTempFileName("Effects") + ".csv";
        ExportEffects(filenamee, showDialog ? nullptr : &exportError);
        wxFileName fne(filenamee);
        report.AddFile(fne.GetFullPath(), "All Effects");
        wxRemoveFile(filenamee);
    }

    report.Process();

    wxRemoveFile(filename);

    return zipDir + wxFileName::GetPathSeparator() + zipFileName;
}

static void AddLogFile(const wxString& CurrentDir, const wxString& fileName, wxDebugReport& report)
{
    wxString const filename = wxString::FromUTF8((GetLogFileFolder() / fileName.ToStdString()).string());

    if (FileExists(filename)) {
        report.AddFile(filename, fileName);
    } else if (FileExists(wxFileName(CurrentDir, fileName).GetFullPath())) {
        report.AddFile(wxFileName(CurrentDir, fileName).GetFullPath(), fileName);
    } else if (FileExists(wxFileName(wxGetCwd(), fileName).GetFullPath())) {
        report.AddFile(wxFileName(wxGetCwd(), fileName).GetFullPath(), fileName);
    }
}

#ifdef __APPLE__
// MetricKit payloads (crash / hang / CPU / disk diagnostics + daily
// metrics) accumulate in a Diagnostics/ folder next to the spdlog file.
// Apple delivers payloads ~24h after the underlying event, so the
// directory contains everything since the last upload — whichever zip
// ships next sweeps them up. The crash-zip caller deletes the listed
// paths after the report's Process() runs so the same JSON doesn't get
// re-uploaded under every subsequent build's filename.
static std::vector<std::filesystem::path> AddMetricKitPayloadsToReport(wxDebugReport& report) {
    std::vector<std::filesystem::path> added;
    std::filesystem::path diagnosticsDir = GetLogFilePath().parent_path() / "Diagnostics";
    std::error_code ec;
    if (!std::filesystem::exists(diagnosticsDir, ec) ||
        !std::filesystem::is_directory(diagnosticsDir, ec)) {
        return added;
    }
    for (auto const& entry : std::filesystem::directory_iterator(diagnosticsDir, ec)) {
        if (!entry.is_regular_file(ec)) continue;
        if (entry.path().extension().string() != ".json") continue;
        std::string fullPath = entry.path().string();
        std::string archiveName = std::string("MetricKit/") + entry.path().filename().string();
        report.AddFile(wxString::FromUTF8(fullPath), wxString::FromUTF8(archiveName));
        added.push_back(entry.path());
    }
    return added;
}
#endif

void xLightsFrame::AddDebugFilesToReport(wxDebugReport& report)
{
    // Attached in its own right rather than relied on from the log: the log
    // rotates, and once it has, nothing in the report says what machine it came
    // from.
    std::string machineConfig = GetMachineConfigSummary();
    if (!machineConfig.empty()) {
        machineConfig += "State at this report:\n" + DescribeProcessState();
        report.AddText("machine_config.txt", wxString::FromUTF8(machineConfig),
                       "Machine configuration");
    }

    wxFileName fn(CurrentDir, OutputManager::GetNetworksFileName());
    if (FileExists(fn)) {
        report.AddFile(fn.GetFullPath(), OutputManager::GetNetworksFileName());
    }
    if (FileExists(wxFileName(CurrentDir, "xlights_rgbeffects.xml"))) {
        report.AddFile(wxFileName(CurrentDir, "xlights_rgbeffects.xml").GetFullPath(), "xlights_rgbeffects.xml");
    }
    if (UnsavedRgbEffectsChanges) {
        const std::string layoutAutosave = ShowAutosave::LayoutAutosavePath(CurrentDir.ToStdString(), XLIGHTS_RGBEFFECTS_FILE);
        if (FileExists(layoutAutosave)) {
            report.AddFile(layoutAutosave, XLIGHTS_RGBEFFECTS_FILE_BACKUP);
        }
    }
    AddLogFile(CurrentDir, "xLights_spdlog.log", report);
    // if the rolled log exists, add it to just in case it has the information we need
    AddLogFile(CurrentDir, "xLights_spdlog.1.log", report);

#ifdef __APPLE__
    AddMetricKitPayloadsToReport(report);
#endif

    if (GetSeqXmlFileName() != "") {
        wxFileName fn2(GetSeqXmlFileName());
        if (FileExists(fn2) && !fn2.IsDir()) {
            report.AddFile(GetSeqXmlFileName(), fn2.GetName());
            if (mSavedChangeCount != (unsigned int)_sequenceElements.GetChangeCount()) {
                wxFileName fnb(fn2.GetPath() + "/" + fn2.GetName() + ".xbkp");
                if (FileExists(fnb)) {
                    report.AddFile(fnb.GetFullPath(), fnb.GetName());
                }
            }
        } else {
            if (mSavedChangeCount != (unsigned int)_sequenceElements.GetChangeCount()) {
                wxFileName fnb(CurrentDir + "/" + "__.xbkp");
                if (FileExists(fnb)) {
                    report.AddFile(fnb.GetFullPath(), fnb.GetName());
                }
            }
        }
    } else {
        if (mSavedChangeCount != _sequenceElements.GetChangeCount()) {
            wxFileName fnb(CurrentDir + "/" + "__.xbkp");
            if (FileExists(fnb)) {
                report.AddFile(fnb.GetFullPath(), fnb.GetName());
            }
        }
    }
    // report.AddAll(wxDebugReport::Context_Current);
}

void xLightsFrame::SaveWorkingLayout()
{
    SaveEffectsFile(true);
}

bool xLightsFrame::SaveWorking()
{
    // dont save if no file in existence
    if (CurrentSeqXmlFile == nullptr)
        return true;

    // dont save if batch rendering
    if (_renderMode || _checkSequenceMode)
        return true;

    // dont save if currently saving; false, as that save can still be cancelled
    std::unique_lock<std::mutex> lock(saveLock, std::try_to_lock);
    if (!lock.owns_lock())
        return false;

    std::string origPath = CurrentSeqXmlFile->GetFullPath();
    std::string tmp = ShowAutosave::SequenceAutosavePath(origPath);
    if (tmp.empty()) {
        tmp = origPath; // opened from an .xbkp, which autosaves in place
    }
    CurrentSeqXmlFile->SetFullPath(tmp);

    // Sync jukebox UI state to sequence data before saving
    if (GetJukeboxPanel()) {
        GetJukeboxPanel()->SyncToData(CurrentSeqXmlFile->GetJukeboxButtons());
    }
    bool b = CurrentSeqXmlFile->Save(_sequenceElements);
    if (!b) {
        wxMessageDialog msgDlg(this, "Error Saving Sequence to " + tmp,
                               "Error Saving Sequence", wxOK | wxCENTRE);
        msgDlg.ShowModal();
    }

    CurrentSeqXmlFile->SetFullPath(origPath);
    if (b) {
        ShowAutosave::WriteSidecar(tmp, ShowAutosave::BaseFor(origPath, ShowFileGuard::Instance()));
    }
    return b;
}

// XL_AUTOSAVE_SECONDS shortens the wait for the automation tests; the setting is in minutes.
static int AutoSaveDelayMS(int minutes)
{
    static const char* env = std::getenv("XL_AUTOSAVE_SECONDS");
    const long seconds = env == nullptr ? 0 : std::strtol(env, nullptr, 10);
    return seconds > 0 && seconds < minutes * 60L ? (int)seconds * 1000 : minutes * 60000;
}

void xLightsFrame::OnTimer_AutoSaveTrigger(wxTimerEvent& event)
{
    
    // dont save if currently playing or in render mode
    if (playType != PLAY_TYPE_MODEL && !_renderMode && !_checkSequenceMode && !_suspendAutoSave) {
        spdlog::debug("Autosaving backup of sequence.");
        wxStopWatch sw;
        if (mSavedChangeCount != _sequenceElements.GetChangeCount()) {
            if (_sequenceElements.GetChangeCount() != mLastAutosaveCount) {
                if (SaveWorking()) {
                    mLastAutosaveCount = _sequenceElements.GetChangeCount();
                }
            } else {
                spdlog::debug("    Autosave skipped ... no changes detected since last autosave.");
            }
        } else {
            spdlog::debug("    Autosave skipped ... no changes detected since last save.");
            mLastAutosaveCount = _sequenceElements.GetChangeCount();
        }
        if (UnsavedRgbEffectsChanges) {
            spdlog::debug("    Autosaving backup of layout.");
            SaveWorkingLayout();
        }
        if (UnsavedPresetChanges) {
            spdlog::debug("    Autosaving backup of effect presets.");
            SavePresetsFile(true);
        }
        spdlog::debug("    AutoSave took {} ms.", sw.Time());

        if (mAutoSaveInterval > 0) {
            AutoSaveTimer.StartOnce(AutoSaveDelayMS(mAutoSaveInterval));
        }
    } else {
        if (_renderMode) {
            static bool logged = false;
            if (!logged) {
                spdlog::debug("AutoSave skipped because batch rendering.");
                logged = true;
            }
        } else {
            static bool logged = false;
            if (!logged) {
                spdlog::debug("AutoSave skipped because sequence is playing or suspended.");
                logged = true;
            }
        }
        if (mAutoSaveInterval > 0) {
            AutoSaveTimer.StartOnce(1000); // try again in a short period of time as we did not actually save this time
        }
    }
}

void xLightsFrame::SetAutoSaveInterval(int nasi)
{
    if (nasi != mAutoSaveInterval) {
        auto* config = GetXLightsConfig();
        config->Write("AutoSaveInterval", nasi);
        mAutoSaveInterval = nasi;
    }
    if (mAutoSaveInterval > 0) {
        AutoSaveTimer.StartOnce(AutoSaveDelayMS(mAutoSaveInterval));
    } else {
        AutoSaveTimer.Stop();
    }
}

void xLightsFrame::AddPreviewOption(LayoutGroup* grp)
{
    bool menu_created = false;
    if (MenuItemPreviews == nullptr) {
        MenuItemPreviews = new wxMenu();
        MenuView->Insert(3, ID_MENU_ITEM_PREVIEWS, _("Previews"), MenuItemPreviews, wxEmptyString);
        menu_created = true;
    }
    // Callers add grp to LayoutGroups after this, so count the previews in the menu.
    if (MenuItemPreviews->GetMenuItemCount() == 1) {
        wxMenuItem* menu_item = new wxMenuItem(MenuItemPreviews, ID_MENU_ITEM_PREVIEWS_SHOW_ALL, _("Show All"), wxEmptyString, wxITEM_CHECK);
        MenuItemPreviews->Insert(0, menu_item);
        Connect(ID_MENU_ITEM_PREVIEWS_SHOW_ALL, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::ShowHideAllPreviewWindows, nullptr, this);
    }
    grp->AddToPreviewMenu(MenuItemPreviews);
    Connect(grp->GetMenuId(), wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::ShowHidePreviewWindow, nullptr, this);
    if (menu_created) {
        MenuItemPreviewSeparator = MenuView->InsertSeparator(4);
    }
}

void xLightsFrame::RemovePreviewOption(LayoutGroup* grp)
{
    if (MenuItemPreviews == nullptr) return;

    Disconnect(grp->GetMenuId(), wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::ShowHidePreviewWindow, nullptr, this);
    grp->RemoveFromPreviewMenu(MenuItemPreviews);
    wxMenuItem* show_all = MenuItemPreviews->FindItem(ID_MENU_ITEM_PREVIEWS_SHOW_ALL);
    if (show_all != nullptr && MenuItemPreviews->GetMenuItemCount() == 2) {
        Disconnect(ID_MENU_ITEM_PREVIEWS_SHOW_ALL, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::ShowHideAllPreviewWindows, nullptr, this);
        MenuItemPreviews->Destroy(show_all);
    }
    if (MenuItemPreviews->GetMenuItemCount() == 0) {
        MenuView->Delete(ID_MENU_ITEM_PREVIEWS);
        MenuItemPreviews = nullptr;
        MenuView->Delete(MenuItemPreviewSeparator);
    }
}

void xLightsFrame::ShowHidePreviewWindow(wxCommandEvent& event)
{
    wxMenuItem* item = MenuItemPreviews->FindItem(event.GetId());
    for (const auto& [name, grp] : LayoutGroups) {
        if (grp->GetMenuItem() == item) {
            grp->ShowPreview(item->IsChecked());
        }
    }
}

void xLightsFrame::ShowHideAllPreviewWindows(wxCommandEvent& event)
{
    wxMenuItem* first_item = MenuItemPreviews->GetMenuItems().GetFirst()->GetData();
    for (const auto& [name, grp] : LayoutGroups) {
        grp->ShowPreview(first_item->IsChecked());
    }
}

void xLightsFrame::DoAltBackup(bool prompt)
{
    if (mAltBackupDir == "" || !wxDirExists(mAltBackupDir)) {
        DisplayError(wxString::Format("Alternate backup directory location not defined or does not exist: '%s'", mAltBackupDir).ToStdString());
        return;
    }

    time_t cur;
    time(&cur);
    wxFileName newDirH;
    wxDateTime curTime(cur);

    //  first make sure there is a Backup sub directory
    wxString newDirBackup = mAltBackupDir + wxFileName::GetPathSeparator() + "Backup";
    if (!wxDirExists(newDirBackup) && !newDirH.Mkdir(newDirBackup)) {
        DisplayError(wxString::Format("Unable to create backup directory '%s'!", newDirBackup).ToStdString());
        return;
    }

    wxString newDir = mAltBackupDir + wxFileName::GetPathSeparator() + wxString::Format("Backup%c%s-%s", wxFileName::GetPathSeparator(), curTime.FormatISODate(), curTime.Format("%H%M%S"));

    if (prompt) {
        if (wxNO == wxMessageBox("All xml & xsq files under " + wxString::Format("%i", MAXBACKUPFILE_MB) + "MB in your xlights directory will be backed up to \"" +
                                     newDir + "\". Proceed?",
                                 "Backup", wxICON_QUESTION | wxYES_NO)) {
            return;
        }
    }

    if (!newDirH.Mkdir(newDir)) {
        DisplayError(wxString::Format("Unable to create directory '%s'!", newDir).ToStdString());
        return;
    }

    std::string errors;
    BackupDirectory(CurrentDir, newDir, newDir, false, _backupSubfolders, errors);

    if (errors != "") {
        DisplayError(errors, this);
    }
}

void xLightsFrame::SetMediaFolders(const std::list<std::string>& folders)
{
    
    auto* config = GetXLightsConfig();

    wxString setting;
    mediaDirectories.clear();
    for (auto const& dir : folders) {
        ObtainAccessToURL(dir);
        if (std::find(mediaDirectories.begin(), mediaDirectories.end(), dir) == mediaDirectories.end()) {
            mediaDirectories.push_back(dir);
            spdlog::debug("Adding Media directory: {}.", (const char*)dir.c_str());
            if (setting != "") {
                setting += "|";
            }
            setting += dir;
        }
    }
    config->Write("MediaDir", setting);
    FileUtils::SetFixFileDirectories(mediaDirectories);
    mediaDirectories.push_back(showDirectory);
}

void xLightsFrame::GetFSEQFolder(bool& useShow, std::string& folder)
{
    useShow = (showDirectory == fseqDirectory);
    folder = fseqDirectory;
}

void xLightsFrame::SetFSEQFolder(bool useShow, const std::string& folder)
{

    auto* config = GetXLightsConfig();

    if (useShow) {
        config->Write("FSEQLinkFlag", true);
        if (fseqDirectory == showDirectory)
            return;
        fseqDirectory = showDirectory;
    } else {
        if (wxDir::Exists(folder)) {
            ObtainAccessToURL(folder);
            config->Write("FSEQLinkFlag", false);
            if (fseqDirectory == folder)
                return;
            fseqDirectory = folder;
        } else {
            DisplayError("FSEQ directory does not exist. FSEQ folder was not changed to " + folder + ". FSEQ folder remains : " + fseqDirectory, this);
            return;
        }
    }

    SetXmlSetting("fseqDir", fseqDirectory);
    UnsavedRgbEffectsChanges = true;
    UpdateLayoutSave();

    spdlog::debug("FSEQ directory set to : {}.", (const char*)fseqDirectory.c_str());
}

void xLightsFrame::GetRenderCacheFolder(bool& useShow, std::string& folder)
{
    useShow = (showDirectory == renderCacheDirectory);
    folder = renderCacheDirectory;
}

void xLightsFrame::SetRenderCacheFolder(bool useShow, const std::string& folder)
{

    if (useShow) {
        if (renderCacheDirectory == showDirectory)
            return;
        renderCacheDirectory = showDirectory;
    } else {
        if (wxDir::Exists(folder)) {
            ObtainAccessToURL(folder);
            if (renderCacheDirectory == folder)
                return;
            renderCacheDirectory = folder;
        } else {
            DisplayError("Render Cache directory does not exist. Render Cache folder was not changed to " + folder + ". Render Cache folder remains : " + renderCacheDirectory, this);
            return;
        }
    }

    SetXmlSetting("renderCacheDir", renderCacheDirectory);
    UnsavedRgbEffectsChanges = true;
    UpdateLayoutSave();

    spdlog::debug("Render Cache directory set to : {}.", (const char*)renderCacheDirectory.c_str());
}

void xLightsFrame::GetBackupFolder(bool& useShow, std::string& folder)
{
    useShow = (showDirectory == _backupDirectory);
    folder = _backupDirectory;
}

void xLightsFrame::SetBackupFolder(bool useShow, const std::string& folder)
{

    if (useShow) {
        if (_backupDirectory == showDirectory)
            return;
        _backupDirectory = showDirectory;
    } else {
        if (wxDir::Exists(folder)) {
            ObtainAccessToURL(folder);
            if (_backupDirectory == folder)
                return;
            _backupDirectory = folder;
        } else {
            DisplayError("Backup directory does not exist. Backup folder was not changed to " + folder + ". Backup folder remains : " + _backupDirectory, this);
            return;
        }
    }

    SetXmlSetting("backupDir", _backupDirectory);
    UnsavedRgbEffectsChanges = true;
    UpdateLayoutSave();

    spdlog::debug("Backup directory set to : {}.", (const char*)_backupDirectory.c_str());
}

void xLightsFrame::GetAltBackupFolder(std::string& folder)
{
    folder = mAltBackupDir;
}

void xLightsFrame::SetAltBackupFolder(const std::string& folder)
{

    if (folder == mAltBackupDir)
        return;

    auto* config = GetXLightsConfig();

    if (folder != "" && !wxDir::Exists(folder)) {
        DisplayError("Alternate backup directory does not exist. Alternate backup folder was not changed to " + folder + ". Alternate backup folder remains : " + mAltBackupDir, this);
    } else {
        ObtainAccessToURL(folder);
        config->Write("xLightsAltBackupDir", folder);
        mAltBackupDir = folder;
        spdlog::debug("Alt Backup directory set to : {}.", (const char*)mAltBackupDir.c_str());
    }
}

void xLightsFrame::OnmAltBackupMenuItemSelected(wxCommandEvent& event)
{
    if (mAltBackupDir == "") {
        wxDirDialog dir(this, _("Select alternate backup directory"), wxEmptyString, wxDD_DEFAULT_STYLE, wxDefaultPosition, wxDefaultSize, _T("wxDirDialog"));
        if (dir.ShowModal() == wxID_OK) {
            mAltBackupDir = dir.GetPath();
            
            spdlog::info("Alternate backup location set to {}.", (const char*)mAltBackupDir.c_str());
        }
    }

    if (mAltBackupDir == "") {
        return;
    }
    if (!ObtainAccessToURL(mAltBackupDir, true)) {
        std::string orig = mAltBackupDir;
        PromptForDirectorySelection("Reselect alternate backup directory", orig);
        mAltBackupDir = orig;
    }
    SaveWorking();

    DoAltBackup();
}

void xLightsFrame::OnmExportModelsMenuItemSelected(wxCommandEvent& event)
{
    wxLogNull logNo; // kludge: avoid "error 0" message from wxWidgets after new file is written
    wxString filename = wxFileSelector(_("Choose output file"), wxEmptyString, "Export Models", wxEmptyString, "Export files (*.xlsx)|*.xlsx", wxFD_SAVE | wxFD_OVERWRITE_PROMPT);

    if (filename.IsEmpty()) {
        return;
    }

    ExportModels(filename);
    SetStatusText("Model Spreadsheet saved at " + filename);
}

void xLightsFrame::OnMenuItem_ViewLogSelected(wxCommandEvent& event)
{
    wxString filePath = GetLogFilePath().string();
    wxString fileName = GetLogFileName();

    wxString fn = "";
    if (FileExists(filePath)) {
        fn = filePath;
    } else if (FileExists(wxFileName(CurrentDir, fileName).GetFullPath())) {
        fn = wxFileName(CurrentDir, fileName).GetFullPath();
    } else if (FileExists(wxFileName(wxGetCwd(), fileName).GetFullPath())) {
        fn = wxFileName(wxGetCwd(), fileName).GetFullPath();
    }

    wxFileType* ft = wxTheMimeTypesManager->GetFileTypeFromExtension("txt");
    if (fn != "" && ft) {
        wxString command = ft->GetOpenCommand("foo.txt");
        command.Replace("foo.txt", fn);

        spdlog::debug("Viewing log file {}.", (const char*)fn.c_str());

        wxUnsetEnv("LD_PRELOAD");
        wxExecute(command);
        delete ft;
    } else {
        DisplayError(wxString::Format("Unable to show log file '%s'.", fn).ToStdString(), this);
    }
}

namespace {

void LogCheckSequenceMsg(const std::string& msg) {
    spdlog::debug("CheckSequence: " + msg);
}

// Helpers used by the wx-only network / preferences / OS sections of CheckSequence.
// The bulk of the checks delegate to SequenceChecker which has its own RecordIssue.
void LogAndTrack(CheckSequenceReport& report,
                 const std::string& sectionId, CheckSequenceReport::ReportIssue::Type type, const std::string& msg,
                 const std::string& category, size_t& errcount, size_t& warncount) {
    LogCheckSequenceMsg(msg);
    report.AddIssue(sectionId, CheckSequenceReport::ReportIssue(type, msg, category));

    if (type == CheckSequenceReport::ReportIssue::CRITICAL)
        errcount++;
    else if (type == CheckSequenceReport::ReportIssue::WARNING)
        warncount++;
}

void LogAndTrackInfo(CheckSequenceReport& report,
                     const std::string& sectionId,
                     const std::string& msg,
                     const std::string& category = "info") {
    LogCheckSequenceMsg(msg);
    report.AddIssue(sectionId, CheckSequenceReport::ReportIssue(CheckSequenceReport::ReportIssue::INFO, msg, category));
}

// Forwards SequenceChecker callbacks to the wx desktop:
//  - Reads per-check disable toggles from xLightsFrame's static accessor.
//  - Returns the desktop's render-cache preference string.
//  - Drives the wxProgressDialog the wx wrapper opened.
//  - Probes media with MediaCompatibility, the same check behind the
//    "Media compatibility warning" shown when a sequence is opened, so the
//    report and that dialog agree on every platform.
class DesktopCheckCallbacks : public SequenceCheckerCallbacks {
public:
    DesktopCheckCallbacks(xLightsFrame* frame, wxProgressDialog* prog) : _frame(frame), _prog(prog) {}

    bool IsCheckOptionDisabled(const std::string& option) const override {
        return xLightsFrame::IsCheckSequenceOptionDisabledS(option);
    }

    std::string GetRenderCacheMode() const override {
        return _frame->EnableRenderCache().ToStdString();
    }

    std::string CheckVideoCompatibility(const std::string& path) override {
        return MediaCompatibility::CheckVideoFile(path);
    }

    std::string CheckAudioCompatibility(const std::string& path) override {
        return MediaCompatibility::CheckAudioFile(path);
    }

    void OnProgress(int percent, const std::string& step) override {
        if (_prog != nullptr) {
            // SequenceChecker reports 0..100 across all four Run* calls. The
            // wrapper carves out 5..95 for the delegated checks (network/prefs
            // get 0..5 and OS checks get 95..100).
            int scaled = 5 + (percent * 90) / 100;
            _prog->Update(scaled, step);
            wxYield();
        }
    }

private:
    xLightsFrame* _frame;
    wxProgressDialog* _prog;
};

} // namespace

std::string xLightsFrame::CheckSequence(bool displayInEditor, bool writeToFile, std::string* why)
{
    // The check yields while it reads the open sequence; an automation request
    // handled in a yield must not close it.
    SequenceBusyScope busy(this, "Check Sequence");

    // make sure everything is up to date
    if (Notebook1->GetSelection() != LAYOUTTAB)
        layoutPanel->UnSelectAllModels();
    RecalcModels();

    size_t errcount = 0;
    size_t warncount = 0;
    size_t toterrcount = 0;
    size_t totwarncount = 0;

    wxFile f;
    wxFileName fnTemp;
    fnTemp.AssignTempFileName("xLightsCheckSequence");
    wxFileName fn(GetShowDirectory(), fnTemp.GetFullName() + ".html");
    wxString filename = fn.GetFullPath();
    TempFileManager::GetTempFileManager().AddTempFile(filename);

    if (writeToFile || displayInEditor) {
        f.Open(filename, wxFile::write);
        if (!f.IsOpened()) {
            if (why != nullptr) {
                *why = "Unable to create the Check Sequence results file " + filename.ToStdString() + ".";
                spdlog::error("CheckSequence: {}", *why);
            } else {
                DisplayError("Unable to create results file for Check Sequence. Aborted.", this);
            }
            return "";
        }
    }

    wxProgressDialog prog("Check Sequence", "", 100, this, wxPD_APP_MODAL | wxPD_AUTO_HIDE);
    prog.Show();
    CheckSequenceReport report;

    // Add all predefined sections
    for (const auto& section : CheckSequenceReport::REPORT_SECTIONS) {
        report.AddSection(section);
    }

    LogCheckSequenceMsg("Checking sequence.");
    LogCheckSequenceMsg("");

    LogCheckSequenceMsg("Show folder: " + GetShowDirectory());
    report.SetShowFolder(GetShowDirectory());

    if (CurrentSeqXmlFile != nullptr) {
        wxFileName fn(CurrentSeqXmlFile->GetFullPath());
        fn.SetExt("xsq");
        LogCheckSequenceMsg("Sequence: " + fn.GetFullPath());
        report.SetSequencePath(fn.GetFullPath());
    } else {
        LogCheckSequenceMsg("Sequence: No sequence open.");
    }

    LogCheckSequenceMsg("-----------------------------------------------------------------------------------------------------------------");
    LogCheckSequenceMsg("");
    LogCheckSequenceMsg("Network Checks");

    prog.Update(0, "Checking network");
    wxYield();

    wxDatagramSocket* testSocket;
    wxIPV4address addr;
    wxString fullhostname = wxGetFullHostName();
    if (_outputManager.GetGlobalForceLocalIP() != "") {
        addr.Hostname(_outputManager.GetGlobalForceLocalIP());
        testSocket = new wxDatagramSocket(addr, wxSOCKET_NOWAIT);
    } else {
        addr.AnyAddress();
        testSocket = new wxDatagramSocket(addr, wxSOCKET_NOWAIT);
        addr.Hostname(fullhostname);
        if (addr.IPAddress() == "255.255.255.255") {
            addr.Hostname(wxGetHostName());
        }
    }

    LogAndTrackInfo(report, "network", "Full host name: " + fullhostname.ToStdString(), "network_info");
    LogAndTrackInfo(report, "network", "IP Address we are outputting data from: " + addr.IPAddress().ToStdString(), "network_info");
    LogAndTrackInfo(report, "network", "If your PC has multiple network connections (such as wired and wireless) this should be the IP Address of the adapter your controllers are connected to. If it isn't your controllers may not receive output data.", "network_info");
    LogAndTrackInfo(report, "network", "If you are experiencing this problem you may need to set the local IP address to use.", "network_info");

    if (testSocket == nullptr || !testSocket->IsOk() || testSocket->Error()) {
        wxString msg("    ERR: Cannot create socket on IP address '");
        msg += addr.IPAddress();
        msg += "'. Is the network connected?    ";
        msg = msg + " Ok : " + (testSocket->IsOk() ? "TRUE" : "FALSE");
        if (testSocket != nullptr && testSocket->IsOk()) {
            msg += wxString::Format(" : Error %d : ", testSocket->LastError()) + DecodeIPError(testSocket->LastError());
        }
        LogAndTrack(report, "network", CheckSequenceReport::ReportIssue::CRITICAL, msg.ToStdString(), "socket", errcount, warncount);
    }

    if (testSocket != nullptr) {
        delete testSocket;
    }

    LogCheckSequenceMsg("");
    LogCheckSequenceMsg("IP Addresses on this machine:");
    for (const auto& it : ip_utils::GetLocalIPs()) {
        LogAndTrackInfo(report, "network", wxString::Format("    %s", it), "network_ips");
    }

    size_t errcountsave = errcount;
    size_t warncountsave = warncount;

    LogCheckSequenceMsg(wxString::Format("\nSection Errors (Network): %u. Warnings: %u", (unsigned int)errcount, (unsigned int)warncount).ToStdString());
    LogCheckSequenceMsg("-----------------------------------------------------------------------------------------------------------------");
    toterrcount += errcount;
    totwarncount += warncount;
    errcount = 0;
    warncount = 0;

    LogCheckSequenceMsg("");
    LogCheckSequenceMsg("Preference Checks");

    prog.Update(1, "Checking preferences");
    wxYield();

    LogCheckSequenceMsg("");
    LogCheckSequenceMsg("Working in a backup directory");

    if (ShowFolderIsInBackup(GetShowDirectory())) {
        wxString msg = wxString::Format("    ERR: Show directory is a (or is under a) backup show directory. %s.", GetShowDirectory());
        LogAndTrack(report, "preferences", CheckSequenceReport::ReportIssue::CRITICAL, msg.ToStdString(), "backup", errcount, warncount);
    }

    if (errcount + warncount == errcountsave + warncountsave) {
        LogCheckSequenceMsg("    No problems found");
    }

    errcountsave = errcount;
    warncountsave = warncount;

    LogCheckSequenceMsg("");
    LogCheckSequenceMsg("Potentially problematic settings");

    if (!_backupSubfolders) {
        wxString msg = wxString::Format("    WARN: Backup is not including subfolders. If you store your sequences in subfolders then they are NOT being backed up by xLights.");
        LogAndTrack(report, "preferences", CheckSequenceReport::ReportIssue::WARNING, msg.ToStdString(), "backup", errcount, warncount);
    }

    if (_suspendRender) {
        wxString msg = wxString::Format("    WARN: Rendering is currently suspended. The FSEQ data may not be up to date.");
        LogAndTrack(report, "preferences", CheckSequenceReport::ReportIssue::WARNING, msg.ToStdString(), "rendering", errcount, warncount);
    }

    if (mRenderOnSave) {
        wxString msg = wxString::Format("    WARN: Render on save is enabled ... this is generally unnecessary.");
        LogAndTrack(report, "preferences", CheckSequenceReport::ReportIssue::WARNING, msg.ToStdString(), "rendering", errcount, warncount);
    }

    if (mBackupOnSave) {
        wxString msg = wxString::Format("    WARN: Backup on save is enabled ... this creates an awful lot of backups.");
        LogAndTrack(report, "preferences", CheckSequenceReport::ReportIssue::WARNING, msg.ToStdString(), "backup", errcount, warncount);
    }

    if (!mSaveFseqOnSave) {
        wxString msg = wxString::Format("    ERR: Saving FSEQ on save is disabled ... this is almost always a bad idea.");
        LogAndTrack(report, "preferences", CheckSequenceReport::ReportIssue::CRITICAL, msg.ToStdString(), "autosave", errcount, warncount);
    }

    if (mAutoSaveInterval <= 0) {
        wxString msg = wxString::Format("    WARN: Autosave is disabled ... you will lose work if xLights abnormally terminates.");
        LogAndTrack(report, "preferences", CheckSequenceReport::ReportIssue::WARNING, msg.ToStdString(), "autosave", errcount, warncount);
    }

    if (_lowDefinitionRender) {
        wxString msg = wxString::Format("    WARN: Rendering in low definition is active.");
        LogAndTrack(report, "preferences", CheckSequenceReport::ReportIssue::WARNING, msg.ToStdString(), "rendering", errcount, warncount);
    }

    if (mBackgroundImage != "") {
        if (!wxIsReadable(mBackgroundImage) || !wxImage::CanRead(mBackgroundImage)) {
            wxString msg = wxString::Format("    ERR: Layout Background image not loadable as an image: %s.", mBackgroundImage);
            LogAndTrack(report, "preferences", CheckSequenceReport::ReportIssue::CRITICAL, msg.ToStdString(), "layout", errcount, warncount);
        }
    }

   if (errcount + warncount == errcountsave + warncountsave) {
        LogCheckSequenceMsg("    No problems found");
    }

    errcountsave = errcount;
    warncountsave = warncount;

    LogCheckSequenceMsg(wxString::Format("\nSection Errors (Preferences): %u. Warnings: %u", (unsigned int)errcount, (unsigned int)warncount).ToStdString());
    LogCheckSequenceMsg("-----------------------------------------------------------------------------------------------------------------");
    toterrcount += errcount;
    totwarncount += warncount;
    errcount = 0;
    warncount = 0;

    // Delegate the bulk of the checks to SequenceChecker (controllers, models,
    // per-effect/per-element walk, file references). The wx-only chunks above
    // (network/preferences) and below (AllObjects, OS performance probe, HTML)
    // stay here.
    DesktopCheckCallbacks cb(this, &prog);
    SequenceChecker checker(_sequenceElements, AllModels, _outputManager,
                            CurrentSeqXmlFile, GetShowDirectory(), &cb);
    checker.SetSequenceData(&_seqData);

    int sectionStartErrors = report.GetTotalErrors();
    int sectionStartWarnings = report.GetTotalWarnings();
    checker.RunControllerChecks(report);
    LogCheckSequenceMsg(wxString::Format("\nSection Errors (Controllers): %u. Warnings: %u",
                                         (unsigned int)(report.GetTotalErrors() - sectionStartErrors),
                                         (unsigned int)(report.GetTotalWarnings() - sectionStartWarnings)).ToStdString());
    LogCheckSequenceMsg("-----------------------------------------------------------------------------------------------------------------");
    toterrcount += (report.GetTotalErrors() - sectionStartErrors);
    totwarncount += (report.GetTotalWarnings() - sectionStartWarnings);

    sectionStartErrors = report.GetTotalErrors();
    sectionStartWarnings = report.GetTotalWarnings();
    checker.RunModelChecks(report);

    // ViewObjects live on xLightsFrame (wx-bound); run their settings checks
    // here so the resulting issues fold into the same Models section.
    for (const auto& it : AllObjects) {
        std::list<std::string> warnings = it.second->CheckModelSettings();
        for (const auto& w : warnings) {
            auto issueType = (w.find("WARN:") != std::string::npos)
                                 ? CheckSequenceReport::ReportIssue::WARNING
                                 : CheckSequenceReport::ReportIssue::CRITICAL;
            LogAndTrack(report, "models", issueType, w, "settings", errcount, warncount);
        }
    }

    // Controller placement boxes reference a controller by name across two
    // files, so a base show merge or a hand-edited file can leave one pointing
    // at a controller that is not here. Report it; never auto-delete, since the
    // controller may arrive on a later merge and the placement would be lost.
    for (const auto& orphan : AllObjects.GetOrphanedControllerObjects(
             [this](const std::string& n) { return _outputManager.GetController(n) != nullptr; })) {
        LogAndTrack(report, "models", CheckSequenceReport::ReportIssue::WARNING,
                    "    WARN: Controller layout object refers to controller '" + orphan + "' which does not exist. It will not be shown.",
                    "settings", errcount, warncount);
    }
    LogCheckSequenceMsg(wxString::Format("\nSection Errors (Models): %u. Warnings: %u",
                                         (unsigned int)(report.GetTotalErrors() - sectionStartErrors),
                                         (unsigned int)(report.GetTotalWarnings() - sectionStartWarnings)).ToStdString());
    LogCheckSequenceMsg("-----------------------------------------------------------------------------------------------------------------");
    toterrcount += (report.GetTotalErrors() - sectionStartErrors);
    totwarncount += (report.GetTotalWarnings() - sectionStartWarnings);
    errcount = 0;
    warncount = 0;

    sectionStartErrors = report.GetTotalErrors();
    sectionStartWarnings = report.GetTotalWarnings();
    checker.RunSequenceChecks(report);

#ifndef __WXOSX__
    // OpenGL core-profile guard for shader effects — wx-bound because the
    // canvas wrapper lives in src-ui-wx/.
    bool sequenceUsesShader = false;
    for (size_t i = 0; i < _sequenceElements.GetElementCount(MASTER_VIEW); i++) {
        Element* e = _sequenceElements.GetElement(i);
        if (e == nullptr || e->GetType() == ElementType::ELEMENT_TYPE_TIMING)
            continue;
        for (const auto& el : e->GetEffectLayers()) {
            for (const auto& ef : el->GetEffects()) {
                if (ef->GetEffectName() == "Shader") {
                    sequenceUsesShader = true;
                    break;
                }
            }
            if (sequenceUsesShader)
                break;
        }
        if (sequenceUsesShader)
            break;
    }
    if (sequenceUsesShader && mainSequencer != nullptr && mainSequencer->PanelEffectGrid != nullptr &&
        !mainSequencer->PanelEffectGrid->IsCoreProfile()) {
        wxString msg = "    ERR: Sequence has one or more shader effects but open GL version is lower than version 3. These effects may not render.";
        LogAndTrack(report, "sequence", CheckSequenceReport::ReportIssue::CRITICAL, msg.ToStdString(), "sequencegeneral", errcount, warncount);
    }
#endif

    LogCheckSequenceMsg(wxString::Format("\nSection Errors (Sequence): %u. Warnings: %u",
                                         (unsigned int)(report.GetTotalErrors() - sectionStartErrors),
                                         (unsigned int)(report.GetTotalWarnings() - sectionStartWarnings)).ToStdString());
    LogCheckSequenceMsg("-----------------------------------------------------------------------------------------------------------------");
    toterrcount += (report.GetTotalErrors() - sectionStartErrors);
    totwarncount += (report.GetTotalWarnings() - sectionStartWarnings);
    errcount = 0;
    warncount = 0;

    // RunFileReferenceChecks emits show-folder-name-repeated warnings into the
    // "os" section. Run it here so its issues are counted alongside the
    // BadDriveAccess probe below.
    sectionStartErrors = report.GetTotalErrors();
    sectionStartWarnings = report.GetTotalWarnings();
    checker.RunFileReferenceChecks(report);

    LogCheckSequenceMsg("OS Checks");

    prog.Update(95, "Checking performance");

    // Build the list of files referenced by models + effects. SequenceChecker
    // already builds this internally for RunFileReferenceChecks but doesn't
    // expose it; rebuilding here is cheap and keeps the BadDriveAccess probe
    // wx-bound (it lives on xLightsFrame).
    std::list<std::string> allfiles;
    for (const auto& it : AllModels) {
        allfiles.splice(allfiles.end(), it.second->GetFileReferences());
    }
    if (CurrentSeqXmlFile != nullptr) {
        EffectManager& em = _sequenceElements.GetEffectManager();
        for (size_t i = 0; i < _sequenceElements.GetElementCount(MASTER_VIEW); ++i) {
            Element* e = _sequenceElements.GetElement(i);
            if (e == nullptr || e->GetType() == ElementType::ELEMENT_TYPE_TIMING)
                continue;
            ModelElement* me = dynamic_cast<ModelElement*>(e);
            Model* model = me ? AllModels[me->GetModelName()] : nullptr;
            for (const auto& el : e->GetEffectLayers()) {
                for (const auto& ef : el->GetEffects()) {
                    RenderableEffect* eff = em.GetEffect(ef->GetEffectIndex());
                    if (eff != nullptr && model != nullptr) {
                        for (const auto& fr : eff->GetFileReferences(this, model, ef->GetSettings())) {
                            // Embedded media has no drive to be slow
                            if (!_sequenceElements.GetSequenceMedia().GetMediaEmbedState(fr).first) {
                                allfiles.push_back(fr);
                            }
                        }
                    }
                }
            }
        }
    }

#define SLOWDRIVE 1000
    std::list<std::pair<std::string, uint64_t>> slowaccess;
    BadDriveAccess(allfiles, slowaccess, SLOWDRIVE);
    if (slowaccess.size() > 0) {
        wxString msg = wxString::Format("    WARN: Test of access speed to files your sequence shows the following files take longer than the recommended %dms.", SLOWDRIVE / 1000);
        LogAndTrack(report, "os", CheckSequenceReport::ReportIssue::WARNING, msg.ToStdString(), "file_access", errcount, warncount);

        for (const auto& it : slowaccess) {
            msg = wxString::Format("    %.2fms  %s.", (float)((double)it.second / 1000.0), (const char*)it.first.c_str());
            LogAndTrackInfo(report, "os", msg.ToStdString(), "file_access");
        }
    }

    int osSectionErrors = report.GetTotalErrors() - sectionStartErrors;
    int osSectionWarnings = report.GetTotalWarnings() - sectionStartWarnings;
    if (osSectionErrors == 0 && osSectionWarnings == 0) {
        LogCheckSequenceMsg("    No problems found");
    }
    toterrcount += osSectionErrors;
    totwarncount += osSectionWarnings;

    LogCheckSequenceMsg(wxString::Format("\nSection Errors (OS): %u. Warnings: %u", (unsigned int)osSectionErrors, (unsigned int)osSectionWarnings).ToStdString());
    LogCheckSequenceMsg("=================================================================================================================");
    LogCheckSequenceMsg("");
    LogCheckSequenceMsg("Check sequence completed.");
    LogCheckSequenceMsg("");
    LogCheckSequenceMsg(wxString::Format("Total Errors: %u. Warnings: %u", (unsigned int)toterrcount, (unsigned int)totwarncount).ToStdString());

    prog.Update(100, "Done");
    wxYield();
    prog.Hide();

    if (f.IsOpened()) {
        wxString resourcesPath = GetResourcesDirectory();
        wxString srcCss = resourcesPath + wxFileName::GetPathSeparator() + "html" + wxFileName::GetPathSeparator() + "tailwind.min.css";
        wxString destCss = wxString(report.GetShowFolder()) + wxString(wxFileName::GetPathSeparator()) + "checksequence_tailwind.min.css";
        wxCopyFile(srcCss, destCss);
        TempFileManager::GetTempFileManager().AddTempFile(ToStdString(destCss));

        std::string html = report.GenerateHTML(IsDarkMode());
        f.Write(html.c_str(), html.length());
        f.Close();

        if (displayInEditor) {
            wxUnsetEnv("LD_PRELOAD");
            spdlog::debug("Viewing xLights Check Sequence results {}.", (const char*)filename.c_str());
            if (!wxLaunchDefaultApplication(filename)) {
                DisplayError(wxString::Format("Unable to show xLights Check Sequence results '%s'. See your log for the content.", filename).ToStdString(), this);
            }
        }
    }

    return filename;

}

namespace {

// wxMessageBox sizes itself to fit its whole message with no scrolling, so a
// long asset list pushes the OK button off-screen. Show it in a fixed-size
// dialog with a scrolling read-only text area instead, so OK stays visible
// no matter how long the list is.
void ShowScrollableMessage(wxWindow* parent, const std::string& message, const std::string& caption)
{
    wxDialog dlg(parent, wxID_ANY, caption, wxDefaultPosition, wxDefaultSize,
                 wxDEFAULT_DIALOG_STYLE | wxCAPTION | wxRESIZE_BORDER);

    auto* outer = new wxBoxSizer(wxVERTICAL);
    auto* text = new wxTextCtrl(&dlg, wxID_ANY, message, wxDefaultPosition, wxSize(600, 350),
                                 wxTE_MULTILINE | wxTE_READONLY);
    outer->Add(text, 1, wxALL | wxEXPAND, 10);

    auto* btnSizer = new wxStdDialogButtonSizer();
    btnSizer->Add(new wxButton(&dlg, wxID_OK, "OK"), 0, wxALL, 4);
    btnSizer->Realize();
    outer->Add(btnSizer, 0, wxALIGN_CENTER | wxBOTTOM, 10);

    dlg.SetSizer(outer);
    dlg.SetSize(wxSize(650, 450));
    dlg.CenterOnParent();
    dlg.ShowModal();
}

} // namespace

void xLightsFrame::ValidateEffectAssets()
{
    // One entry per problem, for the batch render progress window's Issues column.
    std::vector<std::string> issues;
    std::string missing;
    // GetAllReferencedFiles hands back embedded media exactly as stored, so the
    // embed test lands before anything touches the filesystem. Probing an
    // embedded reference would pull an evicted iCloud file all the way back down
    // to answer a question the .xsq already answers.
    for (const auto& it : _sequenceElements.GetAllReferencedFiles()) {
        if (_sequenceElements.GetSequenceMedia().GetMediaEmbedState(it).first) {
            continue;
        }
        ObtainAccessToURL(it);
        if (!FileExists(it, false)) {
            missing += it + "\n";
            issues.push_back("Missing: " + it);
        }
    }

    std::string relocated;
    {
        constexpr int MAX_RELOC_DISPLAY = 15;
        const auto& relocations = _sequenceElements.GetSequenceMedia().GetImageRelocations();
        int shown = 0;
        for (const auto& [orig, resolved] : relocations) {
            if (shown >= MAX_RELOC_DISPLAY) {
                const std::string more = std::to_string((int)relocations.size() - MAX_RELOC_DISPLAY) + " more";
                relocated += "... and " + more + " (not shown)\n";
                issues.push_back("Relocated: ... and " + more);
                break;
            }
            relocated += orig + " -> " + resolved + "\n";
            issues.push_back("Relocated: " + orig + " -> " + resolved);
            ++shown;
        }
    }

    if (_renderMode && _batchRenderDialog != nullptr) {
        _batchRenderDialog->SetIssues(issues);
    }

    if ((!_renderMode && !_checkSequenceMode) || _promptBatchRenderIssues) {
        if (missing != "") {
            ShowScrollableMessage(this, "Sequence references files which cannot be found:\nShow Folder: " + showDirectory + "\n\n" + missing + "\n Use Tools/Check Sequence for more details.", "Missing assets");
        }
        if (relocated != "") {
            ShowScrollableMessage(this, "Sequence references files which have been moved. Paths will be updated on save:\nShow Folder: " + showDirectory + "\n\n" + relocated, "Relocated assets");
        }
    }
}

void xLightsFrame::OnMenuItemCheckSequenceSelected(wxCommandEvent& event)
{
    CheckSequence(true, true);
}

void xLightsFrame::OnMenuItem_Help_ForumSelected(wxCommandEvent& event)
{
    ::wxLaunchDefaultBrowser("https://falconchristmas.com/forum/index.php?board=26.0");
}

void xLightsFrame::OnMenuItem_Help_DownloadSelected(wxCommandEvent& event)
{
    ::wxLaunchDefaultBrowser("https://xlights.org");
}

void xLightsFrame::OnMenuItem_File_NewXLightsInstance(wxCommandEvent& event)
{
#ifdef __WXOSX__
    if (!SpawnNewXLightsInstance(wxEmptyString)) {
        wxMessageBox(_("Could not locate the xLights application bundle. "
                       "A new instance can only be launched when xLights is run from a .app bundle."),
                     _("Open New xLights Instance"), wxOK | wxICON_WARNING, this);
    }
#endif
}

void xLightsFrame::OnMenuItem_Help_ReleaseNotesSelected(wxCommandEvent& event)
{
#ifdef __WXOSX__
    std::string loc = "https://raw.githubusercontent.com/xLightsSequencer/xLights/" + xlights_version_string + "/README.txt";
    std::string file = CachedFileDownloader::GetDefaultCache().GetFile(loc, CACHETIME_SESSION);
    if (file == "" || !FileExists(file)) {
        // a patch version may not have release notes so strip it off
        std::string vs = xlights_version_string;
        vs = vs.substr(0, vs.find_last_of("."));
        loc = "https://raw.githubusercontent.com/xLightsSequencer/xLights/" + vs + "/README.txt";
    }
    ::wxLaunchDefaultBrowser(loc);
#else
    wxFileType* ft = wxTheMimeTypesManager->GetFileTypeFromExtension("txt");
    if (ft) {
        wxString command = ft->GetOpenCommand("README.txt");
        wxUnsetEnv("LD_PRELOAD");
        wxExecute(command);
    }
#endif
}

void xLightsFrame::OnMenuItem_Help_Isue_TrackerSelected(wxCommandEvent& event)
{
    ::wxLaunchDefaultBrowser("https://github.com/xLightsSequencer/xLights/issues");
}

void xLightsFrame::OnMenuItem_Help_FacebookSelected(wxCommandEvent& event)
{
    ::wxLaunchDefaultBrowser("https://www.facebook.com/groups/628061113896314/");
}

int xLightsFrame::ExportNodes(wxFile& f, StrandElement* e, NodeLayer* nl, int n, std::map<std::string, int>& effectfrequency, std::map<std::string, int>& effectTotalTime, std::list<std::string>& allfiles)
{
    Model* m = AllModels[e->GetModelName()];

    int effects = 0;
    wxString type = "Node";
    wxString name = wxString::Format("%s/%s", e->GetFullName(), m != nullptr ? m->GetStrandNodeName(e->GetStrand(), n, true) : "Node " + std::to_string(n + 1));

    for (int k = 0; k < nl->GetEffectCount(); k++) {
        Effect* ef = nl->GetEffect(k);

        std::string fs = "";
        if (ef->GetEffectIndex() >= 0) {
            RenderableEffect* eff = effectManager[ef->GetEffectIndex()];
            auto files = eff->GetFileReferences(this, m, ef->GetSettings());

            for (auto it = files.begin(); it != files.end(); ++it) {
                if (fs != "") {
                    fs += ",";
                }
                fs += (*it);
            }

            allfiles.splice(allfiles.end(), files);
        }

        int duration = ef->GetEndTimeMS() - ef->GetStartTimeMS();
        if (effectfrequency.find(ef->GetEffectName()) != effectfrequency.end()) {
            effectfrequency[ef->GetEffectName()]++;
            effectTotalTime[ef->GetEffectName()] += duration;
        } else {
            effectfrequency[ef->GetEffectName()] = 1;
            effectTotalTime[ef->GetEffectName()] = duration;
        }

        SettingsMap& sm = ef->GetSettings();
        f.Write(wxString::Format("\"%s\",%02d:%02d.%03d,%02d:%02d.%03d,%02d:%02d.%03d,\"%s\",\"%s\",%s,%s\n",
                                 ef->GetEffectName(),
                                 ef->GetStartTimeMS() / 60000,
                                 (ef->GetStartTimeMS() % 60000) / 1000,
                                 ef->GetStartTimeMS() % 1000,
                                 ef->GetEndTimeMS() / 60000,
                                 (ef->GetEndTimeMS() % 60000) / 1000,
                                 ef->GetEndTimeMS() % 1000,
                                 duration / 60000,
                                 (duration % 60000) / 1000,
                                 duration % 1000,
                                 sm.Contains("X_Effect_Description") ? std::string(sm["X_Effect_Description"]) : std::string(""),
                                 name,
                                 type,
                                 fs));
        effects++;
    }

    return effects;
}

int xLightsFrame::ExportElement(wxFile& f, Element* e, std::map<std::string, int>& effectfrequency, std::map<std::string, int>& effectTotalTime, std::list<std::string>& allfiles)
{
    int effects = 0;

    if (e->GetType() != ElementType::ELEMENT_TYPE_TIMING) {
        Model* m = AllModels.GetModel(e->GetModelName());

        wxString type = "Unknown";
        switch (e->GetType()) {
        case ElementType::ELEMENT_TYPE_MODEL:
            if (m != nullptr && m->GetDisplayAs() == DisplayAsType::ModelGroup) {
                type = "Model Group";
            } else {
                type = "Model";
            }
            break;
        case ElementType::ELEMENT_TYPE_SUBMODEL:
            type = "Submodel";
            break;
        case ElementType::ELEMENT_TYPE_STRAND:
            type = "Strand";
            break;
        case ElementType::ELEMENT_TYPE_TIMING:
            type = "Timing";
            break;
        }

        for (int j = 0; j < (int)e->GetEffectLayerCount(); j++) {
            EffectLayer* el = e->GetEffectLayer(j);

            for (int k = 0; k < el->GetEffectCount(); k++) {
                Effect* ef = el->GetEffect(k);
                std::string fs = "";
                if (ef->GetEffectIndex() >= 0) {
                    RenderableEffect* eff = effectManager[ef->GetEffectIndex()];
                    auto files = eff->GetFileReferences(this, m, ef->GetSettings());

                    for (auto it = files.begin(); it != files.end(); ++it) {
                        if (fs != "") {
                            fs += ",";
                        }
                        fs += (*it);
                    }

                    allfiles.splice(allfiles.end(), files);
                }

                int duration = ef->GetEndTimeMS() - ef->GetStartTimeMS();
                if (effectfrequency.find(ef->GetEffectName()) != effectfrequency.end()) {
                    effectfrequency[ef->GetEffectName()]++;
                    effectTotalTime[ef->GetEffectName()] += duration;
                } else {
                    effectfrequency[ef->GetEffectName()] = 1;
                    effectTotalTime[ef->GetEffectName()] = duration;
                }

                SettingsMap& sm = ef->GetSettings();
                f.Write(wxString::Format("\"%s\",%02d:%02d.%03d,%02d:%02d.%03d,%02d:%02d.%03d,\"%s\",\"%s\",%s,%s\n",
                                         ef->GetEffectName(),
                                         ef->GetStartTimeMS() / 60000,
                                         (ef->GetStartTimeMS() % 60000) / 1000,
                                         ef->GetStartTimeMS() % 1000,
                                         ef->GetEndTimeMS() / 60000,
                                         (ef->GetEndTimeMS() % 60000) / 1000,
                                         ef->GetEndTimeMS() % 1000,
                                         duration / 60000,
                                         (duration % 60000) / 1000,
                                         duration % 1000,
                                         sm.Contains("X_Effect_Description") ? std::string(sm["X_Effect_Description"]) : std::string(""),
                                         (const char*)(e->GetFullName()).c_str(),
                                         type,
                                         fs));
                effects++;
            }
        }
    }

    return effects;
}

void xLightsFrame::OnMenuItem_ExportEffectsSelected(wxCommandEvent& event)
{
    if (CurrentSeqXmlFile == nullptr) {
        DisplayError("No sequence open", this);
        return;
    }

    wxLogNull logNo; // kludge: avoid "error 0" message from wxWidgets after new file is written
    wxString filename = wxFileSelector(_("Choose output file"), wxEmptyString, CurrentSeqXmlFile->GetName(), wxEmptyString, "Export files (*.csv)|*.csv", wxFD_SAVE | wxFD_OVERWRITE_PROMPT);

    if (filename.IsEmpty())
        return;

    ExportEffects(filename);
    SetStatusText("Effects CSV saved at " + filename);
}

void xLightsFrame::OnMenuItemShiftEffectsAndTimingSelected(wxCommandEvent& event)
{
    if (CurrentSeqXmlFile == nullptr)
        return;
    wxTextEntryDialog ted(this, "Enter the number of milliseconds to shift all effects and timing marks:\n\n"
        "Note: Will be rounded to the nearest timing interval.\n"
        "      Effects shifted left may be truncated or deleted.",
        "Shift Effects And Timings", "", wxOK | wxCANCEL | wxCENTER);
    if (ted.ShowModal() == wxID_OK) {
        int milliseconds = wxAtoi(ted.GetValue());
        if (CurrentSeqXmlFile->GetSequenceLoaded()) {
            wxString mss = CurrentSeqXmlFile->GetSequenceTiming();
            int ms = wxAtoi(mss);
            milliseconds /= ms;
            milliseconds *= ms;
        }
        if (selectedEffect != nullptr && selectedEffect->GetEndTimeMS() + milliseconds < 0) {
            UnselectEffect();
        }
        ShiftEffects(_sequenceElements, milliseconds, true, false, "Shift Effects And Timing");
        mainSequencer->PanelEffectGrid->Refresh();
    }
}

void xLightsFrame::OnMenuItemShiftSelectedEffectsSelected(wxCommandEvent& event)
{
    wxTextEntryDialog ted(this, "Enter the number of milliseconds to shift the selected effects:\n\n"
                                "Note: Will be rounded to the nearest timing interval.\n"
                                "      Effects shifted left may be truncated or deleted.\n"
                                "      Effects that would overlap unselected effects wont be moved.",
                          "Shift Selected Effects", "", wxOK | wxCANCEL | wxCENTER);
    if (ted.ShowModal() == wxID_OK) {
        int milliseconds = wxAtoi(ted.GetValue());
        if (CurrentSeqXmlFile->GetSequenceLoaded()) {
            wxString mss = CurrentSeqXmlFile->GetSequenceTiming();
            int ms = wxAtoi(mss);
            milliseconds /= ms;
            milliseconds *= ms;
        }
        if (selectedEffect != nullptr && selectedEffect->GetEndTimeMS() + milliseconds < 0) {
            UnselectEffect();
        }
        ShiftEffects(_sequenceElements, milliseconds, true, true, "Shift Selected Effects");
        mainSequencer->PanelEffectGrid->Refresh();
    }
}

void xLightsFrame::OnMenuItemShiftEffectsSelected(wxCommandEvent& event)
{
    if (CurrentSeqXmlFile == nullptr)
        return;
    wxTextEntryDialog ted(this, "Enter the number of milliseconds to shift all effects:\n\n"
                                "Note: Will be rounded to the nearest timing interval.\n"
                                "      Effects shifted left may be truncated or deleted.",
                          "Shift Effects", "", wxOK | wxCANCEL | wxCENTER);
    if (ted.ShowModal() == wxID_OK) {
        int milliseconds = wxAtoi(ted.GetValue());
        if (CurrentSeqXmlFile->GetSequenceLoaded()) {
            wxString mss = CurrentSeqXmlFile->GetSequenceTiming();
            int ms = wxAtoi(mss);
            milliseconds /= ms;
            milliseconds *= ms;
        }
        if (selectedEffect != nullptr && selectedEffect->GetEndTimeMS() + milliseconds < 0) {
            UnselectEffect();
        }
        ShiftEffects(_sequenceElements, milliseconds, false, false, "Shift Effects");
        mainSequencer->PanelEffectGrid->Refresh();
    }
}

// Former helpers `AddFileToZipFile`, `FixFile`, and `StripPresets`
// were removed when `PackageSequence` moved to
// `SequencePackage::Pack` in `src-core/render/`. The new packager
// walks SequenceMedia / ModelManager / ViewObjectManager directly,
// preserves show-relative paths, and rewrites external references
// on in-memory copies of rgbeffects + .xsq — no `_lost/` dumping
// and no on-disk temp files.

#pragma region Tools Menu

void xLightsFrame::OfferSaveBeforeUpload(wxWindow* parent)
{
    if (CurrentSeqXmlFile == nullptr || mSavedChangeCount == _sequenceElements.GetChangeCount() || IsNonInteractiveSave()) {
        return;
    }
    if (_collab != nullptr && _collab->IsClientDocument()) {
        // A session's sequence here is a temporary copy, and saving it means
        // a Save As; an upload uses what is already saved and rendered.
        spdlog::info("Upload: not offering to save the collaboration session's temporary copy of the sequence.");
        return;
    }
    if (wxMessageBox("Open sequence has not been saved. If you plan on uploading it to FPP then it needs to be saved. Do you want to save it now?", "Save Sequence", wxYES_NO | wxCENTRE, parent) == wxYES) {
        SaveSequence();
    }
}

void xLightsFrame::OnMenuItem_FPP_ConnectSelected(wxCommandEvent& event)
{
    // make sure everything is up to date
    if (Notebook1->GetSelection() != LAYOUTTAB)
        layoutPanel->UnSelectAllModels();
    RecalcModels();

    if (RefuseIfCollabHostOnly("upload to controllers")) {
        return;
    }
    OfferSaveBeforeUpload(this);
    FPPConnectDialog dlg(this, &_outputManager);

    dlg.ShowModal();
}

void xLightsFrame::OnMenuItemHinksPixExportSelected(wxCommandEvent& event)
{
    // make sure everything is up to date
    if (Notebook1->GetSelection() != LAYOUTTAB)
        layoutPanel->UnSelectAllModels();
    RecalcModels();

    HinksPixExportDialog dlg(this, &_outputManager, &AllModels);

    dlg.ShowModal();
}

static std::string ConvertSymbolsForPackage(const std::string& sourcefile)
{
    std::string newfile = wxFileName::CreateTempFileName("xsq").ToStdString();

    wxFile in(sourcefile);
    wxString data;
    in.ReadAll(&data);
    in.Close();

    int symbolsStart = data.Find("<EffectSymbols>");
    int symbolsEnd = data.Find("</EffectSymbols>");
    if (symbolsStart != wxNOT_FOUND && symbolsEnd != wxNOT_FOUND) {
        symbolsEnd += 16;
        if (symbolsEnd < (int)data.Length() && (data[symbolsEnd] == '\n' || data[symbolsEnd] == '\r')) {
            symbolsEnd++;
            if (symbolsEnd < (int)data.Length() && (data[symbolsEnd] == '\n' || data[symbolsEnd] == '\r')) {
                symbolsEnd++;
            }
        }
        data = data.substr(0, symbolsStart) + data.substr(symbolsEnd);
    }

    wxString result;
    size_t pos = 0;
    const wxString attrPrefix("linkedSymbol=\"");
    while (pos < data.Length()) {
        int attrStart = data.find(attrPrefix, pos);
        if (attrStart == wxNOT_FOUND) {
            result += data.substr(pos);
            break;
        }
        result += data.substr(pos, attrStart - pos);
        int valueStart = attrStart + attrPrefix.Length();
        int valueEnd = data.find("\"", valueStart);
        if (valueEnd != wxNOT_FOUND) {
            pos = valueEnd + 1;
            if (pos < data.Length() && data[pos] == ' ') {
                pos++;
            }
        } else {
            pos = valueStart;
        }
    }
    data = result;

    wxFile out(newfile, wxFile::write);
    out.Write(data);
    out.Close();

    return newfile;
}

void xLightsFrame::OnMenuItem_PackageSequenceSelected(wxCommandEvent& event)
{
    PackageSequence();
}

void xLightsFrame::OnMenuItem_EffectSymbolsSelected(wxCommandEvent& event)
{
    EffectSymbolDialog dlg(this, &_sequenceElements);
    dlg.ShowModal();
}

void xLightsFrame::OnMenuItem_ConvertSymbolsSelected(wxCommandEvent& event)
{
    if (CurrentSeqXmlFile == nullptr) {
        wxMessageBox("Please open a sequence first.", "No Sequence", wxOK | wxICON_INFORMATION, this);
        return;
    }

    EffectSymbolManager& symbolMgr = _sequenceElements.GetEffectSymbolManager();
    std::vector<EffectSymbol*> symbols = symbolMgr.GetAllSymbols();

    if (symbols.empty()) {
        wxMessageBox("There are no effect symbols in this sequence.", "No Symbols", wxOK | wxICON_INFORMATION, this);
        return;
    }

    int linkedCount = 0;
    for (const auto& symbol : symbols) {
        linkedCount += symbolMgr.GetLinkedEffects(symbol->GetId()).size();
    }

    wxString message = wxString::Format(
        "This will convert %d symbol-linked effect(s) to regular effects and remove %d symbol(s).\n\n"
        "This is useful when sharing sequences with users running older versions of xLights.\n\n"
        "Do you want to continue?",
        linkedCount, (int)symbols.size());

    if (wxMessageBox(message, "Convert Symbols to Effects", wxYES_NO | wxICON_QUESTION, this) != wxYES) {
        return;
    }

    SymbolEdits::ConvertAllToEffects(_sequenceElements);

    mainSequencer->PanelEffectGrid->Refresh();

    wxMessageBox(wxString::Format("Converted %d effect(s) and removed %d symbol(s).", linkedCount, (int)symbols.size()),
                 "Conversion Complete", wxOK | wxICON_INFORMATION, this);
}

std::string xLightsFrame::PackageSequence(bool showDialogs)
{
    if (CurrentSeqXmlFile == nullptr) {
        DisplayError("No sequence open", this);
        return "";
    }

    wxLogNull logNo; // kludge: avoid "error 0" message from wxWidgets after new file is written

    if (mSavedChangeCount != _sequenceElements.GetChangeCount() && showDialogs) {
        DisplayWarning("Your sequence has unsaved changes. These changes will not be packaged but any new referenced files will be. We suggest you consider saving and trying this again.", this);
    }

    wxFileName fn(CurrentSeqXmlFile->GetFullPath());
    wxString filename = fn.GetName() + ".xsqz";
    wxString filePath = fn.GetPath() + wxFileName::GetPathSeparator() + filename;

    bool convertSymbols = false;
    if (showDialogs) {
        wxFileDialog fd(this, "Zip file to create.", CurrentDir, filename, "zip file(*.zip;*.xsqz)|*.xsqz;*.zip", wxFD_SAVE | wxFD_OVERWRITE_PROMPT);
        if (fd.ShowModal() == wxID_CANCEL) {
            return "";
        }
        filePath = fd.GetPath();

        if (_sequenceElements.GetEffectSymbolManager().GetSymbolCount() > 0) {
            int result = wxMessageBox(
                "This sequence contains effect symbols which may not be compatible with older xLights versions.\n\n"
                "Would you like to convert symbols to regular effects for the packaged sequence?\n\n"
                "Note: Your original sequence will not be modified.",
                "Effect Symbols Detected",
                wxYES_NO | wxICON_QUESTION, this);
            convertSymbols = (result == wxYES);
        }
    }
    // make sure everything is up to date
    if (Notebook1->GetSelection() != LAYOUTTAB) {
        layoutPanel->UnSelectAllModels();
    }
    RecalcModels();

    spdlog::debug("Packaging sequence into {}.", (const char*)filePath.c_str());

    wxProgressDialog prog("Package Sequence", "", 100, this, wxPD_APP_MODAL | wxPD_AUTO_HIDE);
    prog.Show();

    // Collect the desktop-specific extras: house background image
    // and any data-layer `.iseq` sources the sequence references.
    // Pack() derives xlights_rgbeffects.xml and xlights_networks.xml
    // itself from showDir; the SequenceMedia + model / view-object
    // walks cover everything else.
    std::vector<std::string> extras;
    if (!mBackgroundImage.empty()) {
        extras.push_back(mBackgroundImage);
    }
    DataLayerSet& dataLayers = CurrentSeqXmlFile->GetDataLayers();
    for (int j = 0; j < dataLayers.GetNumLayers(); ++j) {
        DataLayer* dl = dataLayers.GetDataLayer(j);
        if (dl && dl->GetName() != "Nutcracker") {
            extras.push_back(dl->GetDataSource());
        }
    }

    // Alt audio tracks — gated inside Pack() by excludeAudio.
    std::vector<std::string> altAudio;
    for (int j = 0; j < CurrentSeqXmlFile->GetAltTrackCount(); ++j) {
        const auto& track = CurrentSeqXmlFile->GetAltTrack(j);
        if (!track.path.empty()) {
            altAudio.push_back(track.path);
        }
    }

    SequencePackOptions opts;
    opts.excludeAudio  = _excludeAudioFromPackagedSequences;
    opts.excludeVideos = _excludeVideosFromPackagedSequences;

    std::string seqXmlPath = CurrentSeqXmlFile->GetFullPath();
    std::string convertedTmp;
    if (convertSymbols) {
        convertedTmp = ConvertSymbolsForPackage(seqXmlPath);
        if (!convertedTmp.empty()) {
            seqXmlPath = convertedTmp;
        }
    }

    std::vector<std::string> packWarnings;
    bool ok = SequencePackage::Pack(
        std::filesystem::path(filePath.ToStdString()),
        CurrentDir.ToStdString(),
        seqXmlPath,
        CurrentSeqXmlFile->GetMediaFile(),
        altAudio,
        extras,
        _sequenceElements.GetSequenceMedia(),
        AllModels,
        AllObjects,
        _sequenceElements,
        opts,
        &packWarnings,
        [&prog](int pct) -> bool {
            prog.Update(pct);
            return false;
        });

    prog.Update(100);

    if (!convertedTmp.empty()) {
        ::wxRemoveFile(convertedTmp);
    }

    if (!ok) {
        spdlog::warn("Error packaging sequence into {}.", (const char*)filePath.c_str());
        if (showDialogs) {
            wxString msg = "Failed to create sequence package. See the log for details.";
            if (!packWarnings.empty()) {
                msg += "\n\nIncomplete list of problems encountered:\n";
                int shown = 0;
                for (const auto& w : packWarnings) {
                    if (shown++ >= 8) { msg += wxString::Format("  … and %zu more", packWarnings.size() - 8); break; }
                    msg += "  • " + wxString(w) + "\n";
                }
            }
            DisplayWarning(msg, this);
        }
        return "";
    }

    // Per-file problems (missing referenced files, permission-denied
    // reads on files outside the sandbox's bookmark set, etc.) don't
    // abort the pack — Pack produces the best package it can and
    // returns the list of things it skipped. Surface that to the user
    // so they know the .xsqz they just created may be missing assets.
    if (showDialogs && !packWarnings.empty()) {
        wxString msg = wxString::Format(
            "The sequence was packaged but %zu file%s couldn't be included:\n\n",
            packWarnings.size(), packWarnings.size() == 1 ? "" : "s");
        int shown = 0;
        for (const auto& w : packWarnings) {
            if (shown++ >= 15) {
                msg += wxString::Format("\n  … and %zu more — see the log for the full list",
                                        packWarnings.size() - 15);
                break;
            }
            msg += "  • " + wxString(w) + "\n";
        }
        msg += "\nThe resulting package may be incomplete. Files outside the show "
               "folder and any configured media folders can't be packaged unless "
               "they're moved or copied into one of those locations first.";
        DisplayWarning(msg, this);
    }
    return filePath;
}

bool xLightsFrame::IsInShowFolder(const std::string& file) const
{
    wxString sf(GetShowDirectory());
    wxString f(file);

#ifdef __WXMSW__
    // windows filenames are not case sensitive
    sf.LowerCase();
    f.LowerCase();
#endif
    sf.Replace("\\", "/");
    f.Replace("\\", "/");

    if (!sf.EndsWith("/")) {
        sf += "/";
    }

    return f.StartsWith(sf);
}

bool xLightsFrame::IsInShowOrMediaFolder(const std::string& file) const
{
    if (IsInShowFolder(file)) return true;

    wxString f(file);
#ifdef __WXMSW__
    f.LowerCase();
    f.Replace("\\", "/");
#else
    f.Replace("\\", "/");
#endif

    for (const auto& dir : mediaDirectories) {
        wxString md(dir);
#ifdef __WXMSW__
        md.LowerCase();
#endif
        md.Replace("\\", "/");
        if (!md.EndsWith("/")) md += "/";
        if (f.StartsWith(md)) return true;
    }
    return false;
}

std::string xLightsFrame::MakeRelativePath(const std::string& file) const
{
    if (file.empty()) return {};
    wxFileName fn(file);
    if (!fn.IsAbsolute()) return {};   // already relative

    wxString f(file);
    f.Replace("\\", "/");

    // Try show directory first
    {
        wxString sd(GetShowDirectory());
        sd.Replace("\\", "/");
#ifdef __WXMSW__
        sd.MakeLower();
        wxString fl = f.Lower();
#else
        const wxString& fl = f;
#endif
        if (!sd.EndsWith("/")) sd += "/";
#ifdef __WXMSW__
        if (fl.StartsWith(sd))
            return f.Mid(sd.Length()).ToStdString();
#else
        if (fl.StartsWith(sd))
            return f.Mid(sd.Length()).ToStdString();
#endif
    }

    // Try each media directory
    for (const auto& dir : mediaDirectories) {
        wxString md(dir);
        md.Replace("\\", "/");
#ifdef __WXMSW__
        md.MakeLower();
        wxString fl = f.Lower();
#else
        const wxString& fl = f;
#endif
        if (!md.EndsWith("/")) md += "/";
        if (fl.StartsWith(md))
            return f.Mid(md.Length()).ToStdString();
    }

    return {};
}

#define FILES_MATCH_COMPARE 8192
bool xLightsFrame::FilesMatch(const std::string& file1, const std::string& file2) const
{
    // only equal if they both exist
    if (!FileExists(file1))
        return false;
    if (!FileExists(file2))
        return false;

    // and they are the same size
    wxFileName f1(file1);
    wxFileName f2(file2);
    if (f1.GetSize() != f2.GetSize())
        return false;

    // and the first 8K matches byte for byte ... we could check it all but this seems reasonable
    wxByte buf1[FILES_MATCH_COMPARE];
    wxByte buf2[FILES_MATCH_COMPARE];
    memset(buf1, 0x00, sizeof(buf1));
    memset(buf1, 0x00, sizeof(buf2));

    wxFile ff1;
    if (ff1.Open(file1)) {
        ff1.Read(buf1, sizeof(buf1));
    }

    wxFile ff2;
    if (ff2.Open(file2)) {
        ff2.Read(buf2, sizeof(buf2));
    }

    return (memcmp(buf1, buf2, sizeof(buf1)) == 0);
}

std::string xLightsFrame::MoveToShowFolder(const std::string& file, const std::string& subdirectory, const bool reuse)
{
    
    wxFileName fn(file);

    wxString target = GetShowDirectory();
    if (target.EndsWith("/") || target.EndsWith("\\")) {
        target = target.SubString(0, target.Length() - 2);
    }
    target += subdirectory;
    wxString dir = target;

    if (!wxDir::Exists(dir)) {
        wxFileName d;
        if (!d.Mkdir(dir, wxS_DIR_DEFAULT, wxPATH_MKDIR_FULL)) {
            spdlog::error("Unable to create target folder {}.", (const char*)dir.c_str());
        }
    }

    if (target.EndsWith("/") || target.EndsWith("\\")) {
        target = target.SubString(0, target.Length() - 2);
    }

    target += wxFileName::GetPathSeparator();
    target += fn.GetFullName();

    int i = 1;
    while (FileExists(target) && !FilesMatch(file, target) && !reuse) {
        target = dir + wxFileName::GetPathSeparator() + fn.GetName() + "_" + wxString::Format("%d", i++) + "." + fn.GetExt();
    }

    if (!FileExists(target)) {
        spdlog::debug("Copying file {} to {}.", (const char*)file.c_str(), (const char*)target.c_str());
        // Hand back the original on failure: callers store the result as the
        // new reference, and a path to a file that was never written is
        // worse than the one they already had.
        if (!wxCopyFile(file, target, false)) {
            spdlog::error("Unable to copy {} to {}.", (const char*)file.c_str(), (const char*)target.c_str());
            return file;
        }
    } else if (reuse) {
        spdlog::debug("Reusing file {} for {}.", (const char*)target.c_str(), (const char*)file.c_str());
    }

    return target.ToStdString();
}

bool xLightsFrame::CleanupSequenceFileLocations()
{
    if (GetShowDirectory() == "") {
        wxMessageBox("Show directory invalid. Cleanup aborted.");
        return false;
    }

    wxString media = CurrentSeqXmlFile->GetMediaFile();
    if (!IsInShowFolder(media) && FileExists(media)) {
        CurrentSeqXmlFile->SetMediaFile(GetShowDirectory(), MoveToShowFolder(media, wxString(wxFileName::GetPathSeparator()) + "Audio"), false);
        _sequenceElements.IncrementChangeCount(nullptr);
    }

    bool changed = false;
    // One batch for observers; it records no undo step (files are moved on
    // disk and the show file is rewritten too).
    ScopedCommandBatch batch(_sequenceElements.GetCommandExecutor(), "Cleanup File Locations");
    for (size_t j = 0; j < _sequenceElements.GetElementCount(0); j++) {
        Element* e = _sequenceElements.GetElement(j);
        changed = e->CleanupFileLocations(this, effectManager) || changed;

        if (dynamic_cast<ModelElement*>(e) != nullptr) {
            for (int s = 0; s < dynamic_cast<ModelElement*>(e)->GetSubModelAndStrandCount(); s++) {
                SubModelElement* se = dynamic_cast<ModelElement*>(e)->GetSubModel(s);
                changed = se->CleanupFileLocations(this, effectManager) || changed;
            }
            for (int s = 0; s < dynamic_cast<ModelElement*>(e)->GetStrandCount(); s++) {
                StrandElement* se = dynamic_cast<ModelElement*>(e)->GetStrand(s);
                changed = se->CleanupFileLocations(this, effectManager) || changed;
            }
        }
    }

    if (changed) {
        _sequenceElements.IncrementChangeCount(nullptr);
    }

    return true;
}

bool xLightsFrame::CleanupRGBEffectsFileLocations()
{
    if (!IsInShowFolder(mBackgroundImage) && FileExists(mBackgroundImage)) {
        wxString bi = MoveToShowFolder(mBackgroundImage, wxString(wxFileName::GetPathSeparator()));
        SetPreviewBackgroundImage(bi);
        GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_RGBEFFECTS_CHANGE, "CleanupRGBEffectsFileLocations");
    }

    for (auto m : AllModels) {
        if (m.second->CleanupFileLocations(this)) {
            GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_RGBEFFECTS_CHANGE, "CleanupRGBEffectsFileLocations");
        }
    }

    for (auto m : AllObjects) {
        if (m.second->CleanupFileLocations(this)) {
            GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_RGBEFFECTS_CHANGE, "CleanupRGBEffectsFileLocations");
        }
    }

    return true;
}

void xLightsFrame::OpenShowDirectoriesDialog() {
    ShowDirectoriesDialog dlg(this);
    dlg.ShowModal();
    // Favorites may have been added, renamed or removed - the dialog can close
    // without a folder change, which is what otherwise refreshes the menu.
    RebuildFavoriteShowFoldersMenu();
}

void xLightsFrame::OnMenuItem_CleanupFileLocationsSelected(wxCommandEvent& event)
{
    if (RefuseIfLayoutLocked()) {
        return;
    }
    
    spdlog::debug("Cleaning up file locations.");
    CleanupRGBEffectsFileLocations();
    if (CurrentSeqXmlFile != nullptr) {
        SetStatusText("Cleaning up file locations.");
        CleanupSequenceFileLocations();
        SetStatusText("Cleaning up file locations ... DONE.");
        wxBell();
    } else {
        wxMessageBox("You must have a sequence opened in order to run Cleanup File Locations.", "Missing Sequence", wxOK);
    }
    spdlog::debug("Cleaning up file locations ... DONE.");
}


#pragma endregion Tools Menu

void xLightsFrame::TimerOutput(int period)
{
    if (CheckBoxLightOutput->IsChecked()) {
        RefreshSFXOutputBlockIfModelsChanged();
        _outputManager.SetManyChannels(0, &_seqData[period][0], _seqData.NumChannels());
    }
}

void xLightsFrame::PlayerError(const wxString& msg)
{
    DisplayError(msg);
}

#pragma region Settings Menu

void xLightsFrame::BuildToolbarsMenu()
{
    static const std::pair<wxString, wxString> entries[] = {
        { "Main Tool Bar", "Main Toolbar" },
        { "Play Tool Bar", "Play Toolbar" },
        { "Windows Tool Bar", "Windows Toolbar" },
        { "Edit Tool Bar", "Paste Toolbar" },
        { "View Tool Bar", "View Toolbar" },
        { "EffectsToolBar", "Effects Toolbar" },
        { "Tools Tool Bar", "Tools Toolbar" },
    };

    int pos = 0;
    for (const auto& [paneName, label] : entries) {
        wxMenuItem* item = new wxMenuItem(MenuItemToolbars, wxID_ANY, label, wxEmptyString, wxITEM_CHECK);
        MenuItemToolbars->Insert(pos++, item);
        wxString pane = paneName;
        Bind(wxEVT_MENU, [this, pane](wxCommandEvent&) { ToggleToolbarPane(pane); }, item->GetId());
        _toolbarMenuItems.emplace_back(pane, item);
    }
    MenuItemToolbars->InsertSeparator(pos++);

    // Grouped with "Show AC Ramps" (immediately below) rather than in the
    // generic list above, since both toggle AC-editing-related UI.
    wxMenuItem* acToolbarItem = new wxMenuItem(MenuItemToolbars, wxID_ANY, "AC Toolbar", wxEmptyString, wxITEM_CHECK);
    MenuItemToolbars->Insert(pos, acToolbarItem);
    Bind(wxEVT_MENU, [this](wxCommandEvent&) { ToggleToolbarPane("ACToolbar"); }, acToolbarItem->GetId());
    _toolbarMenuItems.emplace_back("ACToolbar", acToolbarItem);
}

void xLightsFrame::ToggleToolbarPane(const wxString& paneName)
{
    wxAuiPaneInfo& pane = MainAuiManager->GetPane(paneName);
    if (!pane.IsOk()) return;
    if (pane.IsShown()) {
        pane.Hide();
        if (paneName == "ACToolbar" && Button_ACDisabled->IsChecked()) {
            // Hiding the toolbar takes AC mode out of effect (IsACActive() checks
            // toolbar visibility), so bring the button/UI state in line rather than
            // leaving the normal sequencing controls stuck disabled.
            Button_ACDisabled->SetValue(false);
            ACToolbar->SetToolBitmap(ID_AUITOOLBARITEM_ACDISABLED, GetToolbarBitmapBundle("xlAC_DISABLED"));
            UpdateACToolbar();
            EnableSequenceControls(true);
        }
    } else {
        pane.Show();
    }
    MainAuiManager->Update();
    UpdateToolbarsMenu();
}

int xLightsFrame::GetStatusBarMinHeight() const
{
    int height = StatusBarSizer->CalcMin().y;
    if (_showFileBanner != nullptr) {
        // The notices are hidden until there is something to say, and the pane does
        // not grow when one is shown. They all have the same buttons and border.
        height = std::max(height, _showFileBanner->GetSizer()->CalcMin().y + 2 * StatusBarSizer->GetItem(_showFileBanner)->GetBorder());
    }
    return height;
}

void xLightsFrame::FitToolbarPanes()
{
    wxAuiPaneInfoArray& panes = MainAuiManager->GetAllPanes();
    for (size_t i = 0; i < panes.size(); ++i) {
        const wxAuiToolBar* toolbar = wxDynamicCast(panes[i].window, wxAuiToolBar);
        if (toolbar != nullptr && panes[i].IsDocked()) {
            panes[i].BestSize(toolbar->GetHintSize(panes[i].dock_direction));
        }
    }
}

void xLightsFrame::UpdateToolbarsMenu()
{
    for (auto& [paneName, item] : _toolbarMenuItems) {
        item->Check(MainAuiManager->GetPane(paneName).IsShown());
    }
}

void xLightsFrame::OnMenuItem_ShowACRampsSelected(wxCommandEvent& event)
{
    _showACRamps = MenuItem_ShowACRamps->IsChecked();
    mainSequencer->PanelEffectGrid->Refresh();
}

void xLightsFrame::SetTimingPlayOnDClick(bool b)
{
    mTimingPlayOnDClick = b;
    mainSequencer->PanelEffectGrid->SetTimingClickPlayMode(mTimingPlayOnDClick);
}

bool xLightsFrame::IsDrawRamps()
{
    return _showACRamps;
}

#pragma endregion Settings Menu
#pragma region Help Menu

void xLightsFrame::OnMenuItem_VideoTutorialsSelected(wxCommandEvent& event)
{
    ::wxLaunchDefaultBrowser("https://videos.xlights.org");
}

void xLightsFrame::DoDonate()
{
    ::wxLaunchDefaultBrowser("https://www.paypal.com/donate/?hosted_button_id=BB6366BT755H6");
}

void xLightsFrame::OnMenuItem_DonateSelected(wxCommandEvent& event)
{
#ifdef __WXOSX__
    if (IsFromAppStore()) {
        DoInAppPurchases(this);
        return;
    }
#endif
    DoDonate();
}

#pragma endregion Help Menu

#pragma region AC Sequencing

void xLightsFrame::OnAC_OnClick(wxCommandEvent& event)
{
    bool wasSelect = false;
    if (Button_ACSelect->IsChecked()) {
        wasSelect = true;
    }

    Button_ACOn->SetValue(true);
    Button_ACOff->SetValue(false);
    Button_ACTwinkle->SetValue(false);
    Button_ACShimmer->SetValue(false);
    Button_ACCascade->SetValue(false);
    if (!Button_ACIntensity->IsChecked() && !Button_ACRampUp->IsChecked() && !Button_ACRampDown->IsChecked() && !Button_ACRampUpDown->IsChecked()) {
        Button_ACIntensity->SetValue(true);
    }
    Button_ACSelect->SetValue(false);

    if (wasSelect) {
        if (mainSequencer != nullptr && mainSequencer->PanelEffectGrid != nullptr) {
            mainSequencer->PanelEffectGrid->DoACDraw();
        }
    }
}

void xLightsFrame::OnAC_OffClick(wxCommandEvent& event)
{
    bool wasSelect = false;
    if (Button_ACSelect->IsChecked()) {
        wasSelect = true;
    }

    Button_ACOn->SetValue(false);
    Button_ACOff->SetValue(true);
    Button_ACTwinkle->SetValue(false);
    Button_ACShimmer->SetValue(false);
    Button_ACCascade->SetValue(false);
    Button_ACFill->SetValue(false);
    Button_ACSelect->SetValue(false);

    if (wasSelect) {
        if (mainSequencer != nullptr && mainSequencer->PanelEffectGrid != nullptr) {
            mainSequencer->PanelEffectGrid->DoACDraw();
        }
    }
}

// People who never use AC lights only see the AC button.
void xLightsFrame::ShowACTools(bool show)
{
    ACToolbar->ShowToolsFrom(1, show);

    wxAuiPaneInfo& pane = MainAuiManager->GetPane(ACToolbar);
    // Not GetSize(): a toolbar docked at the side only turns vertical in its next idle event.
    const wxSize size = pane.IsFloating() ? ACToolbar->GetBestSize() : ACToolbar->GetHintSize(pane.dock_direction);
    if (size == pane.best_size) {
        return;
    }

    if (pane.IsDocked() && pane.IsShown()) {
        // wx pushes the toolbars behind this one away when it grows, but does not bring them back.
        const int shorter = pane.IsHorizontal() ? pane.best_size.x - size.x : pane.best_size.y - size.y;
        if (shorter > 0) {
            std::vector<wxAuiPaneInfo*> behind;
            wxAuiPaneInfoArray& panes = MainAuiManager->GetAllPanes();
            for (size_t i = 0; i < panes.size(); ++i) {
                wxAuiPaneInfo& p = panes[i];
                if (p.IsDocked() && p.IsShown() && p.dock_direction == pane.dock_direction && p.dock_layer == pane.dock_layer &&
                    p.dock_row == pane.dock_row && p.dock_pos > pane.dock_pos) {
                    behind.push_back(&p);
                }
            }
            std::sort(behind.begin(), behind.end(), [](const wxAuiPaneInfo* a, const wxAuiPaneInfo* b) { return a->dock_pos < b->dock_pos; });

            const int gripper = MainAuiManager->GetArtProvider()->GetMetricForWindow(wxAUI_DOCKART_GRIPPER_SIZE, ACToolbar);
            auto endOf = [gripper](const wxAuiPaneInfo& p) {
                return p.dock_pos + (p.IsHorizontal() ? p.best_size.x : p.best_size.y) + gripper;
            };
            int end = endOf(pane);
            for (wxAuiPaneInfo* p : behind) {
                if (p->dock_pos > end) {
                    break; // placed with free space before it: wx would not push it back there later
                }
                end = endOf(*p);
                p->dock_pos = std::max(p->dock_pos - shorter, pane.dock_pos + 1);
            }
        }
    }

    pane.BestSize(size).FloatingSize(wxDefaultSize).FloatingClientSize(wxDefaultSize);
    if (pane.IsFloating() && pane.frame != nullptr) {
        // The frame of a floating toolbar is only fitted to it when the frame is created.
        // Hidden meanwhile, so that it does not push docked toolbars away.
        const wxPoint pos = pane.floating_pos;
        const bool shown = pane.IsShown();
        pane.Dock().Hide();
        MainAuiManager->Update();
        pane.Float().Show(shown).FloatingPosition(pos).FloatingSize(wxDefaultSize).FloatingClientSize(wxDefaultSize);
    }
    MainAuiManager->Update();
}

void xLightsFrame::UpdateACToolbar(bool forceState)
{
    const bool acMode = Button_ACDisabled->IsChecked();
    if (acMode) {
        ShowACTools(true);
    }

    if (Button_ACDisabled->IsChecked() && _seqData.NumFrames() != 0 && IsACToolbarVisible() && forceState) {
        wxAuiToolBarItem* button = ACToolbar->FindTool(ID_AUITOOLBARITEM_ACON);
        int state = button->GetState();
        if (state & wxAUI_BUTTON_STATE_DISABLED) {
            EnableToolbarButton(ACToolbar, ID_AUITOOLBARITEM_ACSELECT, true);
            EnableToolbarButton(ACToolbar, ID_AUITOOLBARITEM_ACON, true);
            EnableToolbarButton(ACToolbar, ID_AUITOOLBARITEM_ACOFF, true);
            EnableToolbarButton(ACToolbar, ID_AUITOOLBARITEM_ACTWINKLE, true);
            EnableToolbarButton(ACToolbar, ID_AUITOOLBARITEM_ACSHIMMER, true);
            EnableToolbarButton(ACToolbar, ID_AUITOOLBARITEM_ACINTENSITY, true);
            EnableToolbarButton(ACToolbar, ID_AUITOOLBARITEM_ACRAMPUP, true);
            EnableToolbarButton(ACToolbar, ID_AUITOOLBARITEM_ACRAMPDOWN, true);
            EnableToolbarButton(ACToolbar, ID_AUITOOLBARITEM_ACRAMPUPDOWN, true);
            EnableToolbarButton(ACToolbar, ID_AUITOOLBARITEM_ACCASCADE, true);
            EnableToolbarButton(ACToolbar, ID_AUITOOLBARITEM_ACFILL, true);
            EnableToolbarButton(ACToolbar, ID_AUITOOLBARITEM_ACFOREGROUND, true);
            EnableToolbarButton(ACToolbar, ID_AUITOOLBARITEM_ACBACKGROUND, true);
        }
        ChoiceParm1->Enable(true);
        if (Button_ACIntensity->IsChecked()) {
            ChoiceParm2->Enable(false);
        } else {
            ChoiceParm2->Enable(true);
        }
    } else {
        EnableToolbarButton(ACToolbar, ID_AUITOOLBARITEM_ACSELECT, false);
        EnableToolbarButton(ACToolbar, ID_AUITOOLBARITEM_ACON, false);
        EnableToolbarButton(ACToolbar, ID_AUITOOLBARITEM_ACOFF, false);
        EnableToolbarButton(ACToolbar, ID_AUITOOLBARITEM_ACTWINKLE, false);
        EnableToolbarButton(ACToolbar, ID_AUITOOLBARITEM_ACSHIMMER, false);
        EnableToolbarButton(ACToolbar, ID_AUITOOLBARITEM_ACINTENSITY, false);
        EnableToolbarButton(ACToolbar, ID_AUITOOLBARITEM_ACRAMPUP, false);
        EnableToolbarButton(ACToolbar, ID_AUITOOLBARITEM_ACRAMPDOWN, false);
        EnableToolbarButton(ACToolbar, ID_AUITOOLBARITEM_ACRAMPUPDOWN, false);
        EnableToolbarButton(ACToolbar, ID_AUITOOLBARITEM_ACCASCADE, false);
        EnableToolbarButton(ACToolbar, ID_AUITOOLBARITEM_ACFILL, false);
        EnableToolbarButton(ACToolbar, ID_AUITOOLBARITEM_ACFOREGROUND, false);
        EnableToolbarButton(ACToolbar, ID_AUITOOLBARITEM_ACBACKGROUND, false);
        ChoiceParm1->Enable(false);
        ChoiceParm2->Enable(false);
    }
    if (!acMode) {
        // Only now, so that the tools go away unpressed and disabled.
        ShowACTools(false);
    }
    mainSequencer->PanelEffectGrid->Refresh();
}

void xLightsFrame::OnAC_DisableClick(wxCommandEvent& event)
{
    UpdateACToolbar();
    if (Button_ACDisabled->IsChecked() && _seqData.NumFrames() != 0 && IsACToolbarVisible()) {
        ACToolbar->SetToolBitmap(ID_AUITOOLBARITEM_ACDISABLED, GetToolbarBitmapBundle("xlAC_ENABLED"));
        Button_ACSelect->SetValue(true);
        Button_ACIntensity->SetValue(true);

        if (mainSequencer->PanelEffectGrid->GetActiveTimingElement() == nullptr || mainSequencer->PanelEffectGrid->GetActiveTimingElement()->GetEffectLayer(0)->GetEffectCount() == 0) {
            wxMessageBox("You need a timing track selected and timing marks in order to use AC mode. Ideally a timing track with lots of timing marks as you can only place effects between those marks.", "Warning", 5L, this);
        }
    } else {
        ACToolbar->SetToolBitmap(ID_AUITOOLBARITEM_ACDISABLED, GetToolbarBitmapBundle("xlAC_DISABLED"));
    }
    UpdateACToolbar();
    // MainAuiManager->Update();
    EnableSequenceControls(true);
}

#pragma endregion AC Sequencing

void xLightsFrame::OnACToolbarDropdown(wxAuiToolBarEvent& event)
{
}

void xLightsFrame::OnAC_ShimmerClick(wxCommandEvent& event)
{
    bool wasSelect = false;
    if (Button_ACSelect->IsChecked()) {
        wasSelect = true;
    }

    Button_ACOn->SetValue(false);
    Button_ACOff->SetValue(false);
    Button_ACTwinkle->SetValue(false);
    Button_ACShimmer->SetValue(true);
    Button_ACSelect->SetValue(false);
    if (!Button_ACIntensity->IsChecked() && !Button_ACRampUp->IsChecked() && !Button_ACRampDown->IsChecked() && !Button_ACRampUpDown->IsChecked()) {
        Button_ACIntensity->SetValue(true);
    }

    if (wasSelect) {
        if (mainSequencer != nullptr && mainSequencer->PanelEffectGrid != nullptr) {
            mainSequencer->PanelEffectGrid->DoACDraw();
        }
    }
}

void xLightsFrame::OnAC_TwinkleClick(wxCommandEvent& event)
{
    bool wasSelect = false;
    if (Button_ACSelect->IsChecked()) {
        wasSelect = true;
    }

    Button_ACOn->SetValue(false);
    Button_ACOff->SetValue(false);
    Button_ACTwinkle->SetValue(true);
    Button_ACShimmer->SetValue(false);
    Button_ACSelect->SetValue(false);
    if (!Button_ACIntensity->IsChecked() && !Button_ACRampUp->IsChecked() && !Button_ACRampDown->IsChecked() && !Button_ACRampUpDown->IsChecked()) {
        Button_ACIntensity->SetValue(true);
    }

    if (wasSelect) {
        if (mainSequencer != nullptr && mainSequencer->PanelEffectGrid != nullptr) {
            mainSequencer->PanelEffectGrid->DoACDraw();
        }
    }
}

bool xLightsFrame::IsACActive()
{
    return _seqData.NumFrames() != 0 && IsACToolbarVisible() && Button_ACDisabled->IsChecked();
}

void xLightsFrame::OnAC_BackgroundClick(wxCommandEvent& event)
{
    Button_ACForeground->SetValue(false);
}

void xLightsFrame::OnAC_ForegroundClick(wxCommandEvent& event)
{
    Button_ACBackground->SetValue(false);
}

void xLightsFrame::OnAC_CascadeClick(wxCommandEvent& event)
{
    bool wasSelect = false;
    if (Button_ACSelect->IsChecked()) {
        wasSelect = true;
    }

    if (!Button_ACCascade->IsChecked()) {
        if (!Button_ACOn->IsChecked() && !Button_ACOff->IsChecked() && !Button_ACTwinkle->IsChecked() && !Button_ACShimmer->IsChecked()) {
            Button_ACSelect->SetValue(true);
        }
        if (!Button_ACRampUp->IsChecked() && !Button_ACRampDown->IsChecked() && !Button_ACRampUpDown->IsChecked()) {
            Button_ACIntensity->SetValue(true);
        }
    } else {
        Button_ACIntensity->SetValue(false);
        Button_ACRampUp->SetValue(false);
        Button_ACRampDown->SetValue(false);
        Button_ACRampUpDown->SetValue(false);
        Button_ACFill->SetValue(false);
        Button_ACForeground->SetValue(false);
        Button_ACBackground->SetValue(false);
    }

    if (Button_ACFill->IsChecked()) {
        EnableToolbarButton(ACToolbar, ID_AUITOOLBARITEM_ACOFF, false);
    } else {
        EnableToolbarButton(ACToolbar, ID_AUITOOLBARITEM_ACOFF, true);
    }

    if (Button_ACCascade->IsChecked() && wasSelect) {
        if (mainSequencer != nullptr && mainSequencer->PanelEffectGrid != nullptr) {
            mainSequencer->PanelEffectGrid->DoACDraw();
        }
    }
}

void xLightsFrame::OnAC_FillClick(wxCommandEvent& event)
{
    bool wasSelect = false;
    if (Button_ACSelect->IsChecked()) {
        wasSelect = true;
    }

    if (Button_ACFill->IsChecked()) {
        EnableToolbarButton(ACToolbar, ID_AUITOOLBARITEM_ACOFF, false);
        Button_ACForeground->SetValue(false);
        Button_ACBackground->SetValue(false);
    } else {
        EnableToolbarButton(ACToolbar, ID_AUITOOLBARITEM_ACOFF, true);
    }

    Button_ACCascade->SetValue(false);

    if (!Button_ACOn->IsChecked() && !Button_ACTwinkle->IsChecked() && !Button_ACShimmer->IsChecked()) {
        if (Button_ACFill->IsChecked()) {
            Button_ACOn->SetValue(true);
        } else {
            if (!Button_ACOff->IsChecked()) {
                Button_ACSelect->SetValue(true);
            }
        }
    }

    if (!Button_ACIntensity->IsChecked() && !Button_ACRampUp->IsChecked() && !Button_ACRampDown->IsChecked() && !Button_ACRampUpDown->IsChecked()) {
        Button_ACIntensity->SetValue(true);
    }

    if (wasSelect && Button_ACFill->IsChecked()) {
        if (mainSequencer != nullptr && mainSequencer->PanelEffectGrid != nullptr) {
            mainSequencer->PanelEffectGrid->DoACDraw();
        }
    }
}

void xLightsFrame::OnAC_RampUpDownClick(wxCommandEvent& event)
{
    bool wasSelect = false;
    if (Button_ACSelect->IsChecked()) {
        wasSelect = true;
    }

    Button_ACIntensity->SetValue(false);
    Button_ACRampUp->SetValue(false);
    Button_ACRampDown->SetValue(false);
    Button_ACRampUpDown->SetValue(true);
    Button_ACFill->SetValue(false);
    Button_ACCascade->SetValue(false);
    if (Button_ACOff->IsChecked()) {
        Button_ACOff->SetValue(false);
        Button_ACOn->SetValue(true);
    }
    ChoiceParm2->Enable(true);
    ChoiceParm1->SetStringSelection(wxString::Format("%i", _acParm1RampUpDown));
    ChoiceParm2->SetStringSelection(wxString::Format("%i", _acParm2RampUpDown));

    if (wasSelect) {
        if (mainSequencer != nullptr && mainSequencer->PanelEffectGrid != nullptr) {
            mainSequencer->PanelEffectGrid->DoACDraw();
        }
    }
}

void xLightsFrame::OnAC_RampDownClick(wxCommandEvent& event)
{
    bool wasSelect = false;
    if (Button_ACSelect->IsChecked()) {
        wasSelect = true;
    }

    Button_ACIntensity->SetValue(false);
    Button_ACRampUp->SetValue(false);
    Button_ACRampDown->SetValue(true);
    Button_ACRampUpDown->SetValue(false);
    Button_ACFill->SetValue(false);
    Button_ACCascade->SetValue(false);
    if (Button_ACOff->IsChecked()) {
        Button_ACOff->SetValue(false);
        Button_ACOn->SetValue(true);
        Button_ACSelect->SetValue(false);
    }
    ChoiceParm2->Enable(true);
    ChoiceParm1->SetStringSelection(wxString::Format("%i", _acParm1RampDown));
    ChoiceParm2->SetStringSelection(wxString::Format("%i", _acParm2RampDown));

    if (wasSelect) {
        if (mainSequencer != nullptr && mainSequencer->PanelEffectGrid != nullptr) {
            mainSequencer->PanelEffectGrid->DoACDraw();
        }
    }
}

void xLightsFrame::OnAC_RampUpClick(wxCommandEvent& event)
{
    bool wasSelect = false;
    if (Button_ACSelect->IsChecked()) {
        wasSelect = true;
    }

    Button_ACIntensity->SetValue(false);
    Button_ACRampUp->SetValue(true);
    Button_ACRampDown->SetValue(false);
    Button_ACRampUpDown->SetValue(false);
    Button_ACFill->SetValue(false);
    Button_ACCascade->SetValue(false);
    if (Button_ACOff->IsChecked()) {
        Button_ACOff->SetValue(false);
        Button_ACOn->SetValue(true);
        Button_ACSelect->SetValue(false);
    }
    ChoiceParm2->Enable(true);
    ChoiceParm1->SetStringSelection(wxString::Format("%i", _acParm1RampUp));
    ChoiceParm2->SetStringSelection(wxString::Format("%i", _acParm2RampUp));

    if (wasSelect) {
        if (mainSequencer != nullptr && mainSequencer->PanelEffectGrid != nullptr) {
            mainSequencer->PanelEffectGrid->DoACDraw();
        }
    }
}

void xLightsFrame::OnAC_IntensityClick(wxCommandEvent& event)
{
    bool wasSelect = false;
    if (Button_ACSelect->IsChecked()) {
        wasSelect = true;
    }

    Button_ACIntensity->SetValue(true);
    Button_ACRampUp->SetValue(false);
    Button_ACRampDown->SetValue(false);
    Button_ACRampUpDown->SetValue(false);
    Button_ACFill->SetValue(false);
    Button_ACCascade->SetValue(false);
    if (Button_ACOff->IsChecked()) {
        Button_ACOff->SetValue(false);
        Button_ACOn->SetValue(true);
        Button_ACSelect->SetValue(false);
    }
    ChoiceParm2->Enable(false);
    ChoiceParm1->SetStringSelection(wxString::Format("%i", _acParm1Intensity));

    if (wasSelect) {
        if (mainSequencer != nullptr && mainSequencer->PanelEffectGrid != nullptr) {
            mainSequencer->PanelEffectGrid->DoACDraw();
        }
    }
}

void xLightsFrame::GetACSettings(ACTYPE& type, ACSTYLE& style, ACTOOL& tool, ACMODE& mode)
{
    if (Button_ACSelect->IsChecked()) {
        type = ACTYPE::SELECT;
    } else if (Button_ACOn->IsChecked()) {
        type = ACTYPE::ON;
    } else if (Button_ACOff->IsChecked()) {
        type = ACTYPE::OFF;
    } else if (Button_ACTwinkle->IsChecked()) {
        type = ACTYPE::TWINKLE;
    } else if (Button_ACShimmer->IsChecked()) {
        type = ACTYPE::SHIMMER;
    }

    if (Button_ACIntensity->IsChecked()) {
        style = ACSTYLE::INTENSITY;
    } else if (Button_ACRampUp->IsChecked()) {
        style = ACSTYLE::RAMPUP;
    } else if (Button_ACRampDown->IsChecked()) {
        style = ACSTYLE::RAMPDOWN;
    } else if (Button_ACRampUpDown->IsChecked()) {
        style = ACSTYLE::RAMPUPDOWN;
    }

    tool = ACTOOL::TOOLNIL;
    if (Button_ACFill->IsChecked()) {
        tool = ACTOOL::FILL;
    } else if (Button_ACCascade->IsChecked()) {
        tool = ACTOOL::CASCADE;
    }

    mode = ACMODE::MODENIL;
    if (Button_ACForeground->IsChecked()) {
        mode = ACMODE::FOREGROUND;
    } else if (Button_ACBackground->IsChecked()) {
        mode = ACMODE::BACKGROUND;
    }
}

int xLightsFrame::GetACIntensity()
{
    return _acParm1Intensity;
}

void xLightsFrame::GetACRampValues(int& a, int& b)
{
    a = 0;
    b = 100;
    if (Button_ACRampUp->IsChecked()) {
        a = std::min(_acParm1RampUp, _acParm2RampUp);
        b = std::max(_acParm1RampUp, _acParm2RampUp);
    } else if (Button_ACRampDown->IsChecked()) {
        a = std::max(_acParm1RampDown, _acParm2RampDown);
        b = std::min(_acParm1RampDown, _acParm2RampDown);
    } else if (Button_ACRampUpDown->IsChecked()) {
        a = _acParm1RampUpDown;
        b = _acParm2RampUpDown;
    }
}

void xLightsFrame::OnChoiceParm1Select(wxCommandEvent& event)
{
    if (Button_ACIntensity->IsChecked()) {
        _acParm1Intensity = wxAtoi(ChoiceParm1->GetStringSelection());
    } else if (Button_ACRampUp->IsChecked()) {
        _acParm1RampUp = wxAtoi(ChoiceParm1->GetStringSelection());
    } else if (Button_ACRampDown->IsChecked()) {
        _acParm1RampDown = wxAtoi(ChoiceParm1->GetStringSelection());
    } else if (Button_ACRampUpDown->IsChecked()) {
        _acParm1RampUpDown = wxAtoi(ChoiceParm1->GetStringSelection());
    }
}

void xLightsFrame::OnChoiceParm2Select(wxCommandEvent& event)
{
    if (Button_ACRampUp->IsChecked()) {
        _acParm2RampUp = wxAtoi(ChoiceParm2->GetStringSelection());
    } else if (Button_ACRampDown->IsChecked()) {
        _acParm2RampDown = wxAtoi(ChoiceParm2->GetStringSelection());
    } else if (Button_ACRampUpDown->IsChecked()) {
        _acParm2RampUpDown = wxAtoi(ChoiceParm2->GetStringSelection());
    }
}

void xLightsFrame::OnAC_SelectClick(wxCommandEvent& event)
{
    Button_ACOn->SetValue(false);
    Button_ACOff->SetValue(false);
    Button_ACTwinkle->SetValue(false);
    Button_ACShimmer->SetValue(false);
    Button_ACSelect->SetValue(true);
    Button_ACFill->SetValue(false);
    Button_ACCascade->SetValue(false);
    if (!Button_ACIntensity->IsChecked() && !Button_ACRampUp->IsChecked() && !Button_ACRampDown->IsChecked() && !Button_ACRampUpDown->IsChecked()) {
        Button_ACIntensity->SetValue(true);
    }
}

void xLightsFrame::SetACSettings(ACTOOL tool)
{
    wxCommandEvent event;
    switch (tool) {
    case ACTOOL::CASCADE:
        Button_ACCascade->SetValue(true);
        OnAC_CascadeClick(event);
        break;
    case ACTOOL::FILL:
        Button_ACFill->SetValue(true);
        OnAC_FillClick(event);
        break;
    default:
        break;
    }

    if (Button_ACSelect->IsChecked() || Button_ACOff->IsChecked()) {
        Button_ACOn->SetValue(true);
        Button_ACSelect->SetValue(false);
        Button_ACOff->SetValue(false);
    }
    ACToolbar->Refresh();
}

void xLightsFrame::SetACSettings(ACSTYLE style)
{
    if (Button_ACSelect->IsChecked() || Button_ACOff->IsChecked()) {
        Button_ACOn->SetValue(true);
        Button_ACSelect->SetValue(false);
        Button_ACOff->SetValue(false);
    }

    wxCommandEvent event;
    switch (style) {
    case ACSTYLE::INTENSITY:
        Button_ACIntensity->SetValue(true);
        OnAC_IntensityClick(event);
        break;
    case ACSTYLE::RAMPUP:
        Button_ACRampUp->SetValue(true);
        OnAC_RampUpClick(event);
        break;
    case ACSTYLE::RAMPDOWN:
        Button_ACRampDown->SetValue(true);
        OnAC_RampDownClick(event);
        break;
    case ACSTYLE::RAMPUPDOWN:
        Button_ACRampUpDown->SetValue(true);
        OnAC_RampUpDownClick(event);
        break;
    default:
        break;
    }
    ACToolbar->Refresh();
}

void xLightsFrame::SetACSettings(ACMODE mode)
{
    wxCommandEvent event;
    switch (mode) {
    case ACMODE::FOREGROUND:
        Button_ACForeground->SetValue(true);
        OnAC_ForegroundClick(event);
        break;
    case ACMODE::BACKGROUND:
        Button_ACBackground->SetValue(true);
        OnAC_BackgroundClick(event);
        break;
    default:
        break;
    }
    ACToolbar->Refresh();
}

void xLightsFrame::SetACSettings(ACTYPE type)
{
    wxCommandEvent event;
    switch (type) {
    case ACTYPE::SELECT:
        Button_ACSelect->SetValue(true);
        OnAC_SelectClick(event);
        break;
    case ACTYPE::OFF:
        Button_ACOff->SetValue(true);
        OnAC_OffClick(event);
        break;
    case ACTYPE::ON:
        Button_ACOn->SetValue(true);
        OnAC_OnClick(event);
        break;
    case ACTYPE::SHIMMER:
        Button_ACShimmer->SetValue(true);
        OnAC_ShimmerClick(event);
        break;
    case ACTYPE::TWINKLE:
        Button_ACTwinkle->SetValue(true);
        OnAC_TwinkleClick(event);
        break;
    default:
        break;
    }

    if (Button_ACOn->IsChecked() || Button_ACShimmer->IsChecked() || Button_ACTwinkle->IsChecked()) {
        if (!Button_ACIntensity->IsChecked() && !Button_ACRampUp->IsChecked() && !Button_ACRampDown->IsChecked() && !Button_ACRampUpDown->IsChecked()) {
            Button_ACIntensity->SetValue(true);
        }
    }
    ACToolbar->Refresh();
}

void xLightsFrame::OnMenuItem_PerspectiveAutosaveSelected(wxCommandEvent& event)
{
    _autoSavePerspecive = MenuItem_PerspectiveAutosave->IsChecked();
}

int xLightsFrame::SuppressDuplicateFrames() const
{
    return _outputManager.GetSuppressFrames();
}

void xLightsFrame::SetSuppressDuplicateFrames(int i)
{
    if (i == _outputManager.GetSuppressFrames()) {
        return;
    }
    _outputManager.SetSuppressFrames(i);
    NetworkChange();
}

void xLightsFrame::SetPlayControlsOnPreview(bool b)
{
    _playControlsOnPreview = b;
    _housePreviewPanel->SetToolbar(_playControlsOnPreview);
    _housePreviewPanel->PostSizeEvent();
}

void xLightsFrame::SetShowBaseShowFolder(bool b)
{
    bool changed = _showBaseShowFolder != b;
    _showBaseShowFolder = b;
    if (!b) {
        _outputManager.SetBaseShowDir("");
        _outputManager.SetAutoUpdateFromBaseShowDir(false);
        if (changed)
            _outputModelManager.AddASAPWork(OutputModelManager::WORK_NETWORK_CHANGE, "SetShowBaseShowFolder");

        _effectPresetsInitialized = false;
        if (EffectTreeDlg != nullptr && m_mgr->GetPane("EffectPresets").IsShown()) {
            EffectTreeDlg->InitItems(_effectPresetManager);
            _effectPresetsInitialized = true;
        }
    }
    if (layoutPanel != nullptr) {
        layoutPanel->UpdateDirectoriesFooter();
    }
}

void xLightsFrame::SetAutoShowHousePreview(bool b)
{
    _autoShowHousePreview = b;
}

ModelPreview* xLightsFrame::GetHousePreviewModelPreview() const
{
    return _housePreviewPanel != nullptr ? _housePreviewPanel->GetModelPreview() : nullptr;
}

void xLightsFrame::SetHousePreviewKeepOnTop(bool b)
{
    _housePreviewKeepOnTop = b;
    wxConfigBase::Get()->Write("xLightsHousePreviewKeepOnTop", b);
}

void xLightsFrame::SetZoomMethodToCursor(bool b)
{
    _zoomMethodToCursor = b;
}

void xLightsFrame::Set3DNavigationStyle(int style)
{
    _navigation3DStyle = static_cast<int>(CameraNavigation::StyleFromInt(style));
}

void xLightsFrame::SetHidePresetPreview(bool b)
{
    _hidePresetPreview = b;
}

bool xLightsFrame::IsPaneDocked(wxWindow* window) const
{
    if (m_mgr == nullptr)
        return true;

    return m_mgr->GetPane(window).IsDocked();
}

std::vector<std::string> xLightsFrame::GetLayoutGroupNames() const {
    std::vector<std::string> names;
    names.reserve(LayoutGroups.size());
    for (const auto& [name, grp] : LayoutGroups) {
        names.push_back(name);
    }
    return names;
}

IModelPreview* xLightsFrame::GetHousePreview() const
{
    return _housePreviewPanel->GetModelPreview();
}

void xLightsFrame::GetRenderPreviewSize(int& w, int& h) const
{
    // Window-independent aspect for the Per-Preview 3D projection: the virtual
    // preview canvas (the show's previewWidth/previewHeight), NOT the live
    // house-preview panel size — so renders are reproducible and match iPad /
    // headless.
    w = 1280;
    h = 720;
    if (IModelPreview* p = GetHousePreview()) {
        int vw = p->GetVirtualCanvasWidth();
        int vh = p->GetVirtualCanvasHeight();
        if (vw > 0 && vh > 0) {
            w = vw;
            h = vh;
        }
    }
}

void xLightsFrame::OnMenuItem_GenerateLyricsSelected(wxCommandEvent& event)
{
    GenerateLyricsDialog dlg(this, _seqData.NumChannels());

    if (dlg.ShowModal() == wxID_OK) {
        std::map<std::string, std::list<long>> face; // these channels need to be set to not zero when this phenome is displayed

        std::list<long> data = dlg.GetChannels("AI");
        if (data.size() > 0)
            face["AI"] = data;
        std::list<long> all = data; // this is all the channels used by one or more phenomes
        data = dlg.GetChannels("E");
        if (data.size() > 0)
            face["E"] = data;
        all.merge(data);
        data = dlg.GetChannels("etc");
        if (data.size() > 0)
            face["etc"] = data;
        all.merge(data);
        data = dlg.GetChannels("FV");
        if (data.size() > 0)
            face["FV"] = data;
        all.merge(data);
        data = dlg.GetChannels("L");
        if (data.size() > 0)
            face["L"] = data;
        all.merge(data);
        data = dlg.GetChannels("MBP");
        if (data.size() > 0)
            face["MBP"] = data;
        all.merge(data);
        data = dlg.GetChannels("O");
        if (data.size() > 0)
            face["O"] = data;
        all.merge(data);
        data = dlg.GetChannels("rest");
        if (data.size() > 0)
            face["rest"] = data;
        all.merge(data);
        data = dlg.GetChannels("U");
        if (data.size() > 0)
            face["U"] = data;
        all.merge(data);
        data = dlg.GetChannels("WQ");
        if (data.size() > 0)
            face["WQ"] = data;
        all.merge(data);
        all.unique();

        std::map<std::string, std::list<long>> notface; // this is the list of channels that must be zero for a given phenome
        for (auto it = face.begin(); it != face.end(); ++it) {
            std::list<long> notdata;

            for (auto it2 = all.begin(); it2 != all.end(); ++it2) {
                if (std::find(it->second.begin(), it->second.end(), *it2) == it->second.end()) {
                    notdata.push_back(*it2);
                }
            }
            notface[it->first] = notdata;
        }

        // now create the phenome timing track
        NewElementsRecorder recorder(_sequenceElements, "Generate Lyrics");
        std::string name = _sequenceElements.UniqueElementName(dlg.GetLyricName());
        TimingElement* timing = ElementEdits::AddTimingTrack(_sequenceElements, -1, name, "");
        timing->SetActive(true);
        _sequenceElements.AddTimingToCurrentView(name);
        timing->AddEffectLayer();
        EffectLayer* tl = timing->AddEffectLayer();

        Effect* lastEffect = nullptr;
        std::string lastPhenome = "";

        for (size_t i = 0; i < _seqData.NumFrames(); ++i) {
            bool phenomeFound = false;
            for (auto it = face.begin(); it != face.end(); ++it) {
                bool match = true;
                for (auto it2 = it->second.begin(); it2 != it->second.end(); ++it2) {
                    if (_seqData[i][*it2 - 1] == 0) {
                        match = false;
                        break;
                    }
                }
                for (auto it2 = notface[it->first].begin(); it2 != notface[it->first].end(); ++it2) {
                    if (_seqData[i][*it2 - 1] != 0) {
                        match = false;
                        break;
                    }
                }

                if (match) {
                    if (lastEffect != nullptr && lastPhenome == it->first) {
                        lastEffect->SetEndTimeMS(lastEffect->GetEndTimeMS() + CurrentSeqXmlFile->GetFrameMS());
                    } else {
                        long start = i * CurrentSeqXmlFile->GetFrameMS();
                        lastEffect = tl->AddEffect(0, it->first, "", "", start, start + CurrentSeqXmlFile->GetFrameMS(), false, false);
                        lastPhenome = it->first;
                    }
                    phenomeFound = true;

                    break;
                }
            }

            if (!phenomeFound) {
                lastPhenome = "";
                lastEffect = nullptr;
            }
        }

        wxCommandEvent eventRowHeaderChanged(EVT_ROW_HEADINGS_CHANGED);
        wxPostEvent(this, eventRowHeaderChanged);
    }
}

void xLightsFrame::OnMenuItem_CrashXLightsSelected(wxCommandEvent& event)
{
    
    spdlog::critical("^^^^^ xLights crashing on purpose ... bye bye cruel world.");
    int* p = nullptr;
    *p = 0xFFFFFFFF;
}

void xLightsFrame::OnMenuItemBatchRenderSelected(wxCommandEvent& event)
{
    // The main window stays usable during a batch; starting another would close the
    // sequence the running one is rendering.
    if (_batchRenderStarted) {
        if (_batchRenderDialog != nullptr) {
            _batchRenderDialog->Show();
            _batchRenderDialog->Raise();
        } else {
            wxMessageBox(_("A batch render is already running."), _("Batch Render"), wxOK | wxICON_INFORMATION, this);
        }
        return;
    }

    BatchRenderDialog dlg(this, &_outputManager);
    if (dlg.Prepare(this->GetShowDirectory()) && dlg.ShowModal() == wxID_OK && CloseSequence()) {
        wxArrayString files = dlg.GetFileList();
        wxArrayString filesToRender;
        for (auto f : files) {
            wxFileName fname(this->GetShowDirectory() + GetPathSeparator() + f);
            if (FileExists(fname))
                filesToRender.push_back(fname.GetFullPath());
            else
                spdlog::info("BatchRender: Sequence File not Found: {}.", (const char*)fname.GetFullPath().c_str());
        }
        if (filesToRender.size() > 0) {
            _renderMode = true;
            _saveLowDefinitionRender = _lowDefinitionRender;
            if (dlg.CheckBox_ForceHighDefinition->IsChecked()) {
                _lowDefinitionRender = false;
            }
            _batchRenderShowProgress = true;
            _batchRenderValidateAssets = dlg.CheckBox_ValidateAssets->IsChecked();
            OpenRenderAndSaveSequences(filesToRender, false);
            if (filesToRender.size() == 0) {
                _lowDefinitionRender = _saveLowDefinitionRender;
                _renderMode = false;
                _batchRenderValidateAssets = true;
            }
        } else {
            spdlog::info("BatchRender: No Sequences Selected.");
        }
    }
}

void xLightsFrame::OnMenuItem_UpdateSelected(wxCommandEvent& event)
{
    if (IsRunningPackaged()) {
        // The self-updater downloads and runs the Inno installer, which can't
        // update a Store/App Installer-managed install. Windows handles those.
        DisplayInfo("This xLights was installed from the Microsoft Store / App Installer, which keeps it up to date automatically.", this);
        return;
    }
    // Reports its own result: the check is asynchronous now, so "no update found"
    // is shown from the response handler rather than from a return value here.
    CheckForUpdate(3, false, true);
}

namespace {
    // "2026-08-14T12:34:56Z" -> y/m/d.  Returns false if it isn't that shape.
    bool ParseISODate(const std::string& s, int& y, int& m, int& d)
    {
        if (s.size() < 10 || s[4] != '-' || s[7] != '-') {
            return false;
        }
        y = (int)std::strtol(s.c_str(), nullptr, 10);
        m = (int)std::strtol(s.c_str() + 5, nullptr, 10);
        d = (int)std::strtol(s.c_str() + 8, nullptr, 10);
        return y > 0 && m >= 1 && m <= 12 && d >= 1 && d <= 31;
    }

    // __DATE__ format: "Aug 14 2026" (day is space padded).
    bool ParseCompilerDate(const std::string& s, int& y, int& m, int& d)
    {
        static const char* MONTHS = "JanFebMarAprMayJunJulAugSepOctNovDec";
        if (s.size() < 11) {
            return false;
        }
        const char* p = std::strstr(MONTHS, s.substr(0, 3).c_str());
        if (p == nullptr) {
            return false;
        }
        m = (int)((p - MONTHS) / 3) + 1;
        d = (int)std::strtol(s.c_str() + 4, nullptr, 10);
        y = (int)std::strtol(s.c_str() + 7, nullptr, 10);
        return y > 0 && d >= 1 && d <= 31;
    }

    // True if this build predates the release by more than the given number of
    // months. Undecidable dates count as "not old" so an unexpected format never
    // takes options away from the user.
    bool IsBuildOlderThan(const std::string& releaseDate, int months)
    {
        int ry, rm, rd, by, bm, bd;
        if (!ParseISODate(releaseDate, ry, rm, rd) || !ParseCompilerDate(xlights_build_date, by, bm, bd)) {
            return false;
        }
        const int monthsApart = (ry - by) * 12 + (rm - bm);
        return monthsApart > months || (monthsApart == months && rd >= bd);
    }
}

void xLightsFrame::CheckForUpdate(int maxRetries, bool canSkipUpdates, bool showMessageBoxes)
{
    MenuItem_Update->Enable(true);
    RequestReleaseList(maxRetries, canSkipUpdates, showMessageBoxes);
}

void xLightsFrame::RequestReleaseList(int retriesLeft, bool canSkipUpdates, bool showMessageBoxes)
{
    // include 6 tags, first will LIKELY be the nightly, this then includes 5 to walk
    // back and find one that has the right asset for the platform
    const std::string githubTagURL = "https://api.github.com/repos/xLightsSequencer/xLights/releases?per_page=6";
    spdlog::debug("Downloading {}", (const char*)githubTagURL.c_str());

    // Queued, not synchronous. The synchronous form pumped the UI through
    // wxYieldIfNeeded, so this check - which runs from DoPostStartupCommands -
    // dispatched arbitrary menu commands and timers from inside itself, before
    // startup had finished. The idle handler in xLightsApp::ProcessIdle drives
    // the queue, so the callback lands on the main thread with no nested loop.
    wxWeakRef<xLightsFrame> self(this);
    CurlManager::INSTANCE.addGet(githubTagURL, [self, retriesLeft, canSkipUpdates, showMessageBoxes](int rc, const std::string& resp) {
        if (!self || self->IsExiting()) {
            return;
        }
        if (rc == 200 && !resp.empty()) {
            self->HandleReleaseList(resp, canSkipUpdates, showMessageBoxes);
            return;
        }
        if (retriesLeft > 1) {
            self->RequestReleaseList(retriesLeft - 1, canSkipUpdates, showMessageBoxes);
            return;
        }
        spdlog::debug("Version update check failed. Unable to connect.");
        if (showMessageBoxes) {
            wxMessageBox("Unable to connect.", "Version update check failed");
        }
    });
}

void xLightsFrame::HandleReleaseList(const std::string& resp, bool canSkipUpdates, bool showMessageBoxes)
{
    nlohmann::json val = nlohmann::json::parse(resp, nullptr, false);
    if (val.is_discarded()) {
        spdlog::debug("Version update check failed. Unable to connect.");
        if (showMessageBoxes) {
            wxMessageBox("Unable to connect.", "Version update check failed");
        }
        return;
    }

    wxString configver;
    auto* config = GetXLightsConfig();
    if (canSkipUpdates && (config != nullptr)) {
        config->Read("SkipVersion", &configver);
    }

#ifdef LINUX
    const std::string ASSET_EXT = "AppImage";
#else
    const std::string ASSET_EXT = "exe";
#endif

    std::string downloadURL;
    std::string urlVersion;
    std::string urlPublished;
    for (int x = 0; x < (int)val.size() && downloadURL.empty(); x++) {
        if (val[x].contains("name")) {
            std::string verName = val[x].contains("tag_name") ? val[x]["tag_name"].get<std::string>() : val[x]["name"].get<std::string>();
            if (verName != "nightly" && val[x].contains("assets")) {
                // not a nightly, so check if it has the needed asses
                for (int a = 0 ; a < (int)val[x]["assets"].size(); a++) {
                    std::string url = val[x]["assets"][a]["browser_download_url"].get<std::string>();
                    if (url.ends_with(ASSET_EXT)) {
                        downloadURL = url;
                        urlVersion = verName;
                        if (val[x].contains("published_at") && val[x]["published_at"].is_string()) {
                            urlPublished = val[x]["published_at"].get<std::string>();
                        }
                    }
                }
            }
        }
    }

    // Well behind the current release: don't let this one be ignored forever, and
    // drop any version the user ignored earlier.
    const bool allowIgnore = !IsBuildOlderThan(urlPublished, 6);
    if (!allowIgnore) {
        configver.clear();
    }

    spdlog::debug("Current Version: '{}'. Latest Available '{}'. Skip Version '{}'.",
                      (const char*)xlights_version_string.c_str(),
                      (const char*)urlVersion.c_str(),
                      (const char*)configver.c_str());
    if (downloadURL.empty()) {
        spdlog::debug("Version update check failed. Unable to read available versions.");
        if (showMessageBoxes) {
            wxMessageBox("Unable to read available versions.", "Version update check failed");
        }
        return;
    }

#ifndef SIMULATE_UPGRADE
    if ((urlVersion != configver) && (urlVersion != xlights_version_string) && IsVersionOlder(urlVersion, xlights_version_string))
#endif
    {
        UpdaterDialog* dialog = new UpdaterDialog(this, xlights_version_string, urlVersion, downloadURL);
        if (!allowIgnore) {
            dialog->DisableIgnore();
        }
        dialog->Show();
        return;
    }

#ifndef SIMULATE_UPGRADE
    if (showMessageBoxes) {
        DisplayInfo("Update check complete: No update found", this);
    }
#endif
}

void xLightsFrame::SetSmallWaveform(bool b)
{
    _smallWaveform = b;
    if (_smallWaveform) {
        mainSequencer->SetSmallWaveform();
    } else {
        mainSequencer->SetLargeWaveform();
    }
}

void xLightsFrame::OnMenuItem_LogRenderStateSelected(wxCommandEvent& event)
{
    LogRenderStatus();
}

void xLightsFrame::SaveCurrentTab()
{
    switch (Notebook1->GetSelection()) {
    case LAYOUTTAB:
        if (readOnlyMode) {
            DisplayError("Layout cannot be saved in read only mode!", this);
            break;
        }
        // A session holding the layout refuses both files; say so once. The
        // presets are a file of this device's own and are still saved.
        if (RefuseIfLayoutLocked(this) || RefuseIfCollabHostOnly("save the layout and controllers", this)) {
            if (UnsavedPresetChanges) {
                SavePresetsFile();
            }
            break;
        }
        layoutPanel->SaveEffects();
        SaveNetworksFile();
        break;
    case NEWSEQUENCER:
        SaveSequence();
        break;
    default:
        break;
    }
}

void xLightsFrame::OnMenuItem_File_Save_Selected(wxCommandEvent& event)
{
    SaveCurrentTab();
}

void xLightsFrame::SetSnapToTimingMarks(bool b)
{
    _snapToTimingMarks = b;
}

void xLightsFrame::PurgeDownloadCache()
{
    CachedFileDownloader::GetDefaultCache().ClearCache();
    CachedFileDownloader::GetDefaultCache().Save();
}

bool xLightsFrame::GetRecycleTips() const
{
    auto* config = GetXLightsConfig();
    return config->Read("OnlyShowUnseenTips", true);
}

void xLightsFrame::SetRecycleTips(bool b)
{
    auto* config = GetXLightsConfig();
    config->Write("OnlyShowUnseenTips", b);
}

void xLightsFrame::OnMenuItem_PurgeVendorCacheSelected(wxCommandEvent& event)
{
    PurgeDownloadCache();
}

void xLightsFrame::OnMenuItem_LoudVolSelected(wxCommandEvent& event)
{
    playVolume = 100;
    AudioManager::GetAudioManager()->SetGlobalVolume(playVolume);
}

void xLightsFrame::OnMenuItem_MedVolSelected(wxCommandEvent& event)
{
    playVolume = 66;
    AudioManager::GetAudioManager()->SetGlobalVolume(playVolume);
}

void xLightsFrame::OnMenuItem_QuietVolSelected(wxCommandEvent& event)
{
    playVolume = 33;
    AudioManager::GetAudioManager()->SetGlobalVolume(playVolume);
}

void xLightsFrame::OnMenuItem_VQuietVolSelected(wxCommandEvent& event)
{
    playVolume = 10;
    AudioManager::GetAudioManager()->SetGlobalVolume(playVolume);
}

void xLightsFrame::ShowPresetsPanel()
{
    InitSequencer();
    if (EffectTreeDlg == nullptr)
        return;

    if (!_effectPresetsInitialized) {
        EffectTreeDlg->InitItems(_effectPresetManager);
        _effectPresetsInitialized = true;
    }
    SetPaneVisibility("EffectPresets", true);
}

uint64_t xLightsFrame::BadDriveAccess(const std::list<std::string>& files, std::list<std::pair<std::string, uint64_t>>& slow, uint64_t thresholdUS)
{
    wxLogNull logNo; // suppress file access errors
    uint64_t worst = 0;

    std::list<std::string> folders;
    std::list<std::string> checkfiles;
    for (const auto& it : files) {
        wxFileName fn(it);
        if (std::find(begin(folders), end(folders), fn.GetPath()) == end(folders)) {
            folders.push_back(fn.GetPath());
            checkfiles.push_back(it);
        }
    }

    for (const auto& it : checkfiles) {
        uint8_t b[8192];
        wxStopWatch sw;
        wxFile f;
        if (f.Open(it)) {
            f.Read(b, sizeof(b));
            uint64_t t = sw.TimeInMicro().GetValue();
            if (t > worst)
                worst = t;
            if (t > thresholdUS) {
                slow.push_back({ it, t });
            }
        }
    }

    return worst;
}

void xLightsFrame::TogglePresetsPanel()
{
    InitSequencer();
    if (EffectTreeDlg == nullptr)
        return;

    if (!_effectPresetsInitialized) {
        EffectTreeDlg->InitItems(_effectPresetManager);
        _effectPresetsInitialized = true;
    }
    TogglePaneVisibility("EffectPresets");
}

void xLightsFrame::ShowHideEffectPresetsWindow(wxCommandEvent& event)
{
    TogglePresetsPanel();
}

bool xLightsFrame::TogglePaneVisibility(const wxString& name, bool initSequencer, bool* nowShown)
{
    // wxAuiManager::GetPane() hands back a shared "null" pane object when the
    // name isn't registered. Hide()/Show() on that happily records a state
    // change for a pane that owns no frame, and the following Update() walks
    // m_uiParts/m_docks and faults - the recurring wxAuiManager::Update() /
    // DoFrameLayout() bucket. The menu item can also fire when there is no
    // manager left to ask: macOS menu search dispatches the action from a
    // delayed perform, so it arrives during teardown or re-entrantly while a
    // modal pump is up, not only on a real click.
    if (m_mgr == nullptr || IsExiting()) {
        return false;
    }
    if (initSequencer) {
        InitSequencer();
    }
    wxAuiPaneInfo& info = m_mgr->GetPane(name);
    if (!info.IsOk()) {
        return false;
    }

    const bool shown = !info.IsShown();
    shown ? info.Show() : info.Hide();
    m_mgr->Update();
    UpdateViewMenu();
    if (nowShown != nullptr) {
        *nowShown = shown;
    }
    return true;
}

bool xLightsFrame::SetPaneVisibility(const wxString& name, bool show, bool initSequencer)
{
    // Same hazards as TogglePaneVisibility above - see the comment there. This
    // variant exists for the callers driven by state rather than by a click
    // (perspective load, show/hide-all, the effect-assist mode), which reach
    // the manager during teardown far more readily than a menu item does.
    if (m_mgr == nullptr || IsExiting()) {
        return false;
    }
    if (initSequencer) {
        InitSequencer();
    }
    wxAuiPaneInfo& info = m_mgr->GetPane(name);
    if (!info.IsOk()) {
        return false;
    }
    if (info.IsShown() != show) {
        show ? info.Show() : info.Hide();
        m_mgr->Update();
    }
    UpdateViewMenu();
    return true;
}

void xLightsFrame::OnMenuItemSelectEffectSelected(wxCommandEvent& event)
{
    TogglePaneVisibility("SelectEffect");
}

void xLightsFrame::OnMenuItemShowHideVideoPreview(wxCommandEvent& event)
{
    TogglePaneVisibility("SequenceVideo");
}

void xLightsFrame::DoBackupPurge()
{

    if (BackupPurgeDays <= 0) {
        spdlog::debug("Backup purging skipped as it is disabled.");
        return;
    }

    spdlog::debug("Purging backups older than {} days.", BackupPurgeDays);

    time_t cur;
    time(&cur);
    wxDateTime curTime(cur);

    wxDateTime purgeDate = curTime.Add(wxTimeSpan(24 * BackupPurgeDays * -1));
    purgeDate.SetHour(0);
    purgeDate.SetMinute(0);
    purgeDate.SetSecond(0);
    purgeDate.SetMillisecond(0);

    spdlog::debug("    Keep backups on or after {}.", (const char*)purgeDate.FormatISODate().c_str());

    wxString backupDir = _backupDirectory + GetPathSeparator() + "Backup";

    int count = 0;
    int purged = 0;

    if (wxDir::Exists(backupDir)) {
        wxDir dir(backupDir);
        wxString filename;
        enum class BackUpStatus {
            Invalid,
            New,
            Old
        };
        auto OldEnoughtToDelete = [&purgeDate](wxString const& filename) {
            auto fdc = wxSplit(filename, '-');
            if (fdc.size() > 3) {
                int day = wxAtoi(fdc[2]);
                int month = wxAtoi(fdc[1]);
                int year = wxAtoi(fdc[0]);

                if (year < 2010 || month < 1 || month > 12 || day < 1 || day > 31) {
                    // date does not look valid
                    spdlog::debug("    Backup purge ignoring {}.", (const char*)filename.c_str());
                    return BackUpStatus::Invalid;
                } else {
                    wxDateTime bd(day, (wxDateTime::Month)(month - 1), year);
                    return (bd < purgeDate) ? BackUpStatus::Old : BackUpStatus::New;
                }
            }
            return BackUpStatus::Invalid;
        };

        // We dont follow symbolic links
        bool cont = dir.GetFirst(&filename, "", wxDIR_DIRS | wxDIR_NO_FOLLOW);
        while (cont) {
            wxString nextfilename;
            bool nextcont = dir.GetNext(&nextfilename);

            auto current = OldEnoughtToDelete(filename);
            auto next = OldEnoughtToDelete(nextfilename);

            if (current == BackUpStatus::Invalid) {
                // date does not look valid
                spdlog::debug("    Backup purge ignoring {}.", (const char*)filename.c_str());
            } else {
                count++;

                if (current == BackUpStatus::Old && next == BackUpStatus::Old) {
                    spdlog::debug("    Backup purge PURGING {}!", (const char*)filename.c_str());
                    if (!FileUtils::DeleteDirectory((backupDir + wxFileName::GetPathSeparator() + filename).ToStdString())) {
                        spdlog::debug("        FAILED!");
                    } else {
                        purged++;
                    }
                } else {
                    // spdlog::debug("    Backup purge keeping {}.", filename.ToStdString());
                }
            }

            filename = nextfilename;
            cont = nextcont;
        }
        spdlog::debug("Backup purge deleted {} of {} backups.", purged, count);
    } else {
        spdlog::debug("Backup purging skipped as {} does not exist.", backupDir.ToStdString());
    }
}

void xLightsFrame::SetBackupPurgeDays(int nbpi)
{
    if (nbpi != BackupPurgeDays) {
        auto* config = GetXLightsConfig();
        config->Write("BackupPurgeDays", nbpi);
        BackupPurgeDays = nbpi;

        DoBackupPurge();
    }
}

void xLightsFrame::OnMenuItem_DownloadSequencesSelected(wxCommandEvent& event)
{
    if (CurrentDir == "") {
        wxMessageBox("Show folder is not valid. Download aborted.");
        return;
    }

    VendorMusicDialog dlg(this);
    if (dlg.DlgInit("", ToStdString(CurrentDir))) {
        dlg.ShowModal();
    } else {
        DisplayError("Unable to access online repositories.", this);
    }
}

void xLightsFrame::OnMenuItem_JukeboxSelected(wxCommandEvent& event)
{
    TogglePaneVisibility("Jukebox");
}

void xLightsFrame::SetXFadePort(int i)
{
    _xFadePort = i;
    StartAutomationListener();
    ShowAutomationPortProblem();
}

void xLightsFrame::ShowAutomationPortProblem()
{
    if (XFadePortInUse() == _xFadePort) {
        return;
    }
    const int port = ::GetxFadePort(_xFadePort);
    if (_xFadePortInUse != 0) {
        SetStatusTextWarning(wxString::Format(_("API port %d could not be opened, it may be in use or reserved. The API uses port %d for now."), port, ::GetxFadePort(_xFadePortInUse)));
    } else {
        SetStatusTextWarning(wxString::Format(_("API port %d could not be opened, it may be in use or reserved. The API is off for now."), port));
    }
}

void xLightsFrame::SetAutomationApprovalMode(int mode)
{
    _automationApproval = (mode >= 0 && mode <= 2) ? mode : 0;
}

void xLightsFrame::SetAutomationAllowNetwork(bool allow)
{
    if (allow == _automationAllowNetwork) {
        return;
    }
    _automationAllowNetwork = allow;
    if (_automationServer != nullptr) {
        StartAutomationListener();
    }
}

std::vector<std::string> xLightsFrame::GetPhonemeDictionaryDirs() const
{
    wxString exeDir = wxFileName::FileName(wxStandardPaths::Get().GetExecutablePath()).GetPath();
    std::vector<std::string> dirs = {
        CurrentDir.ToStdString(),
        (wxStandardPaths::Get().GetResourcesDir() + "/dictionaries").ToStdString(),
        (exeDir + "/dictionaries").ToStdString(),
        exeDir.ToStdString()
    };
    // Last, so that only other lyric languages come from there.
    dirs.insert(dirs.end(), GetMediaFolders().begin(), GetMediaFolders().end());
    return dirs;
}

void xLightsFrame::OnActivateApp(wxActivateEvent& event)
{
    // A lyric dictionary may have been added or removed in another program.
    if (event.GetActive()) {
        dictionary.RecheckLanguages();
    }
    event.Skip();
}

std::vector<LyricLanguage> xLightsFrame::GetLyricLanguages()
{
    return dictionary.AvailableLanguages(GetPhonemeDictionaryDirs());
}

void xLightsFrame::LoadPhonemeDictionaries(bool interactive, const std::string& language)
{
    const std::vector<std::string> searchDirs = GetPhonemeDictionaryDirs();
    if (!interactive) {
        dictionary.LoadDictionaries(searchDirs, {}, false);
        dictionary.LoadLanguage(language, false);
        return;
    }

    wxProgressDialog dlg("Loading", "Loading phoneme dictionaries", 100, this, wxPD_APP_MODAL | wxPD_AUTO_HIDE);
    dictionary.LoadDictionaries(searchDirs, [&dlg](int pct) { dlg.Update(pct); });
    dictionary.LoadLanguage(language);
}

void xLightsFrame::OnMenuItemUserDictSelected(wxCommandEvent& event)
{
    SetCursor(wxCURSOR_WAIT);
    SetStatusText(_("Loading dictionaries ..."));
    // "Copy From" takes a word of any language.
    LoadPhonemeDictionaries(true, LYRIC_LANGUAGE_AUTO);
    SetStatusText(_(""));

    LyricUserDictDialog dlg(&dictionary, showDirectory, this);
    dlg.ShowModal();
    SetCursor(wxCURSOR_ARROW);
}

#ifdef __APPLE__
void xLightsFrame::StartMemoryPressureMonitor()
{
    if (_memoryPressureSource != nullptr) {
        return;
    }
    // On the main queue, so a cancel on the main thread is the last of it.
    dispatch_source_t source = dispatch_source_create(DISPATCH_SOURCE_TYPE_MEMORYPRESSURE, 0,
                                                      DISPATCH_MEMORYPRESSURE_NORMAL | DISPATCH_MEMORYPRESSURE_WARN | DISPATCH_MEMORYPRESSURE_CRITICAL,
                                                      dispatch_get_main_queue());
    if (source == nullptr) {
        spdlog::warn("Could not watch for low memory.");
        return;
    }
    _memoryPressureSource = source;
    dispatch_set_context(source, this);
    dispatch_source_set_event_handler_f(source, [](void* context) {
        auto* frame = static_cast<xLightsFrame*>(context);
        frame->OnMemoryPressure(dispatch_source_get_data(static_cast<dispatch_source_t>(frame->_memoryPressureSource)));
    });
    dispatch_resume(source);
}

void xLightsFrame::StopMemoryPressureMonitor()
{
    if (_memoryPressureSource != nullptr) {
        auto source = static_cast<dispatch_source_t>(_memoryPressureSource);
        _memoryPressureSource = nullptr;
        dispatch_source_cancel(source);
        dispatch_release(source);
    }
}

void xLightsFrame::OnMemoryPressure(unsigned long level)
{
    if ((level & (DISPATCH_MEMORYPRESSURE_WARN | DISPATCH_MEMORYPRESSURE_CRITICAL)) == 0) {
        spdlog::info("Memory is no longer low.");
        RenderEngine::EndMemoryWarning();
        return;
    }
    spdlog::warn("macOS is low on memory ({}); xLights uses {} MB. Renders use less for a while.",
                 (level & DISPATCH_MEMORYPRESSURE_CRITICAL) ? "critical" : "warning", GetProcessMemoryUsageMB());
    // Not the render cache, as the iPad does: what no effect is using is mostly mapped
    // from its files, which macOS can drop itself, and it is only read when a sequence opens.
    _sequenceElements.GetSequenceMedia().PurgePreviewCaches();
    HandleRenderMemoryWarning(false); // macOS swaps, so a big render still finishes
}
#endif

void xLightsFrame::OnMenuItem_PurgeRenderCacheSelected(wxCommandEvent& event)
{
    _renderCache.Purge(&_sequenceElements, true);
}

void xLightsFrame::SetEnableRenderCache(const wxString& t)
{
    _enableRenderCache = t;
    if (_enableRenderCache == "Locked Effects Only") {
        _enableRenderCache = "Locked Only";
    }
    _renderCache.Enable(_enableRenderCache);
    _renderCache.CleanupCache(&_sequenceElements); // purge anything the cache no longer needs

    if (_renderCache.IsEnabled() && CurrentSeqXmlFile != nullptr) {
        // this will force a reload of the cache
        _renderCache.SetSequence(renderCacheDirectory, CurrentSeqXmlFile->GetName());
    } else {
        _renderCache.SetSequence("", "");
        _renderCache.Purge(&_sequenceElements, false);
    }
}

void xLightsFrame::SetRenderCacheMaximumSizeMB(size_t maxSizeMB)
{
    _renderCacheMaximumSizeMB = maxSizeMB;
    _renderCache.SetMaximumSizeMB(maxSizeMB);
}

bool xLightsFrame::HandleAllKeyBinding(wxKeyEvent& event)
{
    if (mainSequencer == nullptr)
        return false;

    auto k = event.GetKeyCode();
    if (k == WXK_SHIFT || k == WXK_CONTROL || k == WXK_ALT)
        return false;

    if ((!event.ControlDown() && !event.CmdDown() && !event.AltDown()) ||
        (k == 'A' && (event.ControlDown() || event.CmdDown()) && !event.AltDown())) {
        // Just a regular key ... If current focus is a control then we need to not process this
        if (dynamic_cast<wxControl*>(event.GetEventObject()) != nullptr &&
            (k < 128 || k == WXK_NUMPAD_END || k == WXK_NUMPAD_HOME || k == WXK_NUMPAD_INSERT || k == WXK_HOME || k == WXK_END || k == WXK_NUMPAD_SUBTRACT || k == WXK_NUMPAD_DECIMAL)) {
            return false;
        }
    }

    auto binding = mainSequencer->keyBindings.Find(event, KBSCOPE::All);
    if (binding != nullptr) {
        std::string type = binding->GetType();
        if (type == "RENDER_ALL") {
            RenderAll();
        } else if (type == "LIGHTS_TOGGLE") {
            ToggleOutputs();
            m_mgr->Update();
            PlayToolBar->Refresh();
        } else if (type == "OPEN_SEQUENCE") {
            if (readOnlyMode) {
                DisplayError("Sequences cannot be opened in read only mode!", this);
            } else
            OpenSequence("", nullptr);
        } else if (type == "CLOSE_SEQUENCE") {
            AskCloseSequence();
        } else if (type == "NEW_SEQUENCE") {
            if (readOnlyMode) {
                DisplayError("Sequences cannot be created in read only mode!", this);
            } else {
                NewSequence();
                EnableSequenceControls(true);
            }
        } else if (type == "PASTE_BY_CELL") {
            SetPasteByCell();
        } else if (type == "PASTE_BY_TIME") {
            SetPasteByTime();
        } else if (type == "SAVE_CURRENT_TAB") {
            SaveCurrentTab();
        } else if (type == "SEQUENCE_SETTINGS") {
            ShowSequenceSettings();
        } else if (type == "PLAY_LOOP") {
            wxCommandEvent playEvent(EVT_SEQUENCE_REPLAY_SECTION);
            wxPostEvent(this, playEvent);
        } else if (type == "PLAY") {
            wxCommandEvent playEvent(EVT_PLAY_SEQUENCE);
            wxPostEvent(this, playEvent);
        } else if (type == "TOGGLE_PLAY") {
            wxCommandEvent playEvent(EVT_TOGGLE_PLAY);
            wxPostEvent(this, playEvent);
        } else if (type == "FOCUS_SEQUENCER") {
            if (Notebook1->GetSelection() == NEWSEQUENCER) {
                SetFocus();
            }
        } else if (type == "START_OF_SONG") {
            wxCommandEvent playEvent(EVT_SEQUENCE_FIRST_FRAME);
            wxPostEvent(this, playEvent);
        } else if (type == "END_OF_SONG") {
            wxCommandEvent playEvent(EVT_SEQUENCE_LAST_FRAME);
            wxPostEvent(this, playEvent);
        } else if (type == "STOP") {
            wxCommandEvent playEvent(EVT_STOP_SEQUENCE);
            wxPostEvent(this, playEvent);
        } else if (type == "PAUSE") {
            wxCommandEvent playEvent(EVT_PAUSE_SEQUENCE);
            wxPostEvent(this, playEvent);
        } else if (type == "BACKUP") {
            wxCommandEvent e;
            OnMenuItemBackupSelected(e);
        } else if (type == "ALTERNATE_BACKUP") {
            wxCommandEvent e;
            OnmAltBackupMenuItemSelected(e);
        } else if (type == "SELECT_SHOW_FOLDER") {
            if (readOnlyMode) {
                DisplayError("Show folder cannot be changed in read only mode! Close and restart xLights.", this);
            } else {
                wxCommandEvent e;
                OnMenuOpenFolderSelected(e);
            }
        } else if (type == "FPP_CONNECT") {
            wxCommandEvent e;
            OnMenuItem_FPP_ConnectSelected(e);
        } else if (type == "COMMAND_PALETTE") {
            wxCommandEvent e;
            OnCommandPalette(e);
        } else if (type == "IMPORT_EFFECTS") {
            wxCommandEvent e;
            OnMenuItemImportEffects(e);
        } else {
            return false;
        }
        event.StopPropagation();
        return true;
    }

    return false;
}

void xLightsFrame::OnMenuItem_ShowKeyBindingsSelected(wxCommandEvent& event)
{
    // The key bindings dump is long — a plain wxMessageBox (NSAlert on macOS)
    // doesn't scroll and clips the bottom off on short displays (#5855).
    // Use a resizable dialog with a scrollable monospace text ctrl instead.
    wxDialog dlg(this, wxID_ANY, "Key Bindings", wxDefaultPosition,
                 wxSize(700, 600),
                 wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER);
    wxBoxSizer* sizer = new wxBoxSizer(wxVERTICAL);
    wxTextCtrl* text = new wxTextCtrl(&dlg, wxID_ANY,
                                      mainSequencer->keyBindings.Dump(),
                                      wxDefaultPosition, wxDefaultSize,
                                      wxTE_MULTILINE | wxTE_READONLY |
                                      wxTE_DONTWRAP | wxBORDER_SUNKEN);
    text->SetFont(wxFont(wxFontInfo(11).Family(wxFONTFAMILY_TELETYPE)));
    text->SetInsertionPoint(0);
    sizer->Add(text, 1, wxALL | wxEXPAND, 8);
    wxButton* closeBtn = new wxButton(&dlg, wxID_OK, "Close");
    sizer->Add(closeBtn, 0, wxALIGN_RIGHT | wxLEFT | wxRIGHT | wxBOTTOM, 8);
    dlg.SetSizer(sizer);
    dlg.SetMinSize(wxSize(400, 300));
    closeBtn->SetDefault();
    dlg.ShowModal();
}

void xLightsFrame::OnChar(wxKeyEvent& event)
{
    OnCharHook(event);
}

void xLightsFrame::UpdateFindCommandLabel()
{
    // OnCharHook always reacts to this one, whatever the key bindings say.
    wxString key = "CTRL+SHIFT+K";
    for (const auto& b : mainSequencer->keyBindings.GetBindings()) {
        if (b.GetType() == "COMMAND_PALETTE" && !b.IsDisabled() && b.GetKey() != WXK_NONE) {
            key = b.KeyDescription();
            break;
        }
    }
    key.Replace("RCTRL+", "Ctrl+");
#ifdef __WXOSX__
    key.Replace("CTRL+", "Cmd+");
    key.Replace("ALT+", "Option+");
#else
    key.Replace("CTRL+", "Ctrl+");
    key.Replace("ALT+", "Alt+");
#endif
    key.Replace("SHIFT+", "Shift+");

    // In brackets, not after a tab: a tab would make it a second live shortcut.
    MenuItem_FindCommand->SetItemLabel(_("Find a Command...") + " (" + wxControl::EscapeMnemonics(key) + ")");
}

void xLightsFrame::OnCommandPalette(wxCommandEvent& event)
{
    // The palette lists every enabled menu item; it need not offer itself.
    const bool wasEnabled = MenuItem_FindCommand->IsEnabled();
    MenuItem_FindCommand->Enable(false);
    CommandPaletteDialog dlg(this, GetMenuBar(), &GetEffectManager());
    MenuItem_FindCommand->Enable(wasEnabled);
    if (dlg.ShowModal() == wxID_OK) {
        if (dlg.IsEffectSelected()) {
            wxString effectName = dlg.GetSelectedEffectName();

            const bool panelsReset = effectName != GetEffectsPanel()->EffectChoicebook->GetChoiceCtrl()->GetStringSelection();
            if (panelsReset) {
                ResetPanelDefaultSettings(effectName.ToStdString(), nullptr, true);
            }

            std::string palette;
            std::string effectSettings = GetEffectTextFromWindows(palette);

            Effect* ef = mainSequencer->PanelEffectGrid->Paste(
                effectName + "\t" + effectSettings + "\t" + palette + "\n",
                xlights_version_string);
            if (ef != nullptr) {
                mainSequencer->SelectEffect(ef);
            } else if (panelsReset) {
                // Nothing was added: left as they are, the panels would be
                // saved into the effect that is still selected.
                ReloadAndSettleSelectedEffectPanels();
            }
        } else {
            int cmdId = dlg.GetSelectedCommandId();
            if (cmdId != wxID_NONE) {
                wxCommandEvent menuEvent(wxEVT_MENU, cmdId);
                menuEvent.SetEventObject(this);
                GetEventHandler()->ProcessEvent(menuEvent);
            }
        }
    }
}

void xLightsFrame::OnCharHook(wxKeyEvent& event)
{
    if (event.GetKeyCode() == 'K' && (event.ControlDown() || event.CmdDown()) && event.ShiftDown() && !event.AltDown()) {
        wxCommandEvent e;
        OnCommandPalette(e);
        event.StopPropagation();
        return;
    }

    switch (Notebook1->GetSelection()) {
    case LAYOUTTAB:
        if (!layoutPanel->HandleLayoutKeyBinding(event)) {
            event.Skip();
        }
        return;
    case NEWSEQUENCER:
        if (!mainSequencer->HandleSequencerKeyBinding(event)) {
            // It leaves plain keys to a control with the focus. That includes the tabs and
            // toolbars, which have no use for Escape during a Render All.
            if (mRendering && event.GetKeyCode() == WXK_ESCAPE) {
                auto binding = mainSequencer->keyBindings.Find(event, KBSCOPE::Sequence);
                if (binding != nullptr && binding->GetType() == "CANCEL_RENDER") {
                    mainSequencer->CancelRender();
                }
            }
            event.Skip();
        }
        return;
    default:
        break;
    }

    if (!HandleAllKeyBinding(event)) {
        event.Skip();
    }
}

void xLightsFrame::OnMenuItem_ZoomSelected(wxCommandEvent& event)
{
    ::wxLaunchDefaultBrowser("https://zoom.us/j/175801909?pwd=ZU1hNzM5bjJpOGZ1d1BOb1BzMUFndz09");
}

void xLightsFrame::OnMenuItem_Generate2DPathSelected(wxCommandEvent& event)
{
    PathGenerationDialog dlg(this, CurrentDir.ToStdString());
    dlg.ShowModal();
}

void xLightsFrame::OnMenuItem_PrepareAudioSelected(wxCommandEvent& event)
{

    // This exists solely to provide an easy way to test AudioManager::CreateAudioFile()
#if 0
    if ( CurrentSeqXmlFile != nullptr )
    {
        AudioManager *audioMgr = CurrentSeqXmlFile->GetMedia();
        if ( audioMgr != nullptr )
            audioMgr->WriteCurrentAudio( "C:\\Temp\\audioOut.wav", 44100 );
    }
    return;
#endif

    wxString filename = wxFileSelector("Choose reaper file describing the changes required to the audio.",
                                       CurrentDir, wxEmptyString, "*.rrp",
                                       "Reaper or xAudio files (*.rpp;*.xaudio)|*.rpp;*.xaudio|All files (*.*)|*.*",
                                       wxFD_OPEN | wxFD_FILE_MUST_EXIST, this);

    if (filename != "") {
        spdlog::debug("Prepare audio: {}.", (const char*)filename.c_str());

        struct musicEdit {
            std::string file;
            double start;
            double length;
            double sourceoffset;
            double fadein;
            double fadeout;
            double volume;
            bool crossfadein;
            bool crossfadeout;
            musicEdit(const std::string& f, double s, double l, double so, double fi, double fo, double v, bool cfi, bool cfo) :
                file(f), start(s), length(l), sourceoffset(so), fadein(fi), fadeout(fo), volume(v), crossfadein(cfi), crossfadeout(cfo)
            {
                
                spdlog::debug("        Source file: {} Source Pos: {:.3f} Length: {:.3f} Target Pos: {:.3f} Fade In: {:.3f} Fade Out: {:.3f} Volume: {:.3f}",
                                  file, sourceoffset, length, start, fadein, fadeout, volume);
            }
        };

        std::list<musicEdit> edits;
        wxFileName targetFile(CurrentDir);
        AudioManager *firstAudio = nullptr;
        if (filename.Lower().EndsWith(".rpp")) {
            wxFile reaper;
            if (reaper.Open(filename)) {
                wxString reaperContent;
                reaper.ReadAll(&reaperContent);

                targetFile = wxFileName(filename);

                wxRegEx regexTgt("RENDER_FILE \\\"[^\\\"]*?\\/([^\\\"\\/]*)\\\"", wxRE_ADVANCED | wxRE_NEWLINE);
                if (regexTgt.Matches(reaperContent)) {
                    targetFile.SetFullName(regexTgt.GetMatch(reaperContent, 1));
                    spdlog::debug("    Target file: {}", (const char*)targetFile.GetFullPath().c_str());
                } else {
                    targetFile.SetExt("m4a");
                }

                wxRegEx regexPosition("POSITION ([0-9\\.]*)", wxRE_ADVANCED | wxRE_NEWLINE);
                wxRegEx regexLength("LENGTH ([0-9\\.]*)", wxRE_ADVANCED | wxRE_NEWLINE);
                wxRegEx regexSourceOffset("SOFFS ([0-9\\.]*)", wxRE_ADVANCED | wxRE_NEWLINE);
                wxRegEx regexFadeIn1("FADEIN [0-9\\.]* ([0-9\\.]*) ", wxRE_ADVANCED | wxRE_NEWLINE);
                wxRegEx regexFadeIn2("FADEIN [0-9\\.]* [0-9\\.]* ([0-9\\.]*) ", wxRE_ADVANCED | wxRE_NEWLINE);
                wxRegEx regexFadeOut1("FADEOUT [0-9\\.]* ([0-9\\.]*) ", wxRE_ADVANCED | wxRE_NEWLINE);
                wxRegEx regexFadeOut2("FADEOUT [0-9\\.]* [0-9\\.]* ([0-9\\.]*) ", wxRE_ADVANCED | wxRE_NEWLINE);
                wxRegEx regexVolume("VOLPAN [0-9\\.]* [0-9\\.]* ([0-9\\.]*) ", wxRE_ADVANCED | wxRE_NEWLINE);
                wxRegEx regexSourceFile(" FILE \\\"[^\\\"]*?\\/([^\\\"\\/]*)\\\"", wxRE_ADVANCED | wxRE_NEWLINE);

                while (regexPosition.Matches(reaperContent)) {
                    regexLength.Matches(reaperContent);
                    regexSourceOffset.Matches(reaperContent);
                    regexFadeIn1.Matches(reaperContent);
                    regexFadeIn2.Matches(reaperContent);
                    regexFadeOut1.Matches(reaperContent);
                    regexFadeOut2.Matches(reaperContent);
                    regexVolume.Matches(reaperContent);
                    regexSourceFile.Matches(reaperContent);

                    std::string sourcefile = "";
                    double start = 0;
                    double length = 0;
                    double sourceoffset = 0;
                    double fadein1 = 0;
                    double fadein2 = 0;
                    double fadeout1 = 0;
                    double fadeout2 = 0;
                    double volume = 1;

                    if (regexPosition.GetMatchCount() > 1) {
                        start = std::atof(regexPosition.GetMatch(reaperContent, 1).c_str());
                    }
                    if (regexLength.GetMatchCount() > 1) {
                        length = std::atof(regexLength.GetMatch(reaperContent, 1).c_str());
                    }
                    if (regexSourceOffset.GetMatchCount() > 1) {
                        sourceoffset = std::atof(regexSourceOffset.GetMatch(reaperContent, 1).c_str());
                    }
                    if (regexFadeIn1.GetMatchCount() > 1) {
                        fadein1 = std::atof(regexFadeIn1.GetMatch(reaperContent, 1).c_str());
                    }
                    if (regexFadeIn2.GetMatchCount() > 1) {
                        fadein2 = std::atof(regexFadeIn2.GetMatch(reaperContent, 1).c_str());
                    }
                    if (regexFadeOut1.GetMatchCount() > 1) {
                        fadeout1 = std::atof(regexFadeOut1.GetMatch(reaperContent, 1).c_str());
                    }
                    if (regexFadeOut2.GetMatchCount() > 1) {
                        fadeout2 = std::atof(regexFadeOut2.GetMatch(reaperContent, 1).c_str());
                    }
                    if (regexVolume.GetMatchCount() > 1) {
                        volume = std::atof(regexVolume.GetMatch(reaperContent, 1).c_str());
                    }
                    if (regexSourceFile.GetMatchCount() > 1) {
                        size_t s, l;
                        regexSourceFile.GetMatch(&s, &l, 0);
                        sourcefile = regexSourceFile.GetMatch(reaperContent, 1).c_str();
                        reaperContent = reaperContent.Mid(s + l);
                    }
                    edits.push_back(musicEdit(sourcefile, start, length, sourceoffset, std::max(fadein1, fadein2), std::max(fadeout1, fadeout2), volume, fadein1 < fadein2, fadeout1 < fadeout2));
                }

                if (edits.size() == 0) {
                    SetStatusText("No edits found in RPP file.");
                    return;
                }
            }
        } else if (filename.Lower().EndsWith(".xaudio")) {
            // Sample
            //
            // <xaudio>
            //    <targetfile>01 The Greatest Show Amazon Edited.mp3</targetfile>
            //    <items>
            //       <item>
            //          <targettime>0.0</targettime>    : in seconds
            //          <length>5.5</length>            : in seconds
            //          <sourcetime>1.0</sourcetime>    : in seconds
            //          <fadeinsecs>0.75</fadeinsecs>   : in seconds
            //          <fadeoutsecs>0.5</fadeoutsecs>  : in seconds
            //          <fadeoutcrossfade/>
            //          <gain>0.787367</gain>           : 1.0 = no change 0.0 = silence > 1.0 is amplification
            //          <file>01 - The Greatest Show amazon.mp3</file>
            //       </item>
            //       <item>
            //          <targettime>5</targettime>
            //          <length>3</length>
            //          <sourcetime>13.8</sourcetime>
            //          <fadeinsecs>0.5</fadeinsecs>
            //          <fadeincrossfade/>
            //          <fadeoutsecs>0.5</fadeoutsecs>
            //          <gain>0.787367</gain>
            //          <file>01 - The Greatest Show amazon.mp3</file>
            //       </item>
            //    </items>
            // </xaudio>

            pugi::xml_document doc;
            doc.load_file(filename.mb_str());

            if (doc.document_element()) {
                pugi::xml_node r = doc.document_element();
                for (pugi::xml_node n = r.first_child(); n; n = n.next_sibling()) {
                    std::string name = n.name();
                    std::transform(name.begin(), name.end(), name.begin(), ::tolower);
                    if (name == "targetfile") {
                        targetFile.SetFullName(n.text().get());
                    } else if (name == "items") {
                        for (pugi::xml_node nn = n.first_child(); nn; nn = nn.next_sibling()) {
                            name = nn.name();
                            std::transform(name.begin(), name.end(), name.begin(), ::tolower);
                            if (name == "item") {
                                std::string sourcefile = "";
                                double start = 0;
                                double length = 0;
                                double sourceoffset = 0;
                                double fadein = 0;
                                bool fadeincrossfade = false;
                                double fadeout = 0;
                                bool fadeoutcrossfade = false;
                                double volume = 1;

                                for (pugi::xml_node nnn = nn.first_child(); nnn; nnn = nnn.next_sibling()) {
                                    name = nnn.name();
                                    std::transform(name.begin(), name.end(), name.begin(), ::tolower);
                                    if (name == "file") {
                                        sourcefile = nnn.text().get();
                                    } else if (name == "targettime") {
                                        start = std::atof(nnn.text().get());
                                    } else if (name == "length") {
                                        length = std::atof(nnn.text().get());
                                    } else if (name == "sourcetime") {
                                        sourceoffset = std::atof(nnn.text().get());
                                    } else if (name == "fadeinsecs") {
                                        fadein = std::atof(nnn.text().get());
                                    } else if (name == "fadeoutsecs") {
                                        fadeout = std::atof(nnn.text().get());
                                    } else if (name == "fadeincrossfade") {
                                        fadeincrossfade = true;
                                    } else if (name == "fadeoutcrossfade") {
                                        fadeoutcrossfade = true;
                                    } else if (name == "gain") {
                                        volume = std::atof(nnn.text().get());
                                    }
                                }
                                edits.push_back(musicEdit(sourcefile, start, length, sourceoffset, fadein, fadeout, volume, fadeincrossfade, fadeoutcrossfade));
                            }
                        }
                    }
                }
                if (edits.size() == 0) {
                    SetStatusText("No edits found in xAudio file.");
                    return;
                }
            } else {
                SetStatusText("Invalid xAudio file.");
                return;
            }
        }

        SetStatusText("Loading audio files.");

        // load the audio files
        std::map<std::string, AudioManager*> sourceSongs;
        double outputLength = 0;
        for (const auto& it : edits) {
            outputLength = std::max(outputLength, it.start + it.length);

            if (sourceSongs.find(it.file) == sourceSongs.end()) {
                wxFileName fn = targetFile;
                fn.SetFullName(it.file);
                if (!fn.Exists()) {
                    wxString music = wxFileSelector("Choose your copy of " + it.file + ".",
                                                    fn.GetPath(), wxEmptyString, wxEmptyString,
                                                    "Audio files|*.mp3;*.ogg;*.m4p;*.mp4;*.avi;*.wma;*.wmv;*.au;*.wav;*.m4a;*.mid;*.mkv;*.mov;*.mpg;*.asf;*.flv;*.mpeg",
                                                    wxFD_OPEN | wxFD_FILE_MUST_EXIST, this);
                    if (music != "") {
                        sourceSongs[it.file] = new AudioManager(music);
                        // wait for song to load
                        while (!sourceSongs[it.file]->IsDataLoaded()) {
                            wxMilliSleep(100);
                        }
                    } else {
                        sourceSongs[it.file] = nullptr;
                    }
                } else {
                    sourceSongs[it.file] = new AudioManager(fn.GetFullPath());
                }
                if (firstAudio == nullptr) {
                    firstAudio = sourceSongs[it.file];
                }
            }
        }

        bool ok = true;

        long sampleRate = -1;
        for (const auto& it : sourceSongs) {
            if (it.second != nullptr) {
                if (sampleRate == -1) {
                    sampleRate = it.second->GetRate();
                } else {
                    if (ok && sampleRate != it.second->GetRate()) {
                        spdlog::debug("Songs do not all have the same bitrate ... unable to do the required mixing.");
                        wxMessageBox("In order to prepare the audio all the input songs must have the same sample rate.");
                        ok = false;
                    }
                }
            }
        }

        if (sampleRate == -1) {
            SetStatusText("Audio file creation failed - No input audio.");
            ok = false;
        }

        if (ok) {
            long totalSamples = sampleRate * outputLength;
            spdlog::debug("    New file will:");
            spdlog::debug("        have {} samples.", totalSamples);
            spdlog::debug("        be {:.3f} seconds long.", outputLength);
            std::vector<float> left(totalSamples);
            std::vector<float> right(totalSamples);

            for (const auto& it : edits) {
                auto audio = sourceSongs[it.file];
                if (audio != nullptr) {
                    // ensure that the audio has been processed by setting a frame interval if its unset
                    if (audio->GetFrameInterval() < 0) {
                        spdlog::debug("Setting default frame interval for {}.", it.file);
                        audio->SetFrameInterval(20);
                    }
                    // check the data is actually loaded
                    audio->GetRawLeftData(audio->GetTrackSize() - 1);

                    SetStatusText("Combining audio clips.");

                    spdlog::debug("Processing sample from {}.", it.file);
                    long startOutput = sampleRate * it.start;
                    long outputSamples = sampleRate * it.length;
                    // spdlog::debug("    Sample Output Start {}-{} [{}].", startOutput, startOutput + outputSamples - 1, outputSamples);
                    wxASSERT(startOutput + outputSamples - 1 <= totalSamples);
                    long startSample = audio->GetRate() * it.sourceoffset;
                    long inputSamples = audio->GetRate() * it.length;
                    // spdlog::debug("    Input file samples {}", audio->GetTrackSize());
                    // spdlog::debug("    Sample Input Start {}-{} [{}].", startSample, startSample + inputSamples - 1, inputSamples);
                    wxASSERT(startSample + inputSamples - 1 < audio->GetTrackSize());

                    // this code does not handle mixed sample rates
                    wxASSERT(inputSamples == outputSamples);

                    float* lsource = audio->GetRawLeftDataPtr(startSample);
                    float* rsource = audio->GetRawRightDataPtr(startSample);
                    long fadeinsamples = it.fadein * audio->GetRate();
                    long fadeoutsamples = it.fadeout * audio->GetRate();
                    long fadeoutstart = inputSamples - fadeoutsamples;

                    for (long i = 0; i < inputSamples; i++) {
                        float l = lsource[i] * it.volume;
                        float r;
                        if (rsource != nullptr) {
                            r = rsource[i] * it.volume;
                        } else {
                            r = l;
                        }
                        if (fadeinsamples > 0 && i < fadeinsamples) {
                            double f = 0.0;
                            double progress = (double)i / fadeinsamples;
                            if (it.crossfadein) {
                                f = std::log10(progress * 9.0 + 1.0);
                            } else {
                                f = exp(-it.fadein * (double)(fadeinsamples - i) / fadeinsamples);
                            }
                            f = std::clamp(f, 0.0, 1.0);
                            l *= f;
                            r *= f;
                        }
                        if (fadeoutsamples > 0 && i > fadeoutstart) {
                            double progress = (double)(inputSamples - i) / fadeoutsamples;
                            double f = 0.0;
                            if (it.crossfadeout) {
                                f = std::log10(progress * 9.0 + 1.0);
                            } else {
                                f = exp(-it.fadeout * (double)(i - fadeoutstart) / fadeoutsamples);
                            }
                            f = std::clamp(f, 0.0, 1.0);
                            l *= f;
                            r *= f;
                        }
                        left[startOutput + i] += l;
                        right[startOutput + i] += r;
                    }
                }
            }

            // Clip it
            for (auto& it : left) {
                if (it > 1.0)
                    it = 1.0;
            }
            for (auto& it : right) {
                if (it > 1.0)
                    it = 1.0;
            }

#ifdef __WXOSX__
            // Cannot generate MP3's, change to AAC/m4a (which has better quality anyway)
            wxFileName fn = targetFile;
            if (fn.GetExt() == "mp3") {
                fn.SetExt("m4a");
                targetFile = fn.GetFullPath();
            }
#endif

            if (FileExists(targetFile)) {
                if (wxMessageBox(targetFile.GetFullPath() + " already exists. Do you want to overwrite it?", "Replace", wxYES_NO | wxCENTRE, this) == wxNO) {
                    wxFileDialog fd(this,
                                    "Choose filename to save the audio as.",
                                    targetFile.GetPath(),
                                    targetFile.GetName(),
#ifdef __WXOSX__
                                    "Audio Files|*.m4a",
#else
                                    "Audio Files|*.mp3;*.m4a",
#endif
                                    wxFD_SAVE | wxFD_OVERWRITE_PROMPT);

                    if (fd.ShowModal() == wxID_OK) {
                        targetFile.SetPath(fd.GetDirectory());
                        targetFile.SetName(fd.GetFilename());
                    } else {
                        return;
                    }
                }
            }
            SetStatusText("Saving output file.");

            if (!AudioManager::EncodeAudio(left,
                               right,
                               sampleRate,
                               targetFile.GetFullPath(),
                               firstAudio)) {
                wxMessageBox("Error creating audio file. See log for details.");
                SetStatusText("Audio file creation failed.");
            } else {
                SetStatusText("Audio file created: " + targetFile.GetFullPath());
            }
        } else {
            SetStatusText("Audio file creation failed.");
        }

        for (const auto& it : sourceSongs) {
            delete it.second;
        }
    }
}

void xLightsFrame::OnMenuItem_UserManualSelected(wxCommandEvent& event)
{
    ::wxLaunchDefaultBrowser("https://manual.xlights.org/");
}

void xLightsFrame::SetModelHandleSize(int i)
{
    _modelHandleSize = i;
    layoutPanel->Refresh();
}

void xLightsFrame::SetCrosshairSize(int i) {
    _crosshairSize = i;
    layoutPanel->Refresh();
}

void xLightsFrame::SetSuppressFadeHints(bool b)
{
    mSuppressFadeHints = b;
    mainSequencer->PanelEffectGrid->Refresh();
}

void xLightsFrame::SetDisableKeyAcceleration(bool b) {
    _disableKeyAcceleration = b;
}

void xLightsFrame::SetSuppressColorWarn(bool b)
{
    mSuppressColorWarn = b;
    mainSequencer->PanelEffectGrid->Refresh();
}

bool xLightsFrame::IsNewModel(Model* m) const
{
    return layoutPanel->IsNewModel(m);
}

void xLightsFrame::SetRandomEffectsToUse(const wxArrayString& effects)
{
    _randomEffectsToUse = effects;
    const wxString randomEffects = wxJoin(_randomEffectsToUse, ',');
    auto* config = GetXLightsConfig();
    config->Write("xLightsRandomEffects", randomEffects);
    config->Flush();
}

void xLightsFrame::SetUserEMAIL(const wxString& e)
{
    _userEmail = e;
    auto* config = GetXLightsConfig();
    config->Write("xLightsUserEmail", _userEmail);
    config->Flush();
    spdlog::info("User email changed to {}", _userEmail.ToStdString());
}

void xLightsFrame::SetLinkedControllerUpload(const wxString& e)
{
    _linkedControllerUpload = e;
    auto* config = GetXLightsConfig();
    config->Write("xLightsLinkedControllerUpload", _linkedControllerUpload);
    config->Flush();
    spdlog::info("Linked controller upload set to {}", _linkedControllerUpload.ToStdString());
}

void xLightsFrame::SetRenameModelAliasPromptBehavior(const wxString& e)
{

    _aliasRenameBehavior = e;
    auto* config = GetXLightsConfig();
    config->Write("xLightsModelRename", _aliasRenameBehavior);
    config->Flush();
    spdlog::info("Rename Alias Prompt Behavior set to {}", _aliasRenameBehavior.ToStdString());
}

void xLightsFrame::SetKeybindingsLocation(const wxString& e)
{
    // If switching to a location that has no keybindings file yet, seed it with a
    // one-time copy from the other (existing) location, so we don't lose bindings
    bool useAppData = (e == "AppData-shared");
    wxFileName showFolderKbf;
    showFolderKbf.AssignDir(CurrentDir);
    showFolderKbf.SetFullName(XLIGHTS_KEYBINDING_FILE);
    wxFileName appDataKbf;
    appDataKbf.AssignDir(wxString(GetSettingsFilePath().parent_path().wstring()));
    appDataKbf.SetFullName(XLIGHTS_KEYBINDING_FILE);

    const wxFileName& newKbf = useAppData ? appDataKbf : showFolderKbf;
    const wxFileName& otherKbf = useAppData ? showFolderKbf : appDataKbf;
    if (!FileExists(newKbf) && FileExists(otherKbf)) {
        if (!wxCopyFile(otherKbf.GetFullPath(), newKbf.GetFullPath())) {
            spdlog::warn("Failed to seed key bindings file {} from {}",
                         newKbf.GetFullPath().ToStdString(), otherKbf.GetFullPath().ToStdString());
        }
    }

    _keybindingsLocation = e;
    auto* config = GetXLightsConfig();
    config->Write("xLightsKeybindingsLocation", _keybindingsLocation);
    config->Flush();
    spdlog::info("Keybindings location set to {}", _keybindingsLocation.ToStdString());
}

void xLightsFrame::SetLayoutDoubleClickAction(const wxString& e)
{
    _layoutDoubleClickAction = e;
    auto* config = GetXLightsConfig();
    config->Write("xLightsLayoutDoubleClickAction", _layoutDoubleClickAction);
    config->Flush();
    spdlog::info("Layout double-click action set to {}", _layoutDoubleClickAction.ToStdString());
}

void xLightsFrame::CollectUserEmail()
{
    if (_userEmail == "")
        _userEmail = "noone@nowhere.xlights.org";
    EmailDialog dlg(this, _userEmail);
    if (dlg.ShowModal() == wxID_OK) {
        SetUserEMAIL(dlg.GetEmail());
    } else {
        // if the user cancels assume they want it set to the prior address
        SetUserEMAIL(_userEmail);
    }
}

void xLightsFrame::SetDefaultSeqView(const wxString& view)
{
    // if (_sequenceViewManager.GetViewIndex(view) == -1) {
    //     return;
    // }

    if (view.ToStdString() == _defaultSeqView) {
        return;
    }
    _defaultSeqView = view;
    SetXmlSetting("defaultSeqView", view);
    UpdateLayoutSave();
}

std::vector<std::string> xLightsFrame::GetSequenceViews()
{
    return _sequenceViewManager.GetViewList();
}

void xLightsFrame::SetMinTipLevel(const wxString& level)
{
    
    auto* config = GetXLightsConfig();
    // Turning the tips back on from the tip window restores the level.
    const std::string previous = GetMinTipLevel();
    if (level == "Off" && previous != "Off") {
        config->Write("LastMinTipLevel", previous);
    }
    config->Write("MinTipLevel", level);
    config->Flush();
    spdlog::info("Minimum tip level set to {}", (const char*)level.c_str());
}

void xLightsFrame::SetTipsEnabled(bool enabled)
{
    if (enabled == (GetMinTipLevel() != "Off")) {
        return;
    }
    SetMinTipLevel(enabled ? wxString(GetXLightsConfig()->Read("LastMinTipLevel", "Beginner")) : wxString("Off"));
}

std::string xLightsFrame::GetMinTipLevel() const
{
    auto* config = GetXLightsConfig();
    return config->Read("MinTipLevel", "Beginner");
}

void xLightsFrame::SetVideoExportCodec(const wxString& codec)
{
    _videoExportCodec = codec;
    auto* config = GetXLightsConfig();
    config->Write("xLightsVideoExportCodec", _videoExportCodec);
    config->Flush();
    spdlog::info("Video Export Codec set to {}", (const char*)_videoExportCodec.c_str());
}

void xLightsFrame::SetVideoExportBitrate(int bitrate)
{
    
    _videoExportBitrate = bitrate;
    auto* config = GetXLightsConfig();
    config->Write("xLightsVideoExportBitrate", _videoExportBitrate);
    config->Flush();
    spdlog::info("Video Export Bitrate set to {}", _videoExportBitrate);
}

void xLightsFrame::OnMenuItem_ValueCurvesSelected(wxCommandEvent& event)
{
    TogglePaneVisibility("ValueCurveDropper", true);
}

void xLightsFrame::OnMenuItem_ColourDropperSelected(wxCommandEvent& event)
{
    TogglePaneVisibility("ColourDropper", true);
}

void xLightsFrame::OnSysColourChanged(wxSysColourChangedEvent& event)
{
    event.Skip();
    color_mgr.SysColorChanged();

    if (_presenceHint == nullptr || _showFileBannerText == nullptr) {
        return; // still starting
    }
    const wxColour text = wxSystemSettings::GetColour(wxSYS_COLOUR_BTNTEXT);
    FileNameText->SetForegroundColour(text);
    StatusText->SetForegroundColour(_statusTextIsWarning ? NoticeRed() : text);
    _presenceHint->SetForegroundColour(NoticeOrange());
    _showFileBannerText->SetForegroundColour(NoticeBlue());
    AUIStatusBar->Refresh();
}

void xLightsFrame::SetHardwareVideoAccelerated(bool b)
{
    _hwVideoAccleration = b;
    VideoReader::SetHardwareAcceleratedVideo(_hwVideoAccleration);
    auto* config = GetXLightsConfig();
    config->Write("xLightsVideoReaderAccelerated", VideoReader::IsHardwareAcceleratedVideo());
}

void xLightsFrame::SetHardwareVideoRenderer(int type) {
    _hwVideoRenderer = type;
    VideoReader::SetHardwareRenderType(_hwVideoRenderer);
    auto* config = GetXLightsConfig();
    config->Write("xLightsVideoReaderRenderer", VideoReader::GetHardwareRenderType());
}

bool xLightsFrame::ShadersOnBackgroundThreads() const
{
    return ShaderEffect::IsBackgroundRender();
}
void xLightsFrame::SetShadersOnBackgroundThreads(bool b)
{
    ShaderEffect::SetBackgroundRender(b);
    auto* config = GetXLightsConfig();
    config->Write("xLightsShadersOnBackgroundThreads", b);
}

bool xLightsFrame::UseGPURendering() const
{
    return GPURenderUtils::IsEnabled();
}
void xLightsFrame::SetUseGPURendering(bool b)
{
    GPURenderUtils::SetEnabled(b);
    auto* config = GetXLightsConfig();
    config->Write("xLightsGPURendering", b);
}

void xLightsFrame::OnMenuItemBulkControllerUploadSelected(wxCommandEvent& event)
{
    MultiControllerUploadDialog dlg(this);
    dlg.ShowModal();
}

void xLightsFrame::OnMenuItem_KeyBindingsSelected(wxCommandEvent& event)
{
    KeyBindingEditDialog dlg(this, &GetMainSequencer()->keyBindings, &effectManager);

    dlg.ShowModal();
    UpdateFindCommandLabel();
}

void xLightsFrame::OnMenuItem_ExportControllerConnectionsSelected(wxCommandEvent& event)
{
    wxLogNull logNo; // kludge: avoid "error 0" message from wxWidgets after new file is written
    wxString filename = wxFileSelector(_("Choose output file"), wxEmptyString, "Controller_Connections", wxEmptyString, "Export files (*.xlsx)|*.xlsx", wxFD_SAVE | wxFD_OVERWRITE_PROMPT);

    if (filename.IsEmpty()) {
        return;
    }

    auto controllers = GetOutputManager()->GetControllers();
    ExportSettings::SETTINGS exportsettings = ExportSettings::GetSettings(this);

    lxw_workbook* workbook = workbook_new(filename.c_str());
    lxw_worksheet* worksheet = workbook_add_worksheet(workbook, NULL);

    lxw_format* header_format = workbook_add_format(workbook);
    format_set_align(header_format, LXW_ALIGN_CENTER);
    format_set_align(header_format, LXW_ALIGN_VERTICAL_CENTER);
    format_set_bold(header_format);
    format_set_bg_color(header_format, LXW_COLOR_YELLOW);
    format_set_border(header_format, LXW_BORDER_THIN);

    lxw_format* first_format = workbook_add_format(workbook);
    format_set_border(first_format, LXW_BORDER_MEDIUM);
    format_set_bold(first_format);

    lxw_format* format = workbook_add_format(workbook);
    format_set_border(format, LXW_BORDER_THIN);

    lxw_format* sr1_format = workbook_add_format(workbook);
    format_set_bg_color(sr1_format, 0x99FF99);
    format_set_border(sr1_format, LXW_BORDER_THIN);

    lxw_format* sr2_format = workbook_add_format(workbook);
    format_set_bg_color(sr2_format, 0xB896FF);
    format_set_border(sr2_format, LXW_BORDER_THIN);

    lxw_format* sr3_format = workbook_add_format(workbook);
    format_set_bg_color(sr3_format, 0xFFC996);
    format_set_border(sr3_format, LXW_BORDER_THIN);

    lxw_format* sr4_format = workbook_add_format(workbook);
    format_set_bg_color(sr4_format, 0x80FFFF);
    format_set_border(sr4_format, LXW_BORDER_THIN);

    lxw_format* sr5_format = workbook_add_format(workbook);
    format_set_bg_color(sr5_format, 0xFF85FF);
    format_set_border(sr5_format, LXW_BORDER_THIN);

    lxw_format* sr6_format = workbook_add_format(workbook);
    format_set_bg_color(sr6_format, 0xFFFF85);
    format_set_border(sr6_format, LXW_BORDER_THIN);

    int row = 0;
    std::map<int, double> _col_widths;

    for (const auto& it : controllers) {
        UDController cud(it, &_outputManager, &AllModels, false);
        int columSize = 0;
        std::vector<std::vector<std::string>> const lines = cud.ExportAsCSV(exportsettings, it->GetDefaultBrightnessUnderFullControl(), columSize);

        worksheet_merge_range(worksheet, row, 0, row, columSize, it->GetShortDescription().c_str(), header_format);
        ++row;
        auto lformat = first_format;

        for (const auto& line : lines) {
            for (int i = 1; i <= columSize; ++i) {
                worksheet_write_blank(worksheet, row, i, lformat);
            }
            int col = 0;
            for (auto const& column : line) {
                if (column.empty()) {
                    continue;
                }
                if (column.find("Remote A") != std::string::npos ||
                    column.find("Remote G") != std::string::npos ||
                    column.find("Remote M") != std::string::npos) {
                    lformat = sr1_format;
                }
                if (column.find("Remote B") != std::string::npos ||
                    column.find("Remote H") != std::string::npos ||
                    column.find("Remote N") != std::string::npos) {
                    lformat = sr2_format;
                }
                if (column.find("Remote C") != std::string::npos ||
                    column.find("Remote I") != std::string::npos ||
                    column.find("Remote O") != std::string::npos) {
                    lformat = sr3_format;
                }
                if (column.find("Remote D") != std::string::npos ||
                    column.find("Remote J") != std::string::npos ||
                    column.find("Remote P") != std::string::npos) {
                    lformat = sr4_format;
                }
                if (column.find("Remote E") != std::string::npos ||
                    column.find("Remote K") != std::string::npos) {
                    lformat = sr5_format;
                }
                if (column.find("Remote F") != std::string::npos ||
                    column.find("Remote L") != std::string::npos) {
                    lformat = sr6_format;
                }
                worksheet_write_string(worksheet, row, col, column.c_str(), lformat);
                double width = column.size() + 1.3; // estimate column width
                if (_col_widths[col] < width) {
                    _col_widths[col] = width;
                    worksheet_set_column(worksheet, col, col, width, NULL);
                }
                ++col;
            }
            ++row;
            lformat = format;
        }
        row += 2;
    }
    lxw_error error = workbook_close(workbook);
    if (error) {
        DisplayError(wxString::Format("Unable to create Spreadsheet, Error %d = %s\n", error, lxw_strerror(error)).ToStdString());
        return;
    }

    SetStatusText("Controller Connections spreadsheet saved to " + filename);
}


std::string xLightsFrame::GetUniqueTimingName(const std::string& baseName)
{
    if (CurrentSeqXmlFile == nullptr)
        return baseName;
    std::string name = baseName;
    int suffix = 2;
    while (CurrentSeqXmlFile->TimingAlreadyExists(name, this)) {
        name = wxString::Format("%s_%d", baseName, suffix++);
    }
    return name;
}

void xLightsFrame::ReplaceModelWithModelFixGroups(const std::string& oldModel, const std::string& newModel)
{
    for (auto& it : AllModels) {
        if (it.second->GetDisplayAs() == DisplayAsType::ModelGroup) {
            auto mg = dynamic_cast<ModelGroup*>(it.second);
            mg->ModelRenamed(newModel, oldModel);
        }
    }
}

void xLightsFrame::OnMenuItemRunScriptSelected(wxCommandEvent& event)
{
    if (!_scriptsDialog) {
        _scriptsDialog = std::make_unique<ScriptsDialog>(this);
    }
    _scriptsDialog->Show();
}

void xLightsFrame::UpdateViewMenu()
{
    std::map<std::string, wxMenuItem*> panes = {
        { "DisplayElements", MenuItemDisplayElements },
        { "ModelPreview", MenuItemModelPreview },
        { "HousePreview", MenuItemHousePreview },
        { "Effect", MenuItemEffectSettings },
        { "Color", MenuItemColours },
        { "LayerTiming", MenuItemLayerBlending },
        { "LayerSettings", MenuItemLayerSettings },
        { "EffectDropper", MenuItemEffectDropper },
        { "ValueCurveDropper", MenuItemValueCurves },
        { "ColourDropper", MenuItemColourDropper },
        { "EffectAssist", MenuItemEffectAssist },
        { "EffectPresets", MenuItemEffectPresets },
        { "SelectEffect", MenuItemSelectEffect },
        { "SequenceVideo", MenuItemVideoPreview },
        { "Jukebox", MenuItemJukebox },
        { "FindData", MenuItemFindData },
        { "SearchPanel", MenuItemSearchEffects }
    };

    wxAuiPaneInfoArray& info = m_mgr->GetAllPanes();
    for (size_t x = 0; x < info.size(); x++) {
        if (info[x].IsOk()) {
            auto pane = panes.find(info[x].name);
            if (pane != panes.end()) {
                (*pane).second->Check(m_mgr->GetPane(info[x].name).IsShown());
            }
        }
    }

    const std::pair<const char*, wxWindowID> buttons[] = {
        { "Effect", ID_AUITOOLBARITEM2 },
        { "Color", ID_AUITOOLBARITEM5 },
        { "LayerSettings", ID_AUITOOLBARITEM7 },
        { "LayerTiming", ID_AUITOOLBARITEM3 },
        { "ModelPreview", ID_TOGGLE_MODEL_PREVIEW },
        { "HousePreview", ID_TOGGLE_HOUSE_PREVIEW },
        { "DisplayElements", ID_AUITOOLBARITEM6 },
        { "EffectDropper", ID_AUITOOLBARITEM8 },
        { "EffectAssist", ID_AUITOOLBARITEM9 },
        { "SelectEffect", ID_AUITOOLBARITEM10 }
    };
    for (const auto& [name, id] : buttons) {
        const wxAuiPaneInfo& pane = m_mgr->GetPane(name);
        WindowMgmtToolbar->ToggleTool(id, pane.IsOk() && pane.IsShown());
    }
    WindowMgmtToolbar->Refresh();
}

void xLightsFrame::OnMenuItem_ColorReplaceSelected(wxCommandEvent& event)
{
    ColourReplaceDialog dlg(this, this);
    dlg.ShowModal();

    // need to update the colour panel as the colours may have changed on the selected effect
    if (GetMainSequencer()->GetSelectedEffect() != nullptr) {
        SelectedEffectChangedEvent event(GetMainSequencer()->GetSelectedEffect(), false, true);
        SelectedEffectChanged(event);
    }

    // user will need to render as this does not force a re-render.
}

void xLightsFrame::OnMenuItemFindDataSelected(wxCommandEvent& event)
{
    TogglePaneVisibility("FindData");
}

void xLightsFrame::ShowDataFindPanel()
{
    wxAuiPaneInfo& pane = m_mgr->GetPane("FindData");

    if (!pane.IsShown()) {
        pane.Show();
        m_mgr->Update();
        UpdateViewMenu();
    }
}

void xLightsFrame::OnMenuItemSearchEffectsSelected(wxCommandEvent& event)
{
    TogglePaneVisibility("SearchPanel");
}

void xLightsFrame::OnMenuItem_SilentVolSelected(wxCommandEvent& event)
{
    playVolume = 0;
    AudioManager::GetAudioManager()->SetGlobalVolume(playVolume);
}

void xLightsFrame::OnMenuItem_TODSelected(wxCommandEvent& event)
{
    // The startup tip, if it is still waiting, would replace this one.
    _startupTipReady = false;
#ifdef __WXMSW__
    if (!_tod.DoTipOfDay(true)) {
        _tod.ShowNoTip();
    }
#else
    if (!_tod->DoTipOfDay(true)) {
        _tod->ShowNoTip();
    }
#endif
}

void xLightsFrame::OnMenuItem_RemapCustomSelected(wxCommandEvent& event)
{
    ModelRemap modelRemap(this);
    modelRemap.ShowModal();
}

void xLightsFrame::OnMenuItemRestoreBackupSelected(wxCommandEvent& event)
{
    if (RefuseIfLayoutLocked()) {
        return;
    }
    if (CurrentSeqXmlFile != nullptr) {
        wxMessageBox("Please Close the Open Sequence Before Using the Restore Backup Dialog");
        return;
    }
    // A restore overwrites the files a background backup may still be reading.
    BackgroundFileCopy::Instance().Finish();
    RestoreBackupDialog restore(showDirectory, _backupDirectory, this);
    if (restore.ShowModal() == wxID_OK) {
        auto restoreFolder = restore.GetRestoreFolder();
        auto restoreFiles = restore.GetRestoreFiles();
        wxProgressDialog prgs("Restoring Backup",
                              "Restoring Backup", 100, this);

        prgs.Pulse("Restoring Backup... " + restoreFolder);
        prgs.Show();

        if (!wxDirExists(restoreFolder)) {
            DisplayError(wxString::Format("Unable to Restore backup directory '%s'!", restoreFolder).ToStdString());
            return;
        }
        UnsavedNetworkChanges = false;
        UnsavedRgbEffectsChanges = false;
        modelsChangeCount = 0;
        std::string errors;
        for (auto const& file : restoreFiles) {
            prgs.Pulse("Restoring '" + file + "'...");
            if (file == XLIGHTS_KEYBINDING_FILE) {
                // Key bindings are kept in sync in both the show folder and AppData
                wxString appDataDir = wxString(GetSettingsFilePath().parent_path().wstring());
                bool successShowFolder = wxCopyFile(restoreFolder + GetPathSeparator() + file,
                                                     showDirectory + GetPathSeparator() + file);
                bool successAppData = wxCopyFile(restoreFolder + GetPathSeparator() + file,
                                                  appDataDir + GetPathSeparator() + file);
                if (!successShowFolder || !successAppData) {
                    errors += "Unable to copy file \"" + file + "\"\n";
                }
                continue;
            }
            const wxString target = showDirectory + GetPathSeparator() + file;
            bool success = wxCopyFile(restoreFolder + GetPathSeparator() + file, target);
            if (!success) {
                errors += "Unable to copy file \"" + file + "\"\n";
                continue;
            }
            if (file == XLIGHTS_PRESETS_FILE) {
                // Otherwise the reload asks to save the old in-memory presets over the restored file.
                UnsavedPresetChanges = false;
            }
            // An autosave made before the restore would be offered back over the restored file.
            ShowAutosave::RetireAutosavesOf(showDirectory, target.ToStdString());
        }

        if (!errors.empty()) {
            DisplayError(errors, this);
        } else {
            SetDir(showDirectory, true);
        }
    }
}

void xLightsFrame::OnMenuItem_SuppressDock(wxCommandEvent& event)
{
    m_mgr->GetPane("HousePreview").Dockable(IsDockable("HP"));
    m_mgr->GetPane("ModelPreview").Dockable(IsDockable("MP"));
    SaveDockable();
}

void xLightsFrame::LoadDockable()
{
    
    auto* config = GetXLightsConfig();
    if (config == nullptr) {
        spdlog::error("Null config ... this wont end well.");
        return;
    }
    bool bv;

    config->Read("xLights_SD_HP", &bv, false);
    spdlog::debug("Suppress Dock HousePreview: {}.", toStr(bv));
    MenuItem_SD_HP->Check(!bv);

    config->Read("xLights_SD_MP", &bv, false);
    spdlog::debug("Suppress Dock ModelPreview: {}.", toStr(bv));
    MenuItem_SD_MP->Check(!bv);
}

void xLightsFrame::SaveDockable()
{
    
    auto* config = GetXLightsConfig();
    if (config == nullptr) {
        spdlog::error("Null config ... this wont end well.");
        return;
    }
    config->Write("xLights_SD_HP", IsDockable("HP"));
    config->Write("xLights_SD_MP", IsDockable("MP"));
}

bool xLightsFrame::IsDockable(const std::string& panel)
{
    if (panel == "HP") {
        return !MenuItem_SD_HP->IsChecked();
    } else if (panel == "MP") {
        return !MenuItem_SD_MP->IsChecked();
    }

    return true;
}

void xLightsFrame::SetBaseShowDir(const wxString& baseShowDir)
{
    _outputManager.SetBaseShowDir(ToStdString(baseShowDir));
    _outputModelManager.AddASAPWork(OutputModelManager::WORK_NETWORK_CHANGE, "MoveSelectedControllerRows");

    _effectPresetsInitialized = false;
    if (EffectTreeDlg != nullptr && m_mgr->GetPane("EffectPresets").IsShown()) {
        EffectTreeDlg->InitItems(_effectPresetManager);
        _effectPresetsInitialized = true;
    }

    if (layoutPanel != nullptr) {
        layoutPanel->UpdateDirectoriesFooter();
    }
}

void xLightsFrame::UpdateFromBaseShowFolder(bool prompt)
{
    
    spdlog::debug("Updating from base show folder.");
    if (IsLayoutLocked()) {
        if (prompt) {
            RefuseIfLayoutLocked();
        } else {
            spdlog::info("Not updating from the base show folder: {}", GetLayoutLockReason());
        }
        return;
    }

    // ModelManager/ViewObjectManager::MergeFromBase replace models in place,
    // freeing the ones they replace. The iPad path holds a ModelMutationScope
    // for exactly this; the desktop had nothing. Bail rather than merge under
    // live render jobs.
    if (!AbortRender()) {
        DisplayError("A render is still running. Try updating from the base show folder again in a moment.", this);
        return;
    }
    
    ObtainAccessToURL(_outputManager.GetBaseShowDir());
    if (!ObtainAccessToURL(_outputManager.GetBaseShowDir() + GetPathSeparator() + XLIGHTS_RGBEFFECTS_FILE)) {
        std::string dstr = _outputManager.GetBaseShowDir() ;
        PromptForDirectorySelection("Reselect Base Show Directory", dstr);
        ObtainAccessToURL(_outputManager.GetBaseShowDir());
    }

    // A base show directory is usually set up by copying an existing show, which
    // copies its id too - leaving two different shows claiming to be one, so
    // every report from either lands in the same bucket. This is the point where
    // both folders are known, so it is the point that can tell. The local show
    // is the one re-minted: the base may be read-only, and it may be shared by
    // several shows that would each have to agree on the change.
    {
        std::string const baseGuid = ShowGuid::ReadFromShowFolder(_outputManager.GetBaseShowDir());
        if (!baseGuid.empty() && baseGuid == GetXmlSetting("ShowGUID", "") && !IsReadOnlyMode() && !_renderMode && !_checkSequenceMode) {
            SetXmlSetting("ShowGUID", GenerateGuid());
            spdlog::info("Show id matched the base show folder's, so this show was given a new one: {}", GetXmlSetting("ShowGUID", ""));
        }
    }

    // Shared accept-all / reject-all state threaded across all three merge passes so that
    // "Yes to All" or "No to All" chosen during controller prompts also suppresses the
    // subsequent model and object prompts (and vice-versa).
    bool mergeAcceptAll = false;
    bool mergeRejectAll = false;

    // ORDER IS LOAD-BEARING: controllers must merge before view objects. A
    // ControllerObject in the base folder is bound to a controller by name and
    // lives in the other file, so merging objects first would bind every
    // incoming box to a controller that does not exist yet and strand it as an
    // orphan. See plans/controller-layout-objects.md section 6.1.

    // bring in any controllers overwriting some of their properties ... but not all of them
    bool controllersChanged = false;
    bool const controllersLoaded = _outputManager.MergeFromBase(prompt, mergeAcceptAll, mergeRejectAll, this, &controllersChanged);
    if (controllersChanged) {
        _outputModelManager.AddASAPWork(OutputModelManager::WORK_UPDATE_NETWORK_LIST, "UpdateFromBaseShowFolder-controller");
        _outputModelManager.AddASAPWork(OutputModelManager::WORK_CALCULATE_START_CHANNELS, "UpdateFromBaseShowFolder-controller");
        _outputModelManager.AddASAPWork(OutputModelManager::WORK_RESEND_CONTROLLER_CONFIG, "UpdateFromBaseShowFolder-controller");
        _outputModelManager.AddASAPWork(OutputModelManager::WORK_NETWORK_CHANGE, "UpdateFromBaseShowFolder-controller");
        _outputModelManager.AddASAPWork(OutputModelManager::WORK_NETWORK_CHANNELSCHANGE, "UpdateFromBaseShowFolder-controller");
    }

    // bring in any models ... overwriting any with the same name
    // bring in any model groups ... again overwriting any ... the models in the group should be a merge and deduplication
    bool modelsChanged = false;
    bool const modelsLoaded = AllModels.MergeFromBase(_outputManager.GetBaseShowDir(), prompt, mergeAcceptAll, mergeRejectAll, &modelsChanged);
    if (modelsChanged) {
        _outputModelManager.AddASAPWork(OutputModelManager::WORK_RGBEFFECTS_CHANGE, "UpdateFromBaseShowFolder-model");
        _outputModelManager.AddASAPWork(OutputModelManager::WORK_RELOAD_ALLMODELS, "UpdateFromBaseShowFolder-model");
        _outputModelManager.AddASAPWork(OutputModelManager::WORK_RELOAD_MODELLIST, "UpdateFromBaseShowFolder-model");
        _outputModelManager.AddASAPWork(OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW, "UpdateFromBaseShowFolder-model");
        _outputModelManager.AddASAPWork(OutputModelManager::WORK_MODELS_CHANGE_REQUIRING_RERENDER, "UpdateFromBaseShowFolder-model");
        _outputModelManager.AddASAPWork(OutputModelManager::WORK_CALCULATE_START_CHANNELS, "UpdateFromBaseShowFolder-model");
        _outputModelManager.AddASAPWork(OutputModelManager::WORK_MODELS_REWORK_STARTCHANNELS, "UpdateFromBaseShowFolder-model");
    }

    bool objectsChanged = false;
    bool const objectsLoaded = AllObjects.MergeFromBase(_outputManager.GetBaseShowDir(), prompt, mergeAcceptAll, mergeRejectAll, &objectsChanged);
    if (objectsChanged)
    {
        _outputModelManager.AddASAPWork(OutputModelManager::WORK_RGBEFFECTS_CHANGE, "UpdateFromBaseShowFolder-object");
        _outputModelManager.AddASAPWork(OutputModelManager::WORK_RELOAD_ALLMODELS, "UpdateFromBaseShowFolder-object");
        _outputModelManager.AddASAPWork(OutputModelManager::WORK_RELOAD_MODELLIST, "UpdateFromBaseShowFolder-object");
        _outputModelManager.AddASAPWork(OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW, "UpdateFromBaseShowFolder-object");
        _outputModelManager.AddASAPWork(OutputModelManager::WORK_MODELS_CHANGE_REQUIRING_RERENDER, "UpdateFromBaseShowFolder-object");
        _outputModelManager.AddASAPWork(OutputModelManager::WORK_CALCULATE_START_CHANNELS, "UpdateFromBaseShowFolder-object");
        _outputModelManager.AddASAPWork(OutputModelManager::WORK_MODELS_REWORK_STARTCHANNELS, "UpdateFromBaseShowFolder-object");
    }

    spdlog::debug("Base show folder update done.");

    // Only record the checkpoints for the merges whose base file actually loaded; a
    // failed load leaves its checkpoint unset so the merge is retried on the next open.
    if (controllersLoaded) {
        _outputManager.MarkBaseControllersSynced();
    }
    if (modelsLoaded && objectsLoaded) {
        MarkBaseRgbEffectsSynced();
    }

    // other things we could bring in
    // - Test presets
    // - preset effects
    // - perspectives
    // - key bindings

    DoAllWork();
}

bool xLightsFrame::CanPromoteToBaseShowFolder() const
{
    return !_outputManager.GetBaseShowDir().empty() && !IsReadOnlyMode();
}

void xLightsFrame::PromoteToBaseShowFolder(const std::vector<std::string>& controllers, const std::vector<std::string>& models, const std::vector<std::string>& objects)
{
    if (RefuseIfLayoutLocked()) {
        return;
    }
    if (!CanPromoteToBaseShowFolder()) return;
    std::string const baseDir = _outputManager.GetBaseShowDir();
    if (!ObtainAccessToURL(baseDir, true)) {
        DisplayError("Unable to write to the base show folder " + baseDir + ".", this);
        return;
    }

    auto plan = BaseShowPromotion::BuildPlan(_outputManager, AllModels, AllObjects, controllers, models, objects);
    if (plan.empty()) {
        wxMessageBox("Everything selected is already in the base show folder.", "Promote to Base Show Folder", wxOK | wxICON_INFORMATION, this);
        return;
    }
    if (wxMessageBox(BaseShowPromotion::Describe(plan, baseDir), "Promote to Base Show Folder", wxYES_NO | wxICON_QUESTION, this) != wxYES) {
        return;
    }

    std::string error;
    if (!BaseShowPromotion::Apply(plan, _outputManager, AllModels, AllObjects, error)) {
        DisplayError("Promote to base show folder failed.\n" + error, this);
        return;
    }

    if (!plan.controllers.empty()) {
        _outputModelManager.AddASAPWork(OutputModelManager::WORK_NETWORK_CHANGE, "PromoteToBaseShowFolder");
        _outputModelManager.AddASAPWork(OutputModelManager::WORK_UPDATE_NETWORK_LIST, "PromoteToBaseShowFolder");
    }
    if (!plan.models.empty() || !plan.groups.empty() || !plan.objects.empty()) {
        _outputModelManager.AddASAPWork(OutputModelManager::WORK_RGBEFFECTS_CHANGE, "PromoteToBaseShowFolder");
        _outputModelManager.AddASAPWork(OutputModelManager::WORK_RELOAD_MODELLIST, "PromoteToBaseShowFolder");
        _outputModelManager.AddASAPWork(OutputModelManager::WORK_RELOAD_PROPERTYGRID, "PromoteToBaseShowFolder");
        _outputModelManager.AddASAPWork(OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW, "PromoteToBaseShowFolder");
    }
}

void xLightsFrame::UpdateReadOnlyState()
{
    // disable a bunch of things
    const std::string hostOnly = CollabHostOnlyReason("save the layout and controllers");
    layoutPanel->ButtonSavePreview->Enable(!readOnlyMode && !IsLayoutLocked() && hostOnly.empty());
    if (!hostOnly.empty()) {
        layoutPanel->ButtonSavePreview->SetToolTip(wxString::FromUTF8(hostOnly));
    } else {
        layoutPanel->ButtonSavePreview->UnsetToolTip();
    }
    UpdateSaveCommands();
}

void xLightsFrame::OnLayoutLockChanged()
{
    if (wxThread::IsMain()) {
        UpdateLayoutLockState();
    } else {
        CallAfter([this]() { UpdateLayoutLockState(); });
    }
}

void xLightsFrame::UpdateLayoutLockState()
{
    const bool locked = IsLayoutLocked();
    const wxString reason = locked ? wxString(GetLayoutLockReason()) : wxString();
    auto setHelp = [&](wxMenuItem* item, const wxString& refusal) {
        auto it = _unlockedMenuHelp.find(item);
        if (it == _unlockedMenuHelp.end()) {
            it = _unlockedMenuHelp.emplace(item, item->GetHelp()).first;
        }
        item->SetHelp(refusal.empty() ? it->second : refusal);
    };
    auto lockItem = [&](wxMenuItem* item) {
        if (item != nullptr) {
            item->Enable(!locked);
            setHelp(item, reason);
        }
    };
    lockItem(MenuItemViewSavePerspective);
    lockItem(MenuItemViewSaveAsPerspective);
    // These write the show folder's files, which only a session's host does.
    const std::string hostOnly = CollabHostOnlyReason("change the show folder's files");
    for (wxMenuItem* item : { MenuItemRestoreBackup, MenuItem_CleanupFileLocations }) {
        if (item != nullptr) {
            item->Enable(!locked && hostOnly.empty());
            setHelp(item, locked ? reason : wxString::FromUTF8(hostOnly));
        }
    }
    if (layoutPanel != nullptr) {
        layoutPanel->UpdateLayoutLockState();
    }
    UpdateReadOnlyState();
    if (!CollabHostOnlyReason("output to lights").empty() && _outputManager.IsOutputting()) {
        DisableOutputs();
    }
    EnableNetworkChanges();
    if (locked) {
        SetStatusText(reason);
    }
}

bool xLightsFrame::RefuseIfLayoutLocked(wxWindow* parent)
{
    if (!IsLayoutLocked()) {
        return false;
    }
    if (!IsNonInteractiveSave()) {
        DisplayInfo(GetLayoutLockReason() + ": the layout, controllers and sequence settings cannot be changed.", parent != nullptr ? parent : this);
    } else {
        spdlog::warn("{}: not changing the layout", GetLayoutLockReason());
    }
    return true;
}

void xLightsFrame::OnMenuItemFindShowFolderSelected(wxCommandEvent& event)
{
    ShowFolderSearchDialog dlg(this);
    dlg.ShowModal();
}

std::list<std::string> xLightsFrame::GetPerspectives() {
    std::list<std::string> perspectives;
    for (const auto& p : _perspectives) {
        if (!p.name.empty())
            perspectives.push_back(p.name);
    }
    return perspectives;
}

aiBase* xLightsFrame::GetAIService(aiType::TYPE serviceType) {
    return _serviceManager->findService(serviceType);
}
std::vector<aiBase*> xLightsFrame::GetAIServices(aiType::TYPE serviceType) {
    return _serviceManager->findServices(serviceType);
}

void xLightsFrame::OnMenuItem_GenerateAIImageSelected(wxCommandEvent& event) {
    auto services = _serviceManager->findServices(aiType::TYPE::IMAGES);
    if (services.empty()) {
        wxMessageBox("No AI Services Registered for creating images", "Error", wxICON_ERROR);
        return;
    }
    auto serv = services[0];
    if (services.size() > 1) {
        wxArrayString choices;
        for (auto s : services) {
            choices.push_back(s->GetLLMName());
        }
        wxSingleChoiceDialog dlg(this, "AI Image Generator", "Choose AI Image Generator", choices, nullptr);
        if (dlg.ShowModal() != wxID_CANCEL) {
            serv = services[dlg.GetSelection()];
        }
    }
    AIImageDialog dlg(this, serv);
    dlg.ShowModal();
}

void xLightsFrame::SetPaletteSizeString(const wxString& size) {
    if (GetPaletteSizeString() != size) {
        auto* config = GetXLightsConfig();
        config->Write("PaletteSize", size);

        if (colorPanel) {
            colorPanel->RefreshPaletteSize();
        }
    }
}

bool xLightsFrame::CollaborationAvailable() const
{
    return _collab != nullptr && _collab->Available();
}

bool xLightsFrame::GetCollaborationEnabled() const
{
    return DesktopCollab::PreferenceEnabled();
}

void xLightsFrame::SetCollaborationEnabled(bool b)
{
    if (_collab != nullptr) {
        _collab->SetPreferenceEnabled(b);
    }
}
