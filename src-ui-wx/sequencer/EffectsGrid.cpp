/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "wx/glcanvas.h"
#include "wx/wx.h"
#include <wx/choicdlg.h>
#include <wx/clipbrd.h>
#include <wx/numdlg.h>
#include <wx/progdlg.h>
#include <wx/textdlg.h>
#if defined(__WXMAC__)
#include "OpenGL/gl.h"
#else
#include <GL/gl.h>
#endif

#include "color/ColorManager.h"
#include "render/CommandExecutor.h"
#include "render/Effect.h"
#include "render/NewEffectPalette.h"
#include "render/EffectSymbol.h"
#include "render/EffectSymbolManager.h"
#include "EffectSymbolDialog.h"
#include "EffectDropTarget.h"
#include "render/EffectLayer.h"
#include "sequencer/EffectTimingDialog.h"
#include "EffectsGrid.h"
#include "CollabOverlay.h"
#include "EffectWheelDialog.h"
#include "BufferPanel.h"
#include "LyricLanguageMenu.h"
#include "lyrics/LyricBreakdown.h"
#include "MainSequencer.h"
#include "RowHeading.h"
#include "render/SequenceElements.h"
#include "render/SongStructureManager.h"
#include "render/SequenceElementCommands.h"
#include "TimeLine.h"
#include "sequencer/AutoLabelDialog.h"
#include "shared/utils/BitmapCache.h"
#include "sequencer/DuplicateDialog.h"
#include "diagnostics/FindDataPanel.h"
#include "sequencer/RenderCommandEvent.h"
#include "UtilFunctions.h"
#include "utils/SequencerMouse.h"
#include "shared/utils/wxUtilities.h"
#include "shared/dialogs/CheckboxSelectDialog.h"
#include "media/VideoReader.h"
#include "effects/RenderableEffect.h"
#include "effectpanels/EffectIconCache.h"
#include "xLightsMain.h"
#include "xLightsApp.h"
#include "render/SequenceFile.h"
#include "effects/GlediatorEffect.h"
#include "effects/FacesEffect.h"
#include "effects/MovingHeadEffect.h"
#include "effects/PicturesEffect.h"
#include "ai/AIImageDialog.h"
#include "ai/aiType.h"
#include "effects/ShaderEffect.h"
#include "effects/VideoEffect.h"
#include "models/DMX/DmxMovingHeadComm.h"
#include "models/Model.h"
#include "models/ModelGroup.h"
#include "models/SingleLineModel.h"
#include "utils/string_utils.h"
#include "utils/TimingLines.h"
#include "xLightsVersion.h"

#include <cmath>
#include <limits>
#include <map>

#include <log.h>

#define EFFECT_RESIZE_NO 0
#define EFFECT_RESIZE_LEFT 1
#define EFFECT_RESIZE_RIGHT 2
#define EFFECT_RESIZE_MOVE 3
#define EFFECT_RESIZE_LEFT_EDGE 4
#define EFFECT_RESIZE_RIGHT_EDGE 5
#define EFFECT_RESIZE_FADE_IN 6
#define EFFECT_RESIZE_FADE_OUT 7
#define TIMING_ALPHA (0x60)
#define SHARED_TIMING_ALPHA (0x9C) // looks like two lines of TIMING_ALPHA on top of each other
#define MINIMUM_TIMING_LINE_GAP FromDIP(4)
#define DRAG_THRESHOLD FromDIP(3)
#define DRAG_COLLISION_SLACK 40
#define FADE_HANDLE_CENTER_Y_OFFSET FromDIP(4)
#define FADE_HANDLE_SIZE FromDIP(4)
#define FADE_HANDLE_HIT_SLOP FromDIP(6)

BEGIN_EVENT_TABLE(EffectsGrid, GRAPHICS_BASE_CLASS)
EVT_MOTION(EffectsGrid::mouseMoved)
EVT_MAGNIFY(EffectsGrid::magnify)
EVT_MOUSEWHEEL(EffectsGrid::mouseWheelMoved)
EVT_LEFT_DOWN(EffectsGrid::mouseDown)
EVT_LEFT_UP(EffectsGrid::mouseReleased)
EVT_MOUSE_CAPTURE_LOST(EffectsGrid::OnLostMouseCapture)
EVT_KILL_FOCUS(EffectsGrid::OnKillFocus)
EVT_RIGHT_DOWN(EffectsGrid::rightClick)
EVT_LEFT_DCLICK(EffectsGrid::mouseLeftDClick)
EVT_MIDDLE_DOWN(EffectsGrid::mouseMiddleDown)
EVT_MIDDLE_UP(EffectsGrid::mouseMiddleUp)
EVT_LEAVE_WINDOW(EffectsGrid::mouseLeftWindow)
EVT_PAINT(EffectsGrid::render)
END_EVENT_TABLE()

// Menu constants
const long EffectsGrid::ID_GRID_MNU_CUT = wxNewId();
const long EffectsGrid::ID_GRID_MNU_COPY = wxNewId();
const long EffectsGrid::ID_GRID_MNU_PASTE = wxNewId();
const long EffectsGrid::ID_GRID_MNU_DELETE = wxNewId();
const long EffectsGrid::ID_GRID_MNU_FIND = wxNewId();
const long EffectsGrid::ID_GRID_MNU_FIND_NEXT = wxNewId();
const long EffectsGrid::ID_GRID_MNU_FIND_PREVIOUS = wxNewId();
const long EffectsGrid::ID_GRID_MNU_REPLACE = wxNewId();
const long EffectsGrid::ID_GRID_MNU_ADD_SHIMMER = wxNewId();
const long EffectsGrid::ID_GRID_MNU_REMOVE_SHIMMER = wxNewId();
const long EffectsGrid::ID_GRID_MNU_RANDOM_EFFECTS = wxNewId();
const long EffectsGrid::ID_GRID_MNU_RESETEFFECT = wxNewId();
const long EffectsGrid::ID_GRID_MNU_DESCRIPTION = wxNewId();
const long EffectsGrid::ID_GRID_MNU_LOCK = wxNewId();
const long EffectsGrid::ID_GRID_MNU_UNLOCK = wxNewId();
const long EffectsGrid::ID_GRID_MNU_RENDERDISABLE = wxNewId();
const long EffectsGrid::ID_GRID_MNU_RENDERENABLE = wxNewId();
const long EffectsGrid::ID_GRID_MNU_FINDEFFECTFORDATA = wxNewId();
const long EffectsGrid::ID_GRID_MNU_TIMING = wxNewId();
const long EffectsGrid::ID_GRID_MNU_UNDO = wxNewId();
const long EffectsGrid::ID_GRID_MNU_REDO = wxNewId();
const long EffectsGrid::ID_GRID_MNU_PRESETS = wxNewId();
const long EffectsGrid::ID_GRID_MNU_BREAKDOWN_PHRASE = wxNewId();
const long EffectsGrid::ID_GRID_MNU_BREAKDOWN_PHRASES = wxNewId();
const long EffectsGrid::ID_GRID_MNU_AI_IMAGE_PHRASE = wxNewId();
const long EffectsGrid::ID_GRID_MNU_AUTOLABEL = wxNewId();
const long EffectsGrid::ID_GRID_MNU_HALVETIMINGS = wxNewId();
const long EffectsGrid::ID_GRID_MNU_BREAKDOWN_WORD = wxNewId();
const long EffectsGrid::ID_GRID_MNU_BREAKDOWN_WORDS = wxNewId();
const long EffectsGrid::ID_GRID_MNU_DUPLICATE_TO_TIMING_TRACK = wxNewId();
const long EffectsGrid::ID_GRID_MNU_ALIGN_START_TIMES = wxNewId();
const long EffectsGrid::ID_GRID_MNU_ALIGN_END_TIMES = wxNewId();
const long EffectsGrid::ID_GRID_MNU_ALIGN_BOTH_TIMES = wxNewId();
const long EffectsGrid::ID_GRID_MNU_ALIGN_CENTERPOINTS = wxNewId();
const long EffectsGrid::ID_GRID_MNU_ALIGN_MATCH_DURATION = wxNewId();
const long EffectsGrid::ID_GRID_MNU_ALIGN_START_TIMES_SHIFT = wxNewId();
const long EffectsGrid::ID_GRID_MNU_ALIGN_END_TIMES_SHIFT = wxNewId();
const long EffectsGrid::ID_GRID_MNU_ALIGN_TO_TIMING_MARK = wxNewId();
const long EffectsGrid::ID_GRID_MNU_CLOSE_GAP = wxNewId();
const long EffectsGrid::ID_GRID_MNU_SPLIT_EFFECT = wxNewId();
const long EffectsGrid::ID_GRID_MNU_DUPLICATE_EFFECT = wxNewId();
const long EffectsGrid::ID_GRID_MNU_CREATE_TIMING_FROM_EFFECT = wxNewId();
const long EffectsGrid::ID_GRID_MNU_FILL_REGION = wxNewId();
const long EffectsGrid::ID_GRID_MNU_CREATE_SYMBOL = wxNewId();
const long EffectsGrid::ID_GRID_MNU_UNLINK_SYMBOL = wxNewId();
const long EffectsGrid::ID_GRID_MNU_LINK_SYMBOL_BASE = wxNewId();

int findDataEffect::GetStrand() const {
    if (nl != nullptr) {
        StrandElement* parent = dynamic_cast<StrandElement*>(nl->GetParentElement());
        if (parent != nullptr) {
            return parent->GetStrand();
        }
    } else if (e != nullptr && e->GetType() == ElementType::ELEMENT_TYPE_STRAND) {
        return dynamic_cast<StrandElement*>(e)->GetStrand();
    }
    return -1;
}

int findDataEffect::GetNode() const {
    if (nl != nullptr) {
        StrandElement* parent = dynamic_cast<StrandElement*>(nl->GetParentElement());
        if (parent != nullptr) {
            return parent->GetNodeNumber(nl);
        }
    }
    return -1;
}

std::string findDataEffect::GetTypeDescription() const {
    if (e != nullptr) {
        return e->GetTypeDescription();
    }
    return "UNKNOWN";
}

std::string findDataEffect::GetName() const {
    if (e != nullptr) {
        if (e->GetType() == ElementType::ELEMENT_TYPE_MODEL) {
            return e->GetName();
        } else if (e->GetType() == ElementType::ELEMENT_TYPE_SUBMODEL) {
            SubModelElement* sm = dynamic_cast<SubModelElement*>(e);
            if (sm != nullptr) {
                return sm->GetModelElement()->GetName();
            }
        } else if (e->GetType() == ElementType::ELEMENT_TYPE_STRAND) {
            StrandElement* se = dynamic_cast<StrandElement*>(e);
            if (se != nullptr) {
                return se->GetModelName();
            }
        }
    } else if (dl != nullptr) {
        return dl->GetName() + " " + dl->GetSource();
    }
    return "UNKNOWN";
}

std::string findDataEffect::GetStrandSubmodel() const {
    if (e != nullptr) {
        if (e->GetType() == ElementType::ELEMENT_TYPE_MODEL) {
            return "";
        } else if (e->GetType() == ElementType::ELEMENT_TYPE_SUBMODEL) {
            SubModelElement* sm = dynamic_cast<SubModelElement*>(e);
            return sm->GetName();
        } else if (e->GetType() == ElementType::ELEMENT_TYPE_STRAND) {
            const std::string STRAND = "Strand ";
            return STRAND + std::to_string(GetStrand() + 1);
        }
    } else if (dl != nullptr) {
        return "";
    }
    return "UNKNOWN";
}

EffectsGrid::EffectsGrid(MainSequencer* parent, wxWindowID id, const wxPoint& pos, const wxSize& size,
                         long style, const wxString& name) :
    GRAPHICS_BASE_CLASS(parent, id, pos, size, wxFULL_REPAINT_ON_RESIZE | wxCLIP_CHILDREN | wxCLIP_SIBLINGS, "EffectGrid") {
    mParent = parent;
    mDragging = false;
    mResizing = false;
    mDragThresholdExceeded = false;
    mDragDropping = false;
    mMouseOperationsCancelled = false;
    mDropStartX = 0;
    mDropEndX = 0;
    mCellRangeSelected = false;
    mPartialCellSelected = false;
    mDragStartRow = 0;
    mDragStartX = -1;
    mDragStartY = -1;
    mSelectedEffect = nullptr;
    mRangeStartRow = -1;
    mRangeEndRow = -1;
    mRangeStartCol = -1;
    mRangeEndCol = -1;
    mRangeCursorRow = -1;
    mRangeCursorCol = -1;
    mResizeEffectIndex = -1;
    mTimeline = nullptr;
    magSinceLast = 0.0f;
    mStartPixelOffset = 0;
    mSearchText = "";
    mLastFoundEffectIndex = -1;
    mSearchRow = -1;

    SetBackgroundStyle(wxBG_STYLE_CUSTOM);
    mScrollTimer.Bind(wxEVT_TIMER, &EffectsGrid::OnScrollTimer, this);

    SetDropTarget(new EffectDropTarget(this));
    playArgs = new EventPlayEffectArgs();
    mSequenceElements = nullptr;
    xlights = nullptr;
    SetRCToolTip();
}

EffectsGrid::~EffectsGrid() {
    delete playArgs;
}

void EffectsGrid::UnselectEffect(bool force) {
    if (mSelectedEffect != nullptr || force) {
        mSelectedEffect = nullptr;
        wxCommandEvent eventUnSelected(EVT_UNSELECTED_EFFECT);
        mParent->ProcessWindowEvent(eventUnSelected);
        Draw();
    }
}

EffectLayer* EffectsGrid::FindOpenLayer(Element* elem, int startTimeMS, int endTimeMS) {
    return elem->FindOpenLayer(startTimeMS, endTimeMS);
}

void EffectsGrid::PlayLoopedEffect(Effect* eff, bool loop = false) {
    ((MainSequencer*)mParent)->PanelWaveForm->SetSelectedInterval(eff->GetStartTimeMS(), eff->GetEndTimeMS());
    Draw();

    wxCommandEvent playEvent(loop ? EVT_SEQUENCE_REPLAY_SECTION : EVT_PLAY_SEQUENCE);
    wxPostEvent(mParent, playEvent);
}

void EffectsGrid::mouseLeftDClick(wxMouseEvent& event) {
    int update_time = -1;
    _doubleClick = true;

    if (mSequenceElements == nullptr) {
        return;
    }
    int selectedTimeMS = mTimeline->GetRawTimeMSfromPosition(event.GetX()); // GetAbsoluteTimeMSfromPosition(event.GetX());

    if (!event.ShiftDown()) {
        update_time = selectedTimeMS;
    }

    int row = GetRow(event.GetY());
    if (row >= (int)mSequenceElements->GetVisibleRowInformationSize() || row < 0) {
        if (update_time > -1) {
            UpdateTimePosition(update_time);
        }
        return;
    }
    int effectIndex;
    HitLocation selectionType = HitLocation::NONE;
    Effect* selectedEffect = GetEffectAtRowAndTime(row, selectedTimeMS, effectIndex, selectionType);
    if (selectedEffect != nullptr) {
        if ((mTimingPlayOnDClick && event.ShiftDown()) ||
            (!mTimingPlayOnDClick && !event.ShiftDown())) {
            if (selectedEffect->GetParentEffectLayer()->GetParentElement()->GetType() == ElementType::ELEMENT_TYPE_TIMING) {
                if (selectedEffect->GetParentEffectLayer()->IsFixedTimingLayer()) {
                    if (wxMessageBox("Cannot Add Labels to a Fixed Timing Track.\nWould You Like to convert it to a Variable Timing Track First?", "Convert Fixed Timing Track First", wxYES_NO) == wxYES) {
                        TimingElement* te = dynamic_cast<TimingElement*>(selectedEffect->GetParentEffectLayer()->GetParentElement());
                        ElementEdits::SetTimingFixed(*mSequenceElements, te, 0, false);
                    } else {
                        if (update_time > -1) {
                            UpdateTimePosition(update_time);
                        }
                        return;
                    }
                }
                wxString label = selectedEffect->GetEffectName();

                wxTextEntryDialog dlg(this, "Edit Label", "Enter new label:", label);
                OptimiseDialogPosition(&dlg);
                if (dlg.ShowModal()) {
                    wxString newLabel = dlg.GetValue();
                    newLabel = newLabel.Trim(true).Trim(false); // remove leading spaces
                    // newLabel.Replace("\"", ""); // remove illegal characters
                    // newLabel.Replace("<", ""); // remove illegal characters
                    // newLabel.Replace(">", ""); // remove illegal characters

                    mSequenceElements->GetCommandExecutor().ModifyEffect(selectedEffect, newLabel.ToStdString(), SettingsChange{}, SettingsChange{}, false);

                    // If we have a fixed timing track and we add a label then we can no longer store it as a fixed timing track
                    TimingElement* te = dynamic_cast<TimingElement*>(selectedEffect->GetParentEffectLayer()->GetParentElement());
                    if (dlg.GetValue().ToStdString() != "" && te->GetFixedTiming() != 0) {
                        ElementEdits::SetTimingFixed(*mSequenceElements, te, 0, false);
                    }
                }
                Draw();
            } else {
                if (update_time > -1) {
                    UpdateTimePosition(update_time);
                }
            }
        } else {
            // and play it play mode is active
            if (mTimingPlayOnDClick) {
                PlayLoopedEffect(selectedEffect);
            } else {
                // we have double clicked on an effect - highlight that part of the waveform
                ((MainSequencer*)mParent)->PanelWaveForm->SetSelectedInterval(selectedEffect->GetStartTimeMS(), selectedEffect->GetEndTimeMS());
                Draw();

                if (update_time > -1) {
                    UpdateTimePosition(update_time);
                }
            }
        }
    } else {
        Row_Information_Struct* ri = mSequenceElements->GetVisibleRowInformation(row);
        if (ri != nullptr && ri->element != nullptr && ri->element->GetType() == ElementType::ELEMENT_TYPE_TIMING) {
            if (update_time > -1) {
                UpdateTimePosition(update_time);
            }
            return;
        }

        // Double-clicked on empty cell -> show the circular effect wheel!
        int startTime = selectedTimeMS;
        int endTime = selectedTimeMS + 1000; // default 1 second

        // A. If a cell range is selected, and double-click was within it, use that range
        if (mCellRangeSelected && row >= GetStartRow() && row <= GetEndRow() &&
            selectedTimeMS >= GetMSFromColumn(GetStartColumn()) && selectedTimeMS <= GetMSFromColumn(GetEndColumn())) {
            startTime = GetMSFromColumn(GetStartColumn());
            endTime = GetMSFromColumn(GetEndColumn());
        }
        // B. Snapping to timing marks
        else if (mSequenceElements->GetSelectedTimingRow() >= 0) {
            EffectLayer* tel = mSequenceElements->GetVisibleEffectLayer(mSequenceElements->GetSelectedTimingRow());
            if (tel != nullptr) {
                Effect* te = tel->GetEffectAtTime(selectedTimeMS);
                if (te != nullptr) {
                    startTime = te->GetStartTimeMS();
                    endTime = te->GetEndTimeMS();
                }
            }
        }

        // C. Clip the proposed range so the new effect never overwrites an
        // existing effect on this row (mirrors AdjustDropLocations/OldPaste
        // behavior used by drag-drop and the keyboard shortcut path).
        EffectLayer* dropLayer = mSequenceElements->GetVisibleEffectLayer(row);
        if (dropLayer != nullptr && !dropLayer->GetRangeIsClearMS(startTime, endTime)) {
            Effect* before_eff = dropLayer->GetEffectBeforeEmptyTime(selectedTimeMS);
            if (before_eff != nullptr && before_eff->GetEndTimeMS() > startTime) {
                startTime = before_eff->GetEndTimeMS();
            }
            Effect* after_eff = dropLayer->GetEffectAfterEmptyTime(selectedTimeMS);
            if (after_eff != nullptr && after_eff->GetStartTimeMS() < endTime) {
                endTime = after_eff->GetStartTimeMS();
            }
        }

        // D. Fetch sequencer-scoped EFFECT keybindings, limit to 72 (paginated
        // 18 per page by EffectWheelDialog)
        std::vector<const KeyBinding*> effectBindings;
        MainSequencer* ms = dynamic_cast<MainSequencer*>(mParent);
        if (ms != nullptr) {
            for (const auto& kb : ms->keyBindings.GetBindings()) {
                if (!kb.IsDisabled() && kb.GetType() == "EFFECT" && kb.InScope(KBSCOPE::Sequence)) {
                    effectBindings.push_back(&kb);
                    if (effectBindings.size() >= 72) {
                        break;
                    }
                }
            }
        }

        bool effectDropped = false;
        if (endTime > startTime && !effectBindings.empty() && !xlights->IsACActive()) {
            EffectWheelDialog dlg(this, effectBindings);
            dlg.PositionAtMouse(ClientToScreen(event.GetPosition()));
            if (dlg.ShowModal() == wxID_OK) {
                const KeyBinding* selectedKb = dlg.GetSelectedKeyBinding();
                if (selectedKb != nullptr) {
                    DropEffectAt(row, selectedKb->GetEffectName(), selectedKb->GetEffectString(), selectedKb->GetEffectDataVersion(), startTime, endTime, true);
                    effectDropped = true;
                }
            }
        }

        if (!effectDropped) {
            // Fallback to updating the playhead if no effect was dropped or no keybindings are configured
            if (update_time > -1) {
                UpdateTimePosition(update_time);
            }
        }
    }
}

void EffectsGrid::rightClick(wxMouseEvent& event) {
    

    if (mSequenceElements == nullptr) {
        return;
    }
    // The menu is built from the selected effect, which is not set during a marquee drag.
    FinishMarquee();
    SetFocus();
    const int visibleRow = GetRow(event.GetY());
    if (visibleRow >= (int)mSequenceElements->GetVisibleRowInformationSize()) {
        return;
    }
    mSelectedRow = mSequenceElements->GetRowFromVisibleRow(visibleRow);

    Row_Information_Struct* ri = mSequenceElements->GetVisibleRowInformation(visibleRow);

    if (ri == nullptr) {
        spdlog::critical("EffectsGrid::rightClick No row information ... this is not going to end well.");
        return;
    }

    Element* element = ri->element;
    if (element == nullptr) {
        spdlog::critical("EffectsGrid::rightClick No row element ... this is not going to end well.");
        return;
    }
    _rightClickEffect = nullptr;
    if (element->GetType() != ElementType::ELEMENT_TYPE_TIMING) {
        int rightClickEffectIndex;
        HitLocation rightClickHit;
        int rightClickTimeMS = mTimeline->GetAbsoluteTimeMSfromPosition(event.GetX());
        _rightClickEffect = GetEffectAtRowAndTime(visibleRow, rightClickTimeMS, rightClickEffectIndex, rightClickHit);

        wxMenu mnuLayer;
        // Copy / Paste / Delete
        wxMenuItem* menu_cut = mnuLayer.Append(ID_GRID_MNU_CUT, "Cut");
        wxMenuItem* menu_copy = mnuLayer.Append(ID_GRID_MNU_COPY, "Copy");
        wxMenuItem* menu_paste = mnuLayer.Append(ID_GRID_MNU_PASTE, "Paste");
        wxMenuItem* menu_delete = mnuLayer.Append(ID_GRID_MNU_DELETE, "Delete");
        if ((mSelectedEffect == nullptr && !AtLeastOneEffectSelected()) &&
            !(IsACActive() && mCellRangeSelected)) {
            menu_cut->Enable(false);
            menu_copy->Enable(false);
            menu_delete->Enable(false);
        }
        if (!(mCellRangeSelected || mPartialCellSelected)) {
            menu_paste->Enable(false);
        }

        mRightClickStartTimeMS = mTimeline->GetRawTimeMSfromPosition(event.GetX());
        wxMenuItem* menu_split = mnuLayer.Append(ID_GRID_MNU_SPLIT_EFFECT, "Split");
        if (mSelectedEffect == nullptr || (mSelectedEffect->GetEndTimeMS() - mSelectedEffect->GetStartTimeMS() <= mSequenceElements->GetFrameMS())) {
            menu_split->Enable(false);
        }

        wxMenuItem* menu_createTiming = mnuLayer.Append(ID_GRID_MNU_CREATE_TIMING_FROM_EFFECT, "Create Timing");
        if ((mSelectedEffect == nullptr && !MultipleEffectsSelected()) || GetActiveTimingElement() == nullptr) {
            menu_createTiming->Enable(false);
        }

        wxMenuItem* menu_duplicate = mnuLayer.Append(ID_GRID_MNU_DUPLICATE_EFFECT, "Duplicate");
        if (mSelectedEffect == nullptr) {
            menu_duplicate->Enable(false);
        }

        wxMenuItem* menu_fillRegion = mnuLayer.Append(ID_GRID_MNU_FILL_REGION, "Fill Region from Timing Marks");
        {
            bool canFillRegion = mSelectedEffect != nullptr
                && GetActiveTimingElement() != nullptr
                && mSequenceElements != nullptr
                && mSequenceElements->GetSongStructureManager().HasRegions();
            menu_fillRegion->Enable(canFillRegion);
        }

        // Undo
        mnuLayer.AppendSeparator();
        wxString undo_string = mSequenceElements->get_undo_mgr().GetUndoString();
        wxMenuItem* menu_undo = mnuLayer.Append(ID_GRID_MNU_UNDO, undo_string);
        if (!mSequenceElements->get_undo_mgr().CanUndo()) {
            menu_undo->Enable(false);
        }

        // Redo
        wxString redo_string = mSequenceElements->get_undo_mgr().GetRedoString();
        wxMenuItem* menu_redo = mnuLayer.Append(ID_GRID_MNU_REDO, redo_string);
        if (!mSequenceElements->get_undo_mgr().CanRedo()) {
            menu_redo->Enable(false);
        }

        // Alignment
        mnuLayer.AppendSeparator();
        wxMenu* mnuAlignment = new wxMenu();
        wxMenuItem* menu_align_start_times = mnuAlignment->Append(ID_GRID_MNU_ALIGN_START_TIMES, "Align Start Times");
        wxMenuItem* menu_align_end_times = mnuAlignment->Append(ID_GRID_MNU_ALIGN_END_TIMES, "Align End Times");
        wxMenuItem* menu_align_both_times = mnuAlignment->Append(ID_GRID_MNU_ALIGN_BOTH_TIMES, "Align Both Times");
        wxMenuItem* menu_align_centerpoints = mnuAlignment->Append(ID_GRID_MNU_ALIGN_CENTERPOINTS, "Align Centerpoints");
        wxMenuItem* menu_align_match_duration = mnuAlignment->Append(ID_GRID_MNU_ALIGN_MATCH_DURATION, "Align Match Duration");
        wxMenuItem* menu_align_start_times_shift = mnuAlignment->Append(ID_GRID_MNU_ALIGN_START_TIMES_SHIFT, "Shift Align Start Times");
        wxMenuItem* menu_align_end_times_shift = mnuAlignment->Append(ID_GRID_MNU_ALIGN_END_TIMES_SHIFT, "Shift Align End Times");
        wxMenuItem* menu_align_to_timing_mark = mnuAlignment->Append(ID_GRID_MNU_ALIGN_TO_TIMING_MARK, "Align To Closest Timing Mark");
        wxMenuItem* menu_close_gap = mnuAlignment->Append(ID_GRID_MNU_CLOSE_GAP, "Close Gap");
        mnuAlignment->Connect(wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&EffectsGrid::OnGridPopup, nullptr, this);
        mnuLayer.AppendSubMenu(mnuAlignment, "Alignment");
        if ((mSelectedEffect == nullptr) || !MultipleEffectsSelected()) {
            menu_align_start_times->Enable(false);
            menu_align_end_times->Enable(false);
            menu_align_both_times->Enable(false);
            menu_align_centerpoints->Enable(false);
            menu_align_match_duration->Enable(false);
            menu_align_start_times_shift->Enable(false);
            menu_align_end_times_shift->Enable(false);
            menu_close_gap->Enable(false);
        }

        if ((mSelectedEffect == nullptr && !MultipleEffectsSelected()) || GetActiveTimingElement() == nullptr) {
            menu_align_to_timing_mark->Enable(false);
        }

        // Miscellaneous
        mnuLayer.AppendSeparator();
        mnuLayer.Append(ID_GRID_MNU_PRESETS, "Effect Presets");
        wxMenuItem* menu_random = mnuLayer.Append(ID_GRID_MNU_RANDOM_EFFECTS, "Create Random Effects");
        if (!(mCellRangeSelected || mPartialCellSelected)) {
            menu_random->Enable(false);
        }

        wxMenuItem* menu_effect_reseteffect = mnuLayer.Append(ID_GRID_MNU_RESETEFFECT, "Reset Effect");
        wxMenuItem* menu_effect_description = mnuLayer.Append(ID_GRID_MNU_DESCRIPTION, "Description");
        wxMenuItem* menu_effect_lock = mnuLayer.Append(ID_GRID_MNU_LOCK, "Lock");
        wxMenuItem* menu_effect_unlock = mnuLayer.Append(ID_GRID_MNU_UNLOCK, "Unlock");
        wxMenuItem* menu_effect_renderdisable = mnuLayer.Append(ID_GRID_MNU_RENDERDISABLE, "Disable Render");
        wxMenuItem* menu_effect_renderenable = mnuLayer.Append(ID_GRID_MNU_RENDERENABLE, "Enable Render");
        if (mSelectedEffect == nullptr && !AtLeastOneEffectSelected()) {
            menu_effect_description->Enable(false);
            menu_effect_unlock->Enable(false);
            menu_effect_lock->Enable(false);
            menu_effect_renderdisable->Enable(false);
            menu_effect_renderenable->Enable(false);
        }
        if (mSelectedEffect != nullptr && !MultipleEffectsSelected()) {
            if (mSelectedEffect->IsEffectRenderDisabled()) {
                menu_effect_renderenable->Enable(true);
                menu_effect_renderdisable->Enable(false);
            } else {
                menu_effect_renderenable->Enable(false);
                menu_effect_renderdisable->Enable(true);
            }
        }
        if (mSelectedEffect == nullptr) {
            // This only works on the currently selected effect
            menu_effect_reseteffect->Enable(false);
        }

        if (ri->nodeIndex >= 0) {
            mnuLayer.Append(ID_GRID_MNU_FINDEFFECTFORDATA, "Find Possible Source Effects");
            _findDataRI = ri;
            _findDataMS = mTimeline->GetAbsoluteTimeMSfromPosition(event.GetX());
        }

        // Effect Symbols
        mnuLayer.AppendSeparator();
        EffectSymbolManager& symbolManager = mSequenceElements->GetEffectSymbolManager();

        Effect* symbolTargetEffect = _rightClickEffect != nullptr ? _rightClickEffect : mSelectedEffect;
        bool hasEffectForSymbol = (symbolTargetEffect != nullptr) || MultipleEffectsSelected() || AtLeastOneEffectSelected();
        bool hasSingleEffectForSymbol = (symbolTargetEffect != nullptr) && !MultipleEffectsSelected();

        bool anyEffectLinkedToSymbol = false;
        if (symbolTargetEffect != nullptr && symbolTargetEffect->IsLinkedToSymbol()) {
            anyEffectLinkedToSymbol = true;
        }
        if (!anyEffectLinkedToSymbol) {
            auto selectedEffects = GetSelectedEffects();
            for (Effect* eff : selectedEffects) {
                if (eff != nullptr && eff->IsLinkedToSymbol()) {
                    anyEffectLinkedToSymbol = true;
                    break;
                }
            }
        }

        wxMenuItem* menu_create_symbol = mnuLayer.Append(ID_GRID_MNU_CREATE_SYMBOL, "Create Symbol from Effect...");
        menu_create_symbol->Enable(hasSingleEffectForSymbol);

        if (anyEffectLinkedToSymbol) {
            mnuLayer.Append(ID_GRID_MNU_UNLINK_SYMBOL, "Unlink from Symbol");
        }

        std::vector<EffectSymbol*> symbols = symbolManager.GetAllSymbols();
        if (!symbols.empty()) {
            wxMenu* mnuLinkSymbol = new wxMenu();
            int symbolIndex = 0;
            for (EffectSymbol* sym : symbols) {
                wxString label = wxString::Format("%s (%s)", sym->GetName().c_str(), sym->GetEffectType().c_str());
                mnuLinkSymbol->Append(ID_GRID_MNU_LINK_SYMBOL_BASE + symbolIndex, label);
                symbolIndex++;
            }
            mnuLinkSymbol->Connect(wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&EffectsGrid::OnGridPopup, nullptr, this);
            wxMenuItem* linkSubmenu = mnuLayer.AppendSubMenu(mnuLinkSymbol, "Link to Symbol");
            linkSubmenu->Enable(hasEffectForSymbol);
        }

        wxMenuItem* menu_effect_timing = mnuLayer.Append(ID_GRID_MNU_TIMING, "Timing");
        if (mSelectedEffect == nullptr ||
            MultipleEffectsSelected() ||
            (mSelectedEffect != nullptr && mSelectedEffect->IsLocked())) {
            menu_effect_timing->Enable(false);
        }

        mnuLayer.Connect(wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&EffectsGrid::OnGridPopup, nullptr, this);
        Draw();
        PopupMenu(&mnuLayer);
    } else {
        wxMenu mnuLayer;
        int effectIndex;
        HitLocation selectionType;
        int startTime = mTimeline->GetAbsoluteTimeMSfromPosition(event.GetX());
        Effect* selectedEffect = GetEffectAtRowAndTime(visibleRow, startTime, effectIndex, selectionType);
        if (selectedEffect != nullptr && selectedEffect->GetParentEffectLayer()->GetParentElement()->GetType() == ElementType::ELEMENT_TYPE_TIMING) {
            if (ri->layerIndex == 0) {
                mnuLayer.Append(ID_GRID_MNU_BREAKDOWN_PHRASE, "Breakdown Phrase");
                if (selectedEffect->GetParentEffectLayer()->GetSelectedEffectCount() > 1) {
                    mnuLayer.Append(ID_GRID_MNU_BREAKDOWN_PHRASES, "Breakdown Selected Phrases");
                }
                if (!selectedEffect->GetEffectName().empty()) {
                    mnuLayer.Append(ID_GRID_MNU_AI_IMAGE_PHRASE, "Generate AI Image for Phrase...");
                }
            } else if (ri->layerIndex == 1) {
                mBreakdownLanguage = LYRIC_LANGUAGE_AUTO;
                const auto languages = xLightsApp::GetFrame()->GetLyricLanguages();
                AppendLyricBreakdown(mnuLayer, ID_GRID_MNU_BREAKDOWN_WORD, "Breakdown Word", languages,
                                     [this](const std::string& language) {
                                         mBreakdownLanguage = language;
                                         wxCommandEvent pick(wxEVT_MENU, ID_GRID_MNU_BREAKDOWN_WORD);
                                         OnGridPopup(pick);
                                     });
                if (selectedEffect->GetParentEffectLayer()->GetSelectedEffectCount() > 1) {
                    AppendLyricBreakdown(mnuLayer, ID_GRID_MNU_BREAKDOWN_WORDS, "Breakdown Selected Words", languages,
                                         [this](const std::string& language) {
                                             mBreakdownLanguage = language;
                                             wxCommandEvent pick(wxEVT_MENU, ID_GRID_MNU_BREAKDOWN_WORDS);
                                             OnGridPopup(pick);
                                         });
                }
            }
            mnuLayer.Append(ID_GRID_MNU_HALVETIMINGS, "Divide Timings")->Enable(!selectedEffect->GetParentEffectLayer()->IsFixedTimingLayer());
            if (ri->layerIndex == 0) {
                mnuLayer.Append(ID_GRID_MNU_AUTOLABEL, "Auto Label Timings");
            }
            if (ri->layerIndex == 2) {
                mnuLayer.Append(ID_GRID_MNU_ADD_SHIMMER, "Add \"-shimmer\"");
                mnuLayer.Append(ID_GRID_MNU_REMOVE_SHIMMER, "Remove \"-shimmer\"");
            }
            mSelectedEffect = selectedEffect;

            if (mSequenceElements->GetNumberOfTimingElements() > 1) {
                wxMenuItem* menu_duplicate_to_track = mnuLayer.Append(ID_GRID_MNU_DUPLICATE_TO_TIMING_TRACK, "Duplicate Selection to Timing Track...");
                menu_duplicate_to_track->Enable(selectedEffect->GetParentEffectLayer()->GetSelectedEffectCount() >= 1);
            }
        }
        mnuLayer.AppendSeparator();
        wxMenuItem* menu_effect_lock = mnuLayer.Append(ID_GRID_MNU_LOCK, "Lock");
        wxMenuItem* menu_effect_unlock = mnuLayer.Append(ID_GRID_MNU_UNLOCK, "Unlock");
        if (mSelectedEffect == nullptr && !AtLeastOneEffectSelected()) {
            menu_effect_unlock->Enable(false);
            menu_effect_lock->Enable(false);
        }
        mnuLayer.AppendSeparator();
        wxMenuItem* menu_cut = mnuLayer.Append(ID_GRID_MNU_CUT, "Cut");
        wxMenuItem* menu_copy = mnuLayer.Append(ID_GRID_MNU_COPY, "Copy");
        wxMenuItem* menu_paste = mnuLayer.Append(ID_GRID_MNU_PASTE, "Paste");
        wxMenuItem* menu_delete = mnuLayer.Append(ID_GRID_MNU_DELETE, "Delete");
        if (mSelectedEffect == nullptr && !AtLeastOneEffectSelected()) {
            menu_cut->Enable(false);
            menu_copy->Enable(false);
            menu_delete->Enable(false);
        }
        if (!(mCellRangeSelected || mPartialCellSelected)) {
            menu_paste->Enable(false);
        }
        mnuLayer.AppendSeparator();
        mnuLayer.Append(ID_GRID_MNU_FIND, "Find...");
        wxMenuItem* menu_find_next = mnuLayer.Append(ID_GRID_MNU_FIND_NEXT, "Find Next");
        wxMenuItem* menu_find_prior = mnuLayer.Append(ID_GRID_MNU_FIND_PREVIOUS, "Find Previous");
        wxMenuItem* menu_replace = mnuLayer.Append(ID_GRID_MNU_REPLACE, "Replace All...");
        if (mSearchText.empty() || mSearchRow < 0 || mSearchRow >= mSequenceElements->GetTotalNumberOfTimingRows()) {
            menu_find_next->Enable(false);
            menu_find_prior->Enable(false);
            menu_replace->Enable(false);
        }
        mnuLayer.Connect(wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&EffectsGrid::OnGridPopup, nullptr, this);
        Draw();
        PopupMenu(&mnuLayer);
    }
}

bool EffectsGrid::CancelEffectMove() {
    if (!mEffectMoveDragging) {
        return false;
    }
    CancelMouseOperations();
    mIgnoreNextRelease = true;
    mSequenceElements->get_undo_mgr().SetCaptureUndo(false);
    mSequenceElements->get_undo_mgr().RemoveUnusedMarkers();
    Draw();
    return true;
}

void EffectsGrid::OnKillFocus(wxFocusEvent& event) {
    event.Skip();
    if (mEffectMoveDragging) {
        // A panel can take the focus when it updates, and Escape would no longer get here.
        CallAfter([this] {
            if (mEffectMoveDragging && !HasFocus() && xlights->IsActive()) {
                SetFocus();
            }
        });
    }
}

void EffectsGrid::sendRenderDirtyEvent() {
    sendRenderEvent("", -1, -1, true);
}

void EffectsGrid::sendRenderEvent(const std::string& model, int start, int end, bool clear) {
    RenderCommandEvent event(model, start, end, clear, false);
    wxPostEvent(mParent, event);
}

uint32_t EffectsGrid::FindChannel(Element* element, int strandIndex, int nodeIndex, uint8_t& channelsPerNode) const {
    if (element->GetType() == ElementType::ELEMENT_TYPE_STRAND) {
        strandIndex -= dynamic_cast<StrandElement*>(element)->GetModelElement()->GetSubModelCount();
    }
    Model* model = xlights->GetModel(element->GetModelName());
    if (model != nullptr) {
        channelsPerNode = model->GetChanCountPerNode();
        return model->GetChannelForNode(strandIndex, nodeIndex);
    }
    return 0xFFFFFFFF;
}

void EffectsGrid::AddShimmer() {
    if (mSelectedRow >= 0 && mSelectedRow < mSequenceElements->GetRowInformationSize()) {
        Row_Information_Struct* ri = mSequenceElements->GetRowInformation(mSelectedRow);
        if (ri->element->GetType() == ElementType::ELEMENT_TYPE_TIMING && ri->layerIndex == 2) {
            EffectLayer* effectLayer = mSequenceElements->GetEffectLayer(mSelectedRow);
            if (effectLayer != nullptr) {
                int modifiedCount = 0;
                for (int i = 0; i < effectLayer->GetEffectCount(); i++) {
                    Effect* eff = effectLayer->GetEffect(i);
                    if (eff->GetSelected() != EFFECT_NOT_SELECTED && !eff->IsLocked()) {
                        wxLogMessage(eff->GetSettingsAsString().c_str());
                        std::string currentName = eff->GetEffectName();
                        if (currentName.length() <= 3) {
                            std::string newName = currentName + "-shimmer";
                            mSequenceElements->GetCommandExecutor().ModifyEffect(eff, newName, SettingsChange{}, SettingsChange{}, false);
                            modifiedCount++;
                            mSelectedEffect = eff;
                        }
                    }
                }
                if (modifiedCount > 0) {
                    effectLayer->UnSelectAllEffects();
                    for (int i = 0; i < effectLayer->GetEffectCount(); i++) {
                        Effect* eff = effectLayer->GetEffect(i);
                        if (eff->GetSelected() != EFFECT_NOT_SELECTED) {
                            eff->SetSelected(EFFECT_SELECTED);
                        }
                    }
                    if (mSelectedEffect) {
                        RaiseSelectedEffectChanged(mSelectedEffect, false, true);
                    }
                    wxCommandEvent eventRowHeaderChanged(EVT_ROW_HEADINGS_CHANGED);
                    wxPostEvent(mParent, eventRowHeaderChanged);
                    Draw();
                    xlights->SetStatusText(wxString::Format("Added '-shimmer' to %d phoneme(s).", modifiedCount));
                } else {
                    wxMessageBox("No valid phoneme selected.", "Add Shimmer", wxOK | wxICON_INFORMATION);
                }
                return;
            }
        }
    }
}

void EffectsGrid::RemoveShimmer() {
    if (mSelectedRow >= 0 && mSelectedRow < mSequenceElements->GetRowInformationSize()) {
        Row_Information_Struct* ri = mSequenceElements->GetRowInformation(mSelectedRow);
        if (ri->element->GetType() == ElementType::ELEMENT_TYPE_TIMING && ri->layerIndex == 2) {
            EffectLayer* effectLayer = mSequenceElements->GetEffectLayer(mSelectedRow);
            if (effectLayer != nullptr) {
                int modifiedCount = 0;
                for (int i = 0; i < effectLayer->GetEffectCount(); i++) {
                    Effect* eff = effectLayer->GetEffect(i);
                    if (eff->GetSelected() != EFFECT_NOT_SELECTED && !eff->IsLocked()) {
                        std::string currentName = eff->GetEffectName();
                        if (::Lower(currentName).ends_with("-shimmer")) {
                            std::string newName = currentName.substr(0, currentName.length() - 8);
                            mSequenceElements->GetCommandExecutor().ModifyEffect(eff, newName, SettingsChange{}, SettingsChange{}, false);
                            modifiedCount++;
                            mSelectedEffect = eff;
                        }
                    }
                }
                if (modifiedCount > 0) {
                    effectLayer->UnSelectAllEffects();
                    for (int i = 0; i < effectLayer->GetEffectCount(); i++) {
                        Effect* eff = effectLayer->GetEffect(i);
                        if (eff->GetSelected() != EFFECT_NOT_SELECTED) {
                            eff->SetSelected(EFFECT_SELECTED);
                        }
                    }
                    if (mSelectedEffect) {
                        RaiseSelectedEffectChanged(mSelectedEffect, false, true);
                    }
                    wxCommandEvent eventRowHeaderChanged(EVT_ROW_HEADINGS_CHANGED);
                    wxPostEvent(mParent, eventRowHeaderChanged);
                    Draw();
                    xlights->SetStatusText(wxString::Format("Removed '-shimmer' from %d phoneme(s).", modifiedCount));
                } else {
                    wxMessageBox("No phoneme with '-shimmer' selected.", "Remove Shimmer", wxOK | wxICON_INFORMATION);
                }
                return;
            }
        }
    }
}

void EffectsGrid::Find() {
    wxTextEntryDialog dlg(const_cast<EffectsGrid*>(this), "Enter text to find:", "Find");
    OptimiseDialogPosition(&dlg);
    if (dlg.ShowModal() == wxID_OK) {
        const_cast<EffectsGrid*>(this)->mSearchText = dlg.GetValue().ToStdString();
        const_cast<EffectsGrid*>(this)->mSearchRow = mSequenceElements->GetFullTimingRow(mSelectedRow);
        const_cast<EffectsGrid*>(this)->mLastFoundEffectIndex = -1;
        FindNext();
    }
}

void EffectsGrid::FindNext() {
    if (mSearchText.empty() || mSearchRow < 0 || mSearchRow >= mSequenceElements->GetTotalNumberOfTimingRows()) {
        wxMessageBox("No search text or invalid row selected.", "Find", wxOK | wxICON_INFORMATION);
        return;
    }

    Row_Information_Struct* ri = mSequenceElements->GetAllRowInformation(mSearchRow);
    if (ri->element->GetType() != ElementType::ELEMENT_TYPE_TIMING) {
        wxMessageBox("Find is only supported on timing tracks.", "Find", wxOK | wxICON_INFORMATION);
        return;
    }

    EffectLayer* effectLayer = mSequenceElements->GetEffectLayer(ri);
    if (effectLayer == nullptr) {
        wxMessageBox("No effect layer found.", "Find", wxOK | wxICON_INFORMATION);
        return;
    }

    int startIndex = mLastFoundEffectIndex + 1;
    for (int i = startIndex; i < effectLayer->GetEffectCount(); i++) {
        Effect* eff = effectLayer->GetEffect(i);
        if (::Lower(eff->GetEffectName()).find(::Lower(mSearchText)) != std::string::npos) {
            const_cast<EffectsGrid*>(this)->mLastFoundEffectIndex = i;
            const_cast<EffectsGrid*>(this)->mSelectedEffect = eff;
            effectLayer->UnSelectAllEffects();
            eff->SetSelected(EFFECT_SELECTED);
            int timeMS = (eff->GetStartTimeMS() + eff->GetEndTimeMS()) / 2;
            mTimeline->SetTimelinePosition(timeMS);
            ((MainSequencer*)mParent)->ShowTimingTrack(ri->element);
            RaiseSelectedEffectChanged(eff, false, true);
            Draw();
            return;
        }
    }

    wxMessageBox("Text not found.", "Find", wxOK | wxICON_INFORMATION);
}

void EffectsGrid::FindPrevious() {
    if (mSearchText.empty() || mSearchRow < 0 || mSearchRow >= mSequenceElements->GetTotalNumberOfTimingRows()) {
        wxMessageBox("No search text or invalid row selected.", "Find", wxOK | wxICON_INFORMATION);
        return;
    }

    Row_Information_Struct* ri = mSequenceElements->GetAllRowInformation(mSearchRow);
    if (ri->element->GetType() != ElementType::ELEMENT_TYPE_TIMING) {
        wxMessageBox("Find is only supported on timing tracks.", "Find", wxOK | wxICON_INFORMATION);
        return;
    }

    EffectLayer* effectLayer = mSequenceElements->GetEffectLayer(ri);
    if (effectLayer == nullptr) {
        wxMessageBox("No effect layer found.", "Find", wxOK | wxICON_INFORMATION);
        return;
    }

    int startIndex = (mLastFoundEffectIndex == -1) ? effectLayer->GetEffectCount() - 1 : mLastFoundEffectIndex - 1;
    for (int i = startIndex; i >= 0; i--) {
        Effect* eff = effectLayer->GetEffect(i);
        if (::Lower(eff->GetEffectName()).find(::Lower(mSearchText)) != std::string::npos) {
            const_cast<EffectsGrid*>(this)->mLastFoundEffectIndex = i;
            const_cast<EffectsGrid*>(this)->mSelectedEffect = eff;
            effectLayer->UnSelectAllEffects();
            eff->SetSelected(EFFECT_SELECTED);
            int timeMS = (eff->GetStartTimeMS() + eff->GetEndTimeMS()) / 2;
            mTimeline->SetTimelinePosition(timeMS);
            ((MainSequencer*)mParent)->ShowTimingTrack(ri->element);
            RaiseSelectedEffectChanged(eff, false, true);
            Draw();
            return;
        }
    }

    wxMessageBox("Text not found.", "Find", wxOK | wxICON_INFORMATION);
}

void EffectsGrid::Replace() {
    if (mSearchText.empty() || mSearchRow < 0 || mSearchRow >= mSequenceElements->GetTotalNumberOfTimingRows()) {
        wxMessageBox("No search text or invalid row selected. Please use 'Find' first.", "Replace All", wxOK | wxICON_INFORMATION);
        return;
    }

    Row_Information_Struct* ri = mSequenceElements->GetAllRowInformation(mSearchRow);
    if (ri->element->GetType() != ElementType::ELEMENT_TYPE_TIMING) {
        wxMessageBox("Replace All is only supported on timing tracks.", "Replace All", wxOK | wxICON_INFORMATION);
        return;
    }

    EffectLayer* effectLayer = mSequenceElements->GetEffectLayer(ri);
    if (effectLayer == nullptr) {
        wxMessageBox("No effect layer found.", "Replace All", wxOK | wxICON_INFORMATION);
        return;
    }

    wxTextEntryDialog dlg(const_cast<EffectsGrid*>(this), "Enter replacement text:", "Replace All", mSearchText);
    OptimiseDialogPosition(&dlg);
    if (dlg.ShowModal() != wxID_OK) {
        return;
    }

    std::string replaceText = dlg.GetValue().ToStdString();
    int replacedCount = 0;

    for (int i = 0; i < effectLayer->GetEffectCount(); i++) {
        Effect* eff = effectLayer->GetEffect(i);
        if (::Lower(eff->GetEffectName()).find(::Lower(mSearchText)) != std::string::npos) {
            mSequenceElements->GetCommandExecutor().ModifyEffect(eff, replaceText, SettingsChange{}, SettingsChange{}, false);
            replacedCount++;

            const_cast<EffectsGrid*>(this)->mLastFoundEffectIndex = i;
            const_cast<EffectsGrid*>(this)->mSelectedEffect = eff;
        }
    }

    if (replacedCount > 0) {
        effectLayer->UnSelectAllEffects();
        if (mSelectedEffect) {
            mSelectedEffect->SetSelected(EFFECT_SELECTED);
            int timeMS = (mSelectedEffect->GetStartTimeMS() + mSelectedEffect->GetEndTimeMS()) / 2;
            mTimeline->SetTimelinePosition(timeMS);
            RaiseSelectedEffectChanged(mSelectedEffect, false, true);
            Draw();
        }

        xlights->SetStatusText(wxString::Format("Replaced %d occurrence(s).", replacedCount));
    } else {
        wxMessageBox("No matching text found for replacement.", "Replace All", wxOK | wxICON_INFORMATION);
    }
}

void EffectsGrid::FindEffectsForData(uint32_t channel, uint8_t chans, uint32_t _findDataMS) const {
    

    // find all effects at this time
    std::vector<findDataEffect> possible;
    for (size_t i = 0; i < mSequenceElements->GetElementCount(); i++) {
        Element* e = mSequenceElements->GetElement(i);
        ModelElement* me = dynamic_cast<ModelElement*>(e);
        if (me != nullptr) {
            for (auto it : e->GetEffectLayers()) {
                if (it->HasEffectsInTimeRange(_findDataMS, _findDataMS)) {
                    possible.push_back({ e, it, nullptr, it->GetEffectAtTime(_findDataMS), nullptr });
                }
            }

            for (int j = 0; j < me->GetStrandCount(); ++j) {
                StrandElement* se = me->GetStrand(j);
                for (auto it : se->GetEffectLayers()) {
                    if (it->HasEffectsInTimeRange(_findDataMS, _findDataMS)) {
                        possible.push_back({ se, it, nullptr, it->GetEffectAtTime(_findDataMS), nullptr });
                    }
                }
                for (int j = 0; j < se->GetNodeLayerCount(); ++j) {
                    NodeLayer* nl = se->GetNodeEffectLayer(j);
                    if (nl->HasEffectsInTimeRange(_findDataMS, _findDataMS)) {
                        possible.push_back({ se, nullptr, nl, nl->GetEffectAtTime(_findDataMS), nullptr });
                    }
                }
            }

            for (int j = 0; j < (int)me->GetSubModelCount(); ++j) {
                SubModelElement* sm = me->GetSubModel(j);
                for (auto it : sm->GetEffectLayers()) {
                    if (it->HasEffectsInTimeRange(_findDataMS, _findDataMS)) {
                        possible.push_back({ sm, it, nullptr, it->GetEffectAtTime(_findDataMS), nullptr });
                    }
                }
            }
        }
    }

    // look at the layer the effect is on and work out if it impacts this channel
    std::vector<findDataEffect> actual;
    for (const auto& it : possible) {
        Model* model = xlights->GetModel(it.e->GetModelName());
        if (model != nullptr) {
            if (it.el != nullptr) {
                if (it.e->GetType() == ElementType::ELEMENT_TYPE_MODEL) {
                    if (model->ContainsChannel(channel, channel + chans - 1)) {
                        actual.push_back(it);
                    }
                } else if (it.e->GetType() == ElementType::ELEMENT_TYPE_STRAND) {
                    StrandElement* se = dynamic_cast<StrandElement*>(it.e);
                    if (model->ContainsChannel(se->GetStrand(), channel, channel + chans - 1)) {
                        actual.push_back(it);
                    }
                } else if (it.e->GetType() == ElementType::ELEMENT_TYPE_SUBMODEL) {
                    SubModelElement* sm = dynamic_cast<SubModelElement*>(it.e);
                    if (model->ContainsChannel(sm->GetName(), channel, channel + chans - 1)) {
                        actual.push_back(it);
                    }
                }
            } else if (it.nl != nullptr) {
                StrandElement* parent = dynamic_cast<StrandElement*>(it.nl->GetParentElement());
                uint8_t channelsPerNode = 0;
                uint32_t ch = FindChannel(parent->GetModelElement(), parent->GetStrand(), parent->GetNodeNumber(it.nl), channelsPerNode);
                if (ch != 0xFFFFFFFF) {
                    if (!(ch + channelsPerNode - 1 < channel || ch > channel + chans - 1)) {
                        actual.push_back(it);
                    }
                }
            }
        }
    }

    auto& dls = xlights->CurrentSeqXmlFile->GetDataLayers();
    for (int i = 0; i < dls.GetNumLayers(); i++) {
        auto dl = dls.GetDataLayer(i);
        if (dl != nullptr && dl->GetSource() != "<auto-generated>") {
            auto start = dl->GetChannelOffset();
            auto end = start + dl->GetNumChannels() - 1;
            if (!((uint32_t)end < channel || (uint32_t)start > channel + chans)) {
                actual.push_back({ nullptr, nullptr, nullptr, nullptr, dl });
            }
        }
    }

    // for now just log the output
    for (const auto& it : actual) {
        if (it.dl != nullptr) {
            spdlog::debug("          Possible effect: Data layer: {}", it.GetName());
        } else {
            spdlog::debug("          Possible effect: Element: {} {} {}", it.GetTypeDescription(), it.GetName(), it.GetStrandSubmodel());
            if (it.el != nullptr) {
                spdlog::debug("                             Layer: {}", it.el->GetLayerNumber());
            } else if (it.nl != nullptr) {
                spdlog::debug("                             Node: {} strand {} node {}", it.nl->GetNodeName(), it.GetStrand() + 1, it.GetNode() + 1);
            }
            spdlog::debug("                             Effect: {} start {:.2f}ms", it.ef->GetEffectName(), (float)it.ef->GetStartTimeMS() / 1000.0);
        }
    }

    xlights->ShowDataFindPanel();
    xlights->GetFindDataPanel()->UpdateEffects(actual, this);
}

void EffectsGrid::CreateTimingFromSelectedEffects() {
    // we need an active timing track
    auto timing = GetActiveTimingElement();
    if (timing != nullptr) {
        EffectLayer* el = timing->GetEffectLayer(0);
        if (el != nullptr) {
            mSequenceElements->get_undo_mgr().CreateUndoStep();
            // One mark the length of the effect, or the marks the effect asks for (an SFX effect's cues).
            auto addMarks = [&](Effect* ef) {
                std::vector<std::pair<int, int>> marks;
                RenderableEffect* fx = xlights->GetEffectManager().GetEffect(ef->GetEffectName());
                Element* parent = ef->GetParentEffectLayer() != nullptr ? ef->GetParentEffectLayer()->GetParentElement() : nullptr;
                if (fx != nullptr && parent != nullptr) {
                    marks = fx->GetTimingCues(ef, xlights->GetModel(parent->GetFullName()), xlights->GetCurrentMediaManager(), mSequenceElements->GetFrameMS());
                }
                if (marks.empty()) {
                    marks.emplace_back(ef->GetStartTimeMS(), ef->GetEndTimeMS());
                }
                for (const auto& [start, end] : marks) {
                    // we only insert a timing mark if none are already there
                    if (el->GetAllEffectsByTime(start, end).size() == 0) {
                        mSequenceElements->GetCommandExecutor().AddEffect(el, "", "", "", start, end, EFFECT_NOT_SELECTED, false);
                    }
                }
            };
            if (mSelectedEffect != nullptr) {
                addMarks(mSelectedEffect);
            }
            if (MultipleEffectsSelected()) {
                for (const auto& layer : GetLayersWithSelectedEffects()) {
                    for (const auto& ef : layer->GetAllEffects()) {
                        if (ef->GetSelected() == EFFECT_LT_SELECTED ||
                            ef->GetSelected() == EFFECT_RT_SELECTED ||
                            ef->GetSelected() == EFFECT_SELECTED) {
                            addMarks(ef);
                        }
                    }
                }
            }
            Draw();
        }
    }
}

void EffectsGrid::OnGridPopup(wxCommandEvent& event) {
    
    int id = event.GetId();
    if (id == ID_GRID_MNU_CUT) {
        spdlog::debug("OnGridPopup - CUT");
        ((MainSequencer*)mParent)->Cut();
    } else if (id == ID_GRID_MNU_COPY) {
        spdlog::debug("OnGridPopup - COPY");
        ((MainSequencer*)mParent)->CopySelectedEffects();
    } else if (id == ID_GRID_MNU_PASTE) {
        spdlog::debug("OnGridPopup - PASTE");
        ((MainSequencer*)mParent)->Paste();
    } else if (id == ID_GRID_MNU_DELETE) {
        spdlog::debug("OnGridPopup - DELETE");
        DeleteSelectedEffects();
    } else if (id == ID_GRID_MNU_RESETEFFECT) {
        spdlog::debug("OnGridPopup - RESETEFFECT");
        ResetEffect();
    } else if (id == ID_GRID_MNU_DESCRIPTION) {
        spdlog::debug("OnGridPopup - DESCRIPTION");
        SetEffectsDescription();
    } else if (id == ID_GRID_MNU_LOCK) {
        spdlog::debug("OnGridPopup - LOCK");
        LockEffects(true);
    } else if (id == ID_GRID_MNU_UNLOCK) {
        spdlog::debug("OnGridPopup - UNLOCK");
        LockEffects(false);
    } else if (id == ID_GRID_MNU_RENDERDISABLE) {
        spdlog::debug("OnGridPopup - RENDERDISABLE");
        DisableRenderEffects(true);
    } else if (id == ID_GRID_MNU_FINDEFFECTFORDATA) {
        uint8_t chans = 0;
        uint32_t channel = FindChannel(_findDataRI->element, _findDataRI->strandIndex, _findDataRI->nodeIndex, chans);
        if (channel != 0xFFFFFFFF) {
            int strandAdj = 0;
            std::string parent;
            if (_findDataRI->element->GetType() == ElementType::ELEMENT_TYPE_STRAND) {
                strandAdj -= dynamic_cast<StrandElement*>(_findDataRI->element)->GetModelElement()->GetSubModelCount();
                parent = dynamic_cast<StrandElement*>(_findDataRI->element)->GetModelElement()->GetName();
            }
            spdlog::debug("FIND EFFECTS IMPACTING NODE: Element: {} {} {} strand {} node {} -> channels {}-{}", (char*)_findDataRI->element->GetTypeDescription().c_str(), (char*)_findDataRI->element->GetName().c_str(), (char*)parent.c_str(), _findDataRI->strandIndex + 1 + strandAdj, _findDataRI->nodeIndex + 1, channel + 1, channel + chans);
            FindEffectsForData(channel, chans, _findDataMS);
        } else {
            std::vector<findDataEffect> actual;
            xlights->ShowDataFindPanel();
            xlights->GetFindDataPanel()->UpdateEffects(actual, this);
        }
    } else if (id == ID_GRID_MNU_RENDERENABLE) {
        spdlog::debug("OnGridPopup - RENDERENABLE");
        DisableRenderEffects(false);
    } else if (id == ID_GRID_MNU_TIMING) {
        spdlog::debug("OnGridPopup - TIMING");
        SetEffectsTiming();
    } else if (id == ID_GRID_MNU_RANDOM_EFFECTS) {
        spdlog::debug("OnGridPopup - RANDOM");
        if (OneCellSelected()) {
            ScrollToDropRow();
        }
        Effect* ef = FillRandomEffects();
        SelectEffect(ef);
    } else if (id == ID_GRID_MNU_UNDO) {
        spdlog::debug("OnGridPopup - UNDO");
        _rightClickEffect = nullptr;
        ((MainSequencer*)mParent)->UndoOrRedo(false);
    } else if (id == ID_GRID_MNU_REDO) {
        spdlog::debug("OnGridPopup - REDO");
        _rightClickEffect = nullptr;
        ((MainSequencer*)mParent)->UndoOrRedo(true);
    } else if (id == ID_GRID_MNU_ALIGN_START_TIMES) {
        spdlog::debug("OnGridPopup - ALIGN_START");
        AlignSelectedEffects(EFF_ALIGN_MODE::ALIGN_START_TIMES);
    } else if (id == ID_GRID_MNU_ALIGN_END_TIMES) {
        spdlog::debug("OnGridPopup - ALIGN_END");
        AlignSelectedEffects(EFF_ALIGN_MODE::ALIGN_END_TIMES);
    } else if (id == ID_GRID_MNU_ALIGN_BOTH_TIMES) {
        spdlog::debug("OnGridPopup - ALIGN_BOTH");
        AlignSelectedEffects(EFF_ALIGN_MODE::ALIGN_BOTH_TIMES);
    } else if (id == ID_GRID_MNU_ALIGN_CENTERPOINTS) {
        spdlog::debug("OnGridPopup - ALIGN_CENTER");
        AlignSelectedEffects(EFF_ALIGN_MODE::ALIGN_CENTERPOINTS);
    } else if (id == ID_GRID_MNU_ALIGN_MATCH_DURATION) {
        spdlog::debug("OnGridPopup - MATCH_DURATION");
        AlignSelectedEffects(EFF_ALIGN_MODE::ALIGN_MATCH_DURATION);
    } else if (id == ID_GRID_MNU_ALIGN_START_TIMES_SHIFT) {
        spdlog::debug("OnGridPopup - ALIGN_START_TIMES_SHIFT");
        AlignSelectedEffects(EFF_ALIGN_MODE::ALIGN_START_TIMES_SHIFT);
    } else if (id == ID_GRID_MNU_ALIGN_END_TIMES_SHIFT) {
        spdlog::debug("OnGridPopup - ALIGN_END_TIMES_SHIFT");
        AlignSelectedEffects(EFF_ALIGN_MODE::ALIGN_END_TIMES_SHIFT);
    } else if (id == ID_GRID_MNU_ALIGN_TO_TIMING_MARK) {
        spdlog::debug("OnGridPopup - ID_GRID_MNU_ALIGN_TO_TIMING_MARK");
        AlignSelectedEffectsToTimingMark();
    } else if (id == ID_GRID_MNU_CLOSE_GAP) {
        spdlog::debug("OnGridPopup - ID_GRID_MNU_CLOSE_GAP");
        CloseGap();
    } else if (id == ID_GRID_MNU_CREATE_TIMING_FROM_EFFECT) {
        spdlog::debug("OnGridPopup - CREATE_TIMING_FROM_EFFECT");
        CreateTimingFromSelectedEffects();
    } else if (id == ID_GRID_MNU_SPLIT_EFFECT) {
        spdlog::debug("OnGridPopup - SPLIT_EFFECT");
        if (mSelectedEffect != nullptr) {
            mSequenceElements->get_undo_mgr().CreateUndoStep();
            for (const auto& layer : GetLayersWithSelectedEffects()) {
                for (auto& eff : layer->GetAllEffects()) {
                    if (eff->GetSelected() == EFFECT_SELECTED && !eff->IsLocked()) {
                        long s = eff->GetStartTimeMS();
                        long e = eff->GetEndTimeMS();
                        if (MultipleEffectsSelected()) {
                            mDropStartTimeMS = (float)(e - s) / 2.0f;
                        } else {
                            mDropStartTimeMS = mRightClickStartTimeMS;
                        }
                        if (e - s > mSequenceElements->GetFrameMS()) {
                            auto el = eff->GetParentEffectLayer();
                            float splitf = mDropStartTimeMS;
                            if (mDropStartTimeMS <= s || mDropStartTimeMS >= e) {
                                splitf = (float)(e - s) / 2.0f;
                            } else {
                                splitf -= s;
                            }
                            auto& exec = mSequenceElements->GetCommandExecutor();
                            long newend = TimeLine::RoundToMultipleOfPeriod((float)s + splitf, mSequenceElements->GetFrameMS());
                            exec.MoveEffect(eff, eff->GetStartTimeMS(), newend);

                            long newstart = newend;
                            newend = e;

                            Effect* newef = exec.AddEffect(el, xlights->GetEffectManager().GetEffectName(eff->GetEffectIndex()), eff->GetSettingsAsString(), eff->GetPaletteAsString(), newstart, newend, EFFECT_SELECTED, false);

                            // AdjustSettingsAfterSplit changes both halves.
                            exec.EditEffect(eff, [&](Effect&) {
                                exec.EditEffect(newef, [&](Effect&) {
                                    xlights->GetEffectManager().GetEffect(newef->GetEffectIndex())->AdjustSettingsAfterSplit(eff, newef);
                                });
                            });

                        }
                    }
                }
            }
            mSelectedEffect->SetSelected(EFFECT_SELECTED);

            sendRenderDirtyEvent();
        }
    } else if (id == ID_GRID_MNU_DUPLICATE_EFFECT) {
        spdlog::debug("OnGridPopup - DUPLICATE_EFFECT");
        DuplicateSelectedEffects();
    } else if (id == ID_GRID_MNU_FILL_REGION) {
        spdlog::debug("OnGridPopup - FILL_REGION");
        FillRegionFromTimingMarks();
    } else if (id == ID_GRID_MNU_PRESETS) {
        spdlog::debug("OnGridPopup - PRESETS");

        // xlights->CreatePresetIcons();
        // spdlog::debug("Preset icons created.");

        xlights->ShowPresetsPanel();
    } else if (id == ID_GRID_MNU_AUTOLABEL) {
        AutoLabelDialog dlg(this);

        if (dlg.ShowModal() == wxID_OK) {
            int start = dlg.GetStart();
            int end = dlg.GetEnd();
            bool overwrite = dlg.IsOverwrite();
            int current = start;
            int increment = start <= end ? 1 : -1;

            mSequenceElements->get_undo_mgr().CreateUndoStep();
            auto el = mSelectedEffect->GetParentEffectLayer();
            for (int i = 0; i < el->GetEffectCount(); i++) {
                auto eff = el->GetEffect(i);
                if (eff->GetSelected() || eff->GetID() == mSelectedEffect->GetID()) {
                    if (overwrite || eff->GetEffectName() == "") {
                        mSequenceElements->GetCommandExecutor().ModifyEffect(eff, std::to_string(current), SettingsChange{}, SettingsChange{});

                        current += increment;
                        if (increment == 1 && current > end)
                            current = start;
                        else if (increment == -1 && current < end)
                            current = start;
                    }
                }
            }
            wxCommandEvent eventRowHeaderChanged(EVT_ROW_HEADINGS_CHANGED);
            wxPostEvent(mParent, eventRowHeaderChanged);
        }
    } else if (id == ID_GRID_MNU_BREAKDOWN_PHRASE) {
        spdlog::debug("OnGridPopup - ID_GRID_MNU_BREAKDOWN_PHRASE");
        Effect* phrase_effect = mSelectedEffect;
        EffectLayer* word_layer;
        TimingElement* element = dynamic_cast<TimingElement*>(phrase_effect->GetParentEffectLayer()->GetParentElement());
        bool found_locked = false;
        // One undo step, including the layer (and unfixing) it may add.
        mSequenceElements->get_undo_mgr().CreateUndoStep();
        ElementEdits::SetTimingFixed(*mSequenceElements, element, 0);
        if (element->GetEffectLayerCount() == 1) {
            word_layer = mSequenceElements->GetCommandExecutor().InsertLayer(element, element->GetEffectLayerCount());
        } else {
            word_layer = element->GetEffectLayer(1);
        }

        for (auto&& e : word_layer->GetAllEffectsByTime(phrase_effect->GetStartTimeMS(), phrase_effect->GetEndTimeMS())) {
            if (e->IsLocked()) {
                found_locked = true;
                break;
            }
        }

        if (found_locked) {
            wxMessageBox("Locked words in the way - Can not break down phrase", "Error", wxOK);
        } else {
            word_layer->UnSelectAllEffects();
            word_layer->SelectEffectsInTimeRange(phrase_effect->GetStartTimeMS(), phrase_effect->GetEndTimeMS());
            word_layer->DeleteSelectedEffects(mSequenceElements->get_undo_mgr());
            BreakdownPhrase(word_layer, phrase_effect->GetStartTimeMS(), phrase_effect->GetEndTimeMS(), phrase_effect->GetEffectName(), mSequenceElements->GetFrequency(), mSequenceElements->get_undo_mgr());
            element->SetCollapsed(false);
            mSequenceElements->PopulateRowInformation();
            ((MainSequencer*)mParent)->ShowTimingTrack(element);
            wxCommandEvent eventRowHeaderChanged(EVT_ROW_HEADINGS_CHANGED);
            wxPostEvent(mParent, eventRowHeaderChanged);
        }
    } else if (id == ID_GRID_MNU_BREAKDOWN_PHRASES) {
        spdlog::debug("OnGridPopup - ID_GRID_MNU_BREAKDOWN_PHRASES");
        Effect* phrase_effect = mSelectedEffect;
        EffectLayer* word_layer;
        TimingElement* element = dynamic_cast<TimingElement*>(phrase_effect->GetParentEffectLayer()->GetParentElement());
        bool found_locked = false;
        // One undo step, including the layer (and unfixing) it may add.
        mSequenceElements->get_undo_mgr().CreateUndoStep();
        ElementEdits::SetTimingFixed(*mSequenceElements, element, 0);
        if (element->GetEffectLayerCount() == 1) {
            word_layer = mSequenceElements->GetCommandExecutor().InsertLayer(element, element->GetEffectLayerCount());
        } else {
            word_layer = element->GetEffectLayer(1);
        }

        word_layer->UnSelectAllEffects();
        word_layer->SelectEffectsInTimeRange(phrase_effect->GetStartTimeMS(), phrase_effect->GetEndTimeMS());
        EffectLayer* layer = phrase_effect->GetParentEffectLayer();
        for (int x = 0; x < layer->GetEffectCount(); x++) {
            phrase_effect = layer->GetEffect(x);
            if (phrase_effect->GetSelected() != EFFECT_NOT_SELECTED) {
                for (auto&& e : word_layer->GetAllEffectsByTime(phrase_effect->GetStartTimeMS(), phrase_effect->GetEndTimeMS())) {
                    if (e->IsLocked()) {
                        found_locked = true;
                        break;
                    }
                }
                word_layer->SelectEffectsInTimeRange(phrase_effect->GetStartTimeMS(), phrase_effect->GetEndTimeMS());
            }
            if (found_locked) {
                break;
            }
        }

        if (found_locked) {
            wxMessageBox("Locked words in the way - Can not break down phrase", "Error", wxOK);
            word_layer->UnSelectAllEffects();
        } else {
            word_layer->DeleteSelectedEffects(mSequenceElements->get_undo_mgr());
            for (int x = 0; x < layer->GetEffectCount(); x++) {
                phrase_effect = layer->GetEffect(x);
                if (phrase_effect->GetSelected() != EFFECT_NOT_SELECTED) {
                    BreakdownPhrase(word_layer, phrase_effect->GetStartTimeMS(), phrase_effect->GetEndTimeMS(), phrase_effect->GetEffectName(), mSequenceElements->GetFrequency(), mSequenceElements->get_undo_mgr());
                }
            }
            element->SetCollapsed(false);
            mSequenceElements->PopulateRowInformation();
            ((MainSequencer*)mParent)->ShowTimingTrack(element);
            wxCommandEvent eventRowHeaderChanged(EVT_ROW_HEADINGS_CHANGED);
            wxPostEvent(mParent, eventRowHeaderChanged);
        }
    } else if (id == ID_GRID_MNU_AI_IMAGE_PHRASE) {
        spdlog::debug("OnGridPopup - ID_GRID_MNU_AI_IMAGE_PHRASE");
        GenerateAIImageForPhrase(mSelectedEffect);
    } else if (id == ID_GRID_MNU_HALVETIMINGS) {
        wxNumberEntryDialog dlg(this, "", "Divide timings by:", "Divide Timings", 2, 2, 100);

        if (dlg.ShowModal() == wxID_OK) {
            int by = dlg.GetValue();
            mSequenceElements->get_undo_mgr().CreateUndoStep();
            auto el = mSelectedEffect->GetParentEffectLayer();
            auto frequency = mTimeline->GetTimeFrequency();
            int base_timing = 1000.0 / frequency;
            for (int i = 0; i < el->GetEffectCount(); i++) {
                auto ef = el->GetEffect(i);
                if (ef->GetSelected() || ef->GetID() == mSelectedEffect->GetID()) {
                    long s = ef->GetStartTimeMS();
                    long e = ef->GetEndTimeMS();
                    if (e - s > base_timing) {
                        float splitf = (float)(e - s) / (float)by;
                        auto& exec = mSequenceElements->GetCommandExecutor();
                        long newend = TimeLine::RoundToMultipleOfPeriod((float)s + splitf, frequency);
                        exec.MoveEffect(ef, ef->GetStartTimeMS(), newend);

                        for (int j = 1; j < by; j++) {
                            long newstart = newend;
                            if (j == by - 1) {
                                newend = e;
                            } else {
                                newend = TimeLine::RoundToMultipleOfPeriod((long)((float)s + splitf * (float)(j + 1)), frequency);
                            }

                            if (newstart != newend) {
                                exec.AddEffect(el, "", "", "", newstart, newend, EFFECT_SELECTED, false);
                                ++i; // jump over the one we just inserted
                            }
                        }
                        ef->SetSelected(EFFECT_SELECTED);
                    }
                }
            }
        }
    } else if (id == ID_GRID_MNU_BREAKDOWN_WORD) {
        spdlog::debug("OnGridPopup - ID_GRID_MNU_BREAKDOWN_WORD");
        Effect* word_effect = mSelectedEffect;
        EffectLayer* phoneme_layer;
        Element* element = word_effect->GetParentEffectLayer()->GetParentElement();
        bool found_locked = false;
        // One undo step, including the layer (and unfixing) it may add.
        mSequenceElements->get_undo_mgr().CreateUndoStep();

        if (element->GetEffectLayerCount() < 3) {
            phoneme_layer = mSequenceElements->GetCommandExecutor().InsertLayer(element, element->GetEffectLayerCount());
        } else {
            phoneme_layer = element->GetEffectLayer(2);
        }

        for (auto&& e : phoneme_layer->GetAllEffectsByTime(word_effect->GetStartTimeMS(), word_effect->GetEndTimeMS())) {
            if (e->IsLocked()) {
                found_locked = true;
                break;
            }
        }

        if (found_locked) {
            wxMessageBox("Locked phonemes in the way - Can not break down word", "Error", wxOK);
        } else {
            phoneme_layer->UnSelectAllEffects();
            phoneme_layer->SelectEffectsInTimeRange(word_effect->GetStartTimeMS(), word_effect->GetEndTimeMS());
            phoneme_layer->DeleteSelectedEffects(mSequenceElements->get_undo_mgr());
            xLightsFrame* xframe = xLightsApp::GetFrame();
            xframe->LoadPhonemeDictionaries(true, mBreakdownLanguage);
            const LyricTrackLanguage language(xframe->dictionary, dynamic_cast<TimingElement*>(element), mBreakdownLanguage);
            BreakdownWord(phoneme_layer, word_effect->GetStartTimeMS(), word_effect->GetEndTimeMS(), word_effect->GetEffectName(), mSequenceElements->GetFrequency(), xframe->dictionary, mSequenceElements->get_undo_mgr(), language.At(word_effect->GetStartTimeMS()));
            element->SetCollapsed(false);
            mSequenceElements->PopulateRowInformation();
            ((MainSequencer*)mParent)->ShowTimingTrack(element);
            wxCommandEvent eventRowHeaderChanged(EVT_ROW_HEADINGS_CHANGED);
            wxPostEvent(mParent, eventRowHeaderChanged);
        }
    } else if (id == ID_GRID_MNU_BREAKDOWN_WORDS) {
        spdlog::debug("OnGridPopup - ID_GRID_MNU_BREAKDOWN_WORDS");
        Effect* word_effect = mSelectedEffect;
        EffectLayer* phoneme_layer;
        Element* element = word_effect->GetParentEffectLayer()->GetParentElement();
        bool found_locked = false;
        // One undo step, including the layer (and unfixing) it may add.
        mSequenceElements->get_undo_mgr().CreateUndoStep();

        if (element->GetEffectLayerCount() < 3) {
            phoneme_layer = mSequenceElements->GetCommandExecutor().InsertLayer(element, element->GetEffectLayerCount());
        } else {
            phoneme_layer = element->GetEffectLayer(2);
        }
        phoneme_layer->UnSelectAllEffects();
        phoneme_layer->SelectEffectsInTimeRange(word_effect->GetStartTimeMS(), word_effect->GetEndTimeMS());
        EffectLayer* layer = word_effect->GetParentEffectLayer();
        for (int x = 0; x < layer->GetEffectCount(); x++) {
            word_effect = layer->GetEffect(x);
            if (word_effect->GetSelected() != EFFECT_NOT_SELECTED) {
                for (auto&& e : phoneme_layer->GetAllEffectsByTime(word_effect->GetStartTimeMS(), word_effect->GetEndTimeMS())) {
                    if (e->IsLocked()) {
                        found_locked = true;
                        break;
                    }
                }
                phoneme_layer->SelectEffectsInTimeRange(word_effect->GetStartTimeMS(), word_effect->GetEndTimeMS());
            }
            if (found_locked) {
                break;
            }
        }

        if (found_locked) {
            wxMessageBox("Locked phonemes in the way - Can not break down words", "Error", wxOK);
            phoneme_layer->UnSelectAllEffects();
        } else {
            phoneme_layer->DeleteSelectedEffects(mSequenceElements->get_undo_mgr());
            xLightsFrame* xframe = xLightsApp::GetFrame();
            xframe->LoadPhonemeDictionaries(true, mBreakdownLanguage);
            const LyricTrackLanguage language(xframe->dictionary, dynamic_cast<TimingElement*>(element), mBreakdownLanguage);
            for (int x = 0; x < layer->GetEffectCount(); x++) {
                word_effect = layer->GetEffect(x);
                if (word_effect->GetSelected() != EFFECT_NOT_SELECTED) {
                    BreakdownWord(phoneme_layer, word_effect->GetStartTimeMS(), word_effect->GetEndTimeMS(), word_effect->GetEffectName(), mSequenceElements->GetFrequency(), xframe->dictionary, mSequenceElements->get_undo_mgr(), language.At(word_effect->GetStartTimeMS()));
                }
            }
            element->SetCollapsed(false);
            mSequenceElements->PopulateRowInformation();
            ((MainSequencer*)mParent)->ShowTimingTrack(element);
            wxCommandEvent eventRowHeaderChanged(EVT_ROW_HEADINGS_CHANGED);
            wxPostEvent(mParent, eventRowHeaderChanged);
        }
    } else if (id == ID_GRID_MNU_DUPLICATE_TO_TIMING_TRACK) {
        spdlog::debug("OnGridPopup - ID_GRID_MNU_DUPLICATE_TO_TIMING_TRACK");
        DuplicateSelectedTimingToTrack();
    } else if (id == ID_GRID_MNU_FIND) {
        Find();
    } else if (id == ID_GRID_MNU_FIND_NEXT) {
        FindNext();
    } else if (id == ID_GRID_MNU_FIND_PREVIOUS) {
        FindPrevious();
    } else if (id == ID_GRID_MNU_REPLACE) {
        Replace();
    } else if (id == ID_GRID_MNU_ADD_SHIMMER) {
        AddShimmer();
    } else if (id == ID_GRID_MNU_REMOVE_SHIMMER) {
        RemoveShimmer();
    } else if (id == ID_GRID_MNU_CREATE_SYMBOL) {
        CreateSymbolFromEffect();
    } else if (id == ID_GRID_MNU_UNLINK_SYMBOL) {
        UnlinkEffectFromSymbol();
    } else if (id >= ID_GRID_MNU_LINK_SYMBOL_BASE && id < ID_GRID_MNU_LINK_SYMBOL_BASE + 100) {
        int symbolIndex = id - ID_GRID_MNU_LINK_SYMBOL_BASE;
        LinkEffectToSymbol(symbolIndex);
    }
    Draw();
}

Effect* EffectsGrid::FillRandomEffects() {
    Effect* res = nullptr;
    SetCursor(wxCURSOR_WAIT);
    int row1 = mRangeStartRow;
    int row2 = mRangeEndRow;
    if (row1 > row2) {
        std::swap(row1, row2);
    }
    int selected_timing_row = mSequenceElements->GetSelectedTimingRow();
    if (selected_timing_row >= 0) {
        EffectLayer* tel = mSequenceElements->GetVisibleEffectLayer(selected_timing_row);
        if (tel != nullptr) {
            int timingIndex1 = mRangeStartCol;
            int timingIndex2 = mRangeEndCol;
            if (timingIndex1 > timingIndex2) {
                std::swap(timingIndex1, timingIndex2);
            }
            if (timingIndex1 != -1 && timingIndex2 != -1) {
                wxProgressDialog prog("Generating random effects", "This may take some time", 100, this, wxPD_APP_MODAL | wxPD_AUTO_HIDE | wxPD_CAN_ABORT);
                prog.Show();
                float progValue = 0;
                float den = (float)((row2 - row1 + 1) * (timingIndex2 - timingIndex1 + 1));
                float per = 0.01f;
                if (den != 0)
                    per = 100.0 / den;
                mSequenceElements->get_undo_mgr().CreateUndoStep();
                bool abort = false;
                for (int row = row1; row <= row2 && !abort; row++) {
                    EffectLayer* effectLayer = mSequenceElements->GetEffectLayer(row);
                    if (effectLayer != nullptr) {
                        for (int i = timingIndex1; i <= timingIndex2 && !abort; i++) {
                            Effect* eff = tel->GetEffect(i);
                            if (eff != nullptr) {
                                if (effectLayer->GetRangeIsClearMS(eff->GetStartTimeMS(), eff->GetEndTimeMS())) {
                                    std::string rndSettings, rndPalette;
                                    std::string rndEffectName = xlights->CreateEffectStringRandom(rndSettings, rndPalette);
                                    Effect* ef = mSequenceElements->GetCommandExecutor().AddEffect(effectLayer,
                                                                                                   rndEffectName,
                                                                                                   rndSettings,
                                                                                                   rndPalette,
                                                                                                   eff->GetStartTimeMS(),
                                                                                                   eff->GetEndTimeMS(),
                                                                                                   EFFECT_SELECTED,
                                                                                                   false);
                                    ApplyFaceStateOutline(ef);
                                    if (res == nullptr)
                                        res = ef;
                                    if (ef != nullptr) {
                                        if (!ef->IsRenderDisabled()) {
                                            sendRenderEvent(effectLayer->GetParentElement()->GetModelName(),
                                                            ef->GetStartTimeMS(),
                                                            ef->GetEndTimeMS(), true);
                                        }
                                        mSelectedEffect = ef;
                                    }
                                }
                            }
                            progValue += per;
                            prog.Update(progValue);
                            if (prog.WasCancelled()) {
                                abort = true;
                            }
                        }
                    }
                }
                prog.Update(100);
                if (!xlights->IsACActive()) {
                    mCellRangeSelected = false;
                }
            }
        }
    } else if (ScrollToDropRow()) {
        EffectLayer* el = mSequenceElements->GetVisibleEffectLayer(mDropRow);
        if (el != nullptr) {
            int end_time = mDropEndTimeMS;
            if (el->GetRangeIsClearMS(mDropStartTimeMS, end_time)) {
                std::string rndSettings, rndPalette;
                std::string rndEffectName = xlights->CreateEffectStringRandom(rndSettings, rndPalette);
                mSequenceElements->get_undo_mgr().CreateUndoStep();
                Effect* ef = mSequenceElements->GetCommandExecutor().AddEffect(el,
                                                                               rndEffectName,
                                                                               rndSettings,
                                                                               rndPalette,
                                                                               mDropStartTimeMS,
                                                                               mDropEndTimeMS,
                                                                               EFFECT_SELECTED,
                                                                               false);
                ApplyFaceStateOutline(ef);

                if (res == nullptr)
                    res = ef;

                if (ef == nullptr) {
                    mSequenceElements->get_undo_mgr().RemoveUnusedMarkers();
                } else {
                    RaiseSelectedEffectChanged(ef, true);
                    mSelectedEffect = ef;
                    if (!ef->GetPaletteMap().empty() && !ef->IsRenderDisabled()) {
                        sendRenderEvent(el->GetParentElement()->GetModelName(),
                                        mDropStartTimeMS,
                                        mDropEndTimeMS, true);
                    }
                    mPartialCellSelected = false;
                }
            }
        }
    }
    Draw();
    SetCursor(wxCURSOR_ARROW);
    return res;
}

void EffectsGrid::ProcessDroppedEffect(Effect* effect) {
    DropMarquee();
    ForgetFilteredSelection();
    mSelectedEffect = effect;
    mSelectedRow = GetEffectRow(effect);
    RaiseSelectedEffectChanged(effect, true);
}

void EffectsGrid::OnLostMouseCapture(wxMouseCaptureLostEvent& event) {
    CancelMouseOperations();
    // Loading the panels takes the focus and can open a dialog, which must wait until the capture has gone.
    CallAfter([this] {
        if (xLightsFrame::IsModalDialogOpen()) {
            FinishMarqueeOnIdle();
        } else {
            FinishMarquee();
        }
    });
}

// The panels must be loaded before the user can edit in them, so don't wait for the mouse to come back to the grid.
void EffectsGrid::FinishMarqueeOnIdle() {
    if (!mMarqueeActive || mMarqueeIdleBound) {
        return;
    }
    mMarqueeIdleBound = true;
    // The frame sets wxIDLE_PROCESS_SPECIFIED, so only windows with this style get idle events.
    SetExtraStyle(GetExtraStyle() | wxWS_EX_PROCESS_IDLE);
    Bind(wxEVT_IDLE, &EffectsGrid::OnMarqueeIdle, this);
}

void EffectsGrid::OnMarqueeIdle(wxIdleEvent& event) {
    event.Skip();
    if (mMarqueeActive && !mDragging && xLightsFrame::IsModalDialogOpen()) {
        return;
    }
    mMarqueeIdleBound = false;
    SetExtraStyle(GetExtraStyle() & ~wxWS_EX_PROCESS_IDLE);
    Unbind(wxEVT_IDLE, &EffectsGrid::OnMarqueeIdle, this);
    if (!mDragging) {
        FinishMarquee();
    }
}

bool EffectsGrid::AdjustDropLocations(int x, EffectLayer* el) {
    bool return_val = false;
    int time = mTimeline->GetAbsoluteTimeMSfromPosition(x);

    int startT = mTimeline->GetAbsoluteTimeMSfromPosition(mDropStartX);
    int endT = mTimeline->GetAbsoluteTimeMSfromPosition(mDropEndX);

    if (!el->GetRangeIsClearMS(startT, endT)) {
        Effect* before_eff = el->GetEffectBeforeEmptyTime(time);
        if (before_eff != nullptr) {
            int endPos = mTimeline->GetPositionFromTimeMS(before_eff->GetEndTimeMS());
            if (endPos > mDropStartX) {
                mDropStartX = endPos;
                mDropStartTimeMS = before_eff->GetEndTimeMS();
                return_val = true;
            }
        }
        Effect* after_eff = el->GetEffectAfterEmptyTime(time);
        if (after_eff != nullptr) {
            int sPos = mTimeline->GetPositionFromTimeMS(after_eff->GetStartTimeMS());
            if (sPos < mDropEndX) {
                mDropEndX = sPos;
                mDropEndTimeMS = after_eff->GetStartTimeMS();
                return_val = true;
            }
        }
    }
    return return_val;
}

bool EffectsGrid::DragOver(int x, int y) {
    

    if (mSequenceElements == nullptr) {
        return false;
    }

    mDragDropping = false;
    int row = GetRow(y);
    if (row < (int)mSequenceElements->GetVisibleRowInformationSize()) {
        int effectIndex;
        HitLocation selectionType;
        int time = mTimeline->GetRawTimeMSfromPosition(x);

        Effect* selectedEffect = GetEffectAtRowAndTime(row, time, effectIndex, selectionType);
        if (selectedEffect != nullptr) {
            mDragDropping = true;
            mDropStartX = mTimeline->GetPositionFromTimeMS(selectedEffect->GetStartTimeMS());
            mDropEndX = mTimeline->GetPositionFromTimeMS(selectedEffect->GetEndTimeMS());
            mDropStartTimeMS = selectedEffect->GetStartTimeMS();
            mDropEndTimeMS = selectedEffect->GetEndTimeMS();
            mDropRow = row;
        } else {
            int selectedTimingIndex = mSequenceElements->GetSelectedTimingRow();
            bool freeform_drop = false;
            if (selectedTimingIndex >= 0) {
                EffectLayer* tel = mSequenceElements->GetVisibleEffectLayer(selectedTimingIndex);
                int timingIndex = 0;
                if (tel == nullptr) {
                    // selected timing row index can be stale (e.g. after an import changed the rows)
                    freeform_drop = true;
                } else if (tel->HitTestEffectByTime(time, timingIndex)) {
                    EffectLayer* el = mSequenceElements->GetVisibleEffectLayer(row);
                    if (el != nullptr) {
                        mDropStartX = mTimeline->GetPositionFromTimeMS(tel->GetEffect(timingIndex)->GetStartTimeMS());
                        mDropEndX = mTimeline->GetPositionFromTimeMS(tel->GetEffect(timingIndex)->GetEndTimeMS());
                        mDropStartTimeMS = tel->GetEffect(timingIndex)->GetStartTimeMS();
                        mDropEndTimeMS = tel->GetEffect(timingIndex)->GetEndTimeMS();
                        AdjustDropLocations(x, el);
                        mDragDropping = true;
                        mDropRow = row;
                    }
                } else {
                    freeform_drop = true;
                }
            } else {
                freeform_drop = true;
            }
            if (freeform_drop) {
                EffectLayer* el = mSequenceElements->GetVisibleEffectLayer(row);
                if (el != nullptr) {
                    mDropStartTimeMS = mTimeline->GetAbsoluteTimeMSfromPosition(x);
                    mDropStartTimeMS -= 500;
                    if (mDropStartTimeMS < 0)
                        mDropStartTimeMS = 0;
                    mDropEndTimeMS = mDropStartTimeMS + 1000;
                    mDropStartX = mTimeline->GetPositionFromTimeMS(mDropStartTimeMS);
                    mDropEndX = mTimeline->GetPositionFromTimeMS(mDropEndTimeMS);
                    AdjustDropLocations(x, el);
                    mDragDropping = true;
                    mDropRow = row;
                }
            }
        }
    }
    Draw();
    return mDragDropping;
}

void EffectsGrid::OnDrop(int x, int y) {
    if (mDragDropping) {
        RaiseEffectDropped(x, y);
        mDragDropping = false;
    }

    Draw();
}

bool EffectsGrid::IsDroppingBetweenTimingMarks() const {
    // is any timing mark active
    if (mSequenceElements->GetSelectedTimingRow() == -1) {
        return false;
    }

    EffectLayer* tel = mSequenceElements->GetVisibleEffectLayer(mSequenceElements->GetSelectedTimingRow());
    if (tel == nullptr)
        return false; // this should never happen

    Effect* e = tel->GetEffectAtTime((mDropStartTimeMS + mDropEndTimeMS) / 2);
    if (e == nullptr)
        return false;

    return (e->GetStartTimeMS() == mDropStartTimeMS && e->GetEndTimeMS() == mDropEndTimeMS);
}

void EffectsGrid::OnDropFiles(int x, int y, const wxArrayString& files) {
    if (files.size() > 0) {
        long tlEnd = mTimeline->GetSequenceEnd();

        int row = GetRow(y);
        if (row >= (int)mSequenceElements->GetVisibleRowInformationSize()) {
            return; // we are not one a row
        }
        EffectLayer* effectLayer = mSequenceElements->GetVisibleEffectLayer(row);
        if (effectLayer == nullptr)
            return;
        Effect* e = effectLayer->GetEffectAfterEmptyTime(mDropStartTimeMS);

        long nextEffectStart = 999999999;
        if (e != nullptr) {
            nextEffectStart = e->GetStartTimeMS();
        }

        wxString file = files.front();
        std::string effectName = "";
        if (VideoEffect::IsVideoFile(file)) {
            effectName = "Video";

            if (!IsDroppingBetweenTimingMarks()) {
                long videoEnd = mDropStartTimeMS + VideoReader::GetVideoLength(file);
                mDropEndTimeMS = std::min(std::min(tlEnd, videoEnd), nextEffectStart);
            }
        } else if (PicturesEffect::IsPictureFile(file)) {
            effectName = "Pictures";
        } else if (GlediatorEffect::IsGlediatorFile(file)) {
            effectName = "Glediator";

            if (IsDroppingBetweenTimingMarks()) {
                Model* m = xlights->GetModel(effectLayer->GetParentElement()->GetModelName());
                if (m != nullptr) {
                    xlSize size(m->GetDefaultBufferWi(), m->GetDefaultBufferHt());
                    GlediatorReader gr(file, size);
                    long glediatorEnd = mDropStartTimeMS + gr.GetFrames() * mTimeline->GetFrameMS();

                    mDropEndTimeMS = std::min(std::min(tlEnd, glediatorEnd), nextEffectStart);
                }
            }
        } else if (ShaderEffect::IsShaderFile(file)) {
            effectName = "Shader";
        }

        if (effectName != "") {
            if (mRangeStartCol == -1) {
                if (mDropEndTimeMS <= mDropStartTimeMS)
                    mDropEndTimeMS = mDropStartTimeMS + 1000;
            }
            CreateEffectForFile(x, y, effectName, file.ToStdString());
        }
    }
}

bool EffectsGrid::IsTopModelVisible() {
    Row_Information_Struct* topRow = mSequenceElements->GetVisibleRowInformation(mSequenceElements->GetNumberOfTimingRows());
    // no model rows at all, so there is nothing between the timing rows and the top model row
    return topRow == nullptr || topRow->Index == mSequenceElements->GetNumberOfTimingRows();
}

bool EffectsGrid::IsMouseOverTiming(int y) {
    int rowIndex = GetRow(y);
    return rowIndex < mSequenceElements->GetNumberOfTimingRows();
}

void EffectsGrid::mouseMoved(wxMouseEvent& event) {
    if (!mIsInitialized || mSequenceElements == nullptr || mTimeline == nullptr) {
        return;
    }

    if ((mDragging || mResizing || mEffectMoveDragging) && event.Moving()) {
        // No button is down any more: a message box that opened during the click got its release.
        // Windows and Linux report the capture as lost then, macOS does not.
        wxMouseCaptureLostEvent lost;
        OnLostMouseCapture(lost);
        mSequenceElements->get_undo_mgr().SetCaptureUndo(false);
        mSequenceElements->get_undo_mgr().RemoveUnusedMarkers();
        Draw();
        return;
    }

    if (!mDragging) {
        FinishMarquee();
    }

    int rowIndex = GetRow(event.GetY());
    bool out_of_bounds = rowIndex < 0 || (rowIndex >= (int)mSequenceElements->GetVisibleRowInformationSize());

    if (mResizing) {
        mDragEndX = event.GetX();
        mDragEndY = event.GetY();
        // Resize() will check threshold for MOVE operations internally
        // For edge resizing, Resize() allows immediate response
        Resize(event.GetX(), event.AltDown(), event.ControlDown());
        Draw();
    } else if (mEffectMoveDragging) {
        if (!mEffectMoveDragThresholdExceeded) {
            int dx = abs(event.GetX() - mEffectMoveDragStartX);
            int dy = abs(event.GetY() - mEffectMoveDragStartY);
            if (dx >= DRAG_THRESHOLD || dy >= DRAG_THRESHOLD) {
                mEffectMoveDragThresholdExceeded = true;
            }
        }
        if (mEffectMoveDragThresholdExceeded) {
            mLastDragX = event.GetX();
            mLastDragY = event.GetY();
            mLastDragSnap = event.ControlDown();
            mLastDragAlt = event.AltDown();
            mLastDragShift = event.ShiftDown();
            UpdateEffectMoveDragState(mLastDragX, mLastDragY, mLastDragSnap, mLastDragAlt, mLastDragShift);
            Draw();
        }
    } else if (mDragging) {
        // Check if mouse has moved beyond threshold before updating drag selection
        if (!mDragThresholdExceeded) {
            int dx = abs(event.GetX() - mDragStartX);
            int dy = abs(event.GetY() - mDragStartY);
            if (dx >= DRAG_THRESHOLD || dy >= DRAG_THRESHOLD) {
                mDragThresholdExceeded = true;
            }
        }

        if (mDragThresholdExceeded) {
            // Only update Y when transferring between timing rows and model rows if the top model row is visible or the start point is in the same timing vs non timing as the new end
            // This prevents unexpected elements being selected on rows between the top model row and the timing rows when the elasic
            // band cross from timing to models
            if ((IsMouseOverTiming(mDragEndY) && IsMouseOverTiming(event.GetY())) ||
                (IsMouseOverTiming(event.GetY()) && IsMouseOverTiming(mDragStartY)) ||
                (!IsMouseOverTiming(mDragEndY) && !IsMouseOverTiming(event.GetY())) ||
                (!IsMouseOverTiming(event.GetY()) && !IsMouseOverTiming(mDragStartY)) ||
                IsTopModelVisible()) {
                mDragEndX = event.GetX();
                mDragEndY = event.GetY();
                UpdateSelectionRectangle();
            }
            else
            {
                mDragEndX = event.GetX();
                UpdateSelectionRectangle();
            }
            Draw();
        }
    } else if (m_wheel_down) {
        if (event.Dragging()) {
            if (xlights->CurrentSeqXmlFile == nullptr)
                return;

            MainSequencer* ms = xLightsApp::GetFrame()->GetMainSequencer();
            // Keep the time and row that were grabbed under the cursor
            wxScrollBar* bar = ms->ScrollBarEffectsHorizontal;
            if (bar->IsEnabled()) {
                const int pos = bar->GetThumbPosition();
                const int last = std::max(pos, bar->GetRange() - bar->GetThumbSize());
                const int next = std::clamp(mPanGrabTimeMS - mTimeline->GetTimeMSfromPosition(event.GetX()), 0, last);
                if (next != pos) {
                    bar->SetThumbPosition(next);
                    wxCommandEvent eventScroll(EVT_HORIZ_SCROLL);
                    ms->HorizontalScrollChanged(eventScroll);
                }
            }
            const int firstRow = mSequenceElements->GetFirstVisibleModelRow();
            const int lastRow = std::max(0, mSequenceElements->GetTotalNumberOfModelRows() - mSequenceElements->GetMaxModelsDisplayed());
            const int nextRow = std::clamp(mPanGrabRow - rowIndex, 0, lastRow);
            if (nextRow != firstRow) {
                ms->ScrollToRow(nextRow);
            }
        }
    } else {
        if (!xlights->IsACActive() || rowIndex < mSequenceElements->GetNumberOfTimingRows()) {
            if (!out_of_bounds) {
                Row_Information_Struct* rowInfo = mSequenceElements->GetVisibleRowInformation(rowIndex);
                if (rowInfo != nullptr && rowInfo->element != nullptr) {
                    RunMouseOverHitTests(rowIndex, event.GetX(), event.GetY());
                }
            }
        } else {
            static const wxCursor s_default(wxCURSOR_DEFAULT);
            SetCursor(s_default);
            mResizingMode = EFFECT_RESIZE_NO;
        }
    }

    int mouseTimeMS = mTimeline->GetAbsoluteTimeMSfromPosition(event.GetX());
    UpdateMousePosition(mouseTimeMS);
}

void adjustMS(int timeMS, int& min, int& max) {
    if (timeMS < min) {
        min = timeMS;
    }
    if (timeMS > max) {
        max = timeMS;
    }
}

void EffectsGrid::mouseLeftWindow(wxMouseEvent& event) {
    UpdateMousePosition(-1);
    m_wheel_down = false;
}

void EffectsGrid::mouseMiddleDown(wxMouseEvent& event) {
    if (mSequenceElements == nullptr || mTimeline == nullptr) {
        return;
    }
    mPanGrabTimeMS = mTimeline->GetRawTimeMSfromPosition(event.GetX());
    mPanGrabRow = GetRow(event.GetY()) + mSequenceElements->GetFirstVisibleModelRow();
    m_wheel_down = true;
}

void EffectsGrid::mouseMiddleUp(wxMouseEvent& event) {
    m_wheel_down = false;
}

int EffectsGrid::GetClippedPositionFromTimeMS(int ms) const {
    int i = mTimeline->GetPositionFromTimeMS(ms);
    if (i < -10) {
        i = -10;
    }
    if (i > GetSize().x) {
        i = GetSize().x;
    }
    return i;
}

void EffectsGrid::CreateEffectForFile(int x, int y, const std::string& effectName, const std::string& filename) {
    int row = GetRow(y);

    if (row >= (int)mSequenceElements->GetVisibleRowInformationSize()) {
        return;
    }

    mSequenceElements->ClearSelectedRanges();

    EffectLayer* effectLayer = mSequenceElements->GetVisibleEffectLayer(row);

    EffectRange effectRange = { 0 };
    effectRange.Layer = effectLayer;
    // Store start and end time. The effect text will be supplied by parent class
    effectRange.StartTime = mDropStartTimeMS;
    effectRange.EndTime = mDropEndTimeMS;
    mSequenceElements->AddSelectedRange(&effectRange);

    // Raise event
    wxCommandEvent eventDropped(EVT_EFFECTFILE_DROPPED);
    eventDropped.SetString(effectName + "|" + filename);
    wxPostEvent(GetParent(), eventDropped);
}

void EffectsGrid::PrepareEffectFiles(Effect* effect) {
    if (effect == nullptr) return;
    RenderableEffect* renderable = xlights->GetEffectManager().GetEffect(effect->GetEffectName());
    if (renderable != nullptr && renderable->needsLoadFiles()) {
        renderable->loadFiles(effect);
    }
}

void EffectsGrid::DropEffectAt(int row, const std::string& effectName, const std::string& effectSettings, const std::string& effectVersion, int startTime, int endTime, bool takePanelPalette) {
    if (row < 0 || row >= (int)mSequenceElements->GetVisibleRowInformationSize()) return;

    EffectLayer* el = mSequenceElements->GetVisibleEffectLayer(row);
    if (el == nullptr || el->GetParentElement()->GetType() == ElementType::ELEMENT_TYPE_TIMING) return;

    xlights->UnselectEffect();

    mSequenceElements->get_undo_mgr().CreateUndoStep();

    el->SelectEffectsInTimeRange(startTime, endTime);
    el->DeleteSelectedEffects(mSequenceElements->get_undo_mgr());

    auto& exec = mSequenceElements->GetCommandExecutor();
    Effect* effect = exec.AddEffect(el, effectName, effectSettings, "", startTime, endTime, EFFECT_SELECTED, false);

    if (effect != nullptr) {
        if (!effectSettings.empty() &&
            xlights->GetEffectManager().GetEffect(effectName) != nullptr &&
            xlights->GetEffectManager().GetEffect(effectName)->needToAdjustSettings(effectVersion)) {
            // Undoing the add removes the effect, so the migration needs no undo of its own.
            exec.EditEffect(effect, [&](Effect& e) {
                xlights->GetEffectManager().GetEffect(effectName)->adjustSettings(effectVersion, &e, false);
            }, false);
        }
        PrepareEffectFiles(effect);
        if (std::as_const(*effect).GetSettings()["E_CHOICE_Faces_UseState"].empty()) {
            ApplyFaceStateOutline(effect);
        }

        mDropRow = row;
        xlights->ResetPanelDefaultSettings(effectName, nullptr, true);
        if (takePanelPalette) {
            std::string panelPalette;
            xlights->GetEffectTextFromWindows(panelPalette);
            const std::string palette = PaletteForNewEffect(effectSettings, panelPalette);
            if (!palette.empty()) {
                // Part of the add, which is what undo removes.
                exec.EditEffect(effect, [&palette](Effect& e) { e.SetPalette(palette); }, false);
            }
        }
        ProcessDroppedEffect(effect);

        if (xlights->GetBufferPanel() != nullptr) {
            Model* modelFull = xlights->AllModels[el->GetParentElement()->GetFullName()];
            Model* modelName = xlights->AllModels[el->GetParentElement()->GetModelName()];
            if (modelFull != nullptr) {
                xlights->GetBufferPanel()->UpdateBufferStyles(modelFull);
            }
            if (modelName != nullptr) {
                xlights->GetBufferPanel()->UpdateCamera(modelName);
            }
        }

        if (!xlights->IsRenderSuspended()) {
            xlights->RenderEffectForModel(el->GetParentElement()->GetModelName(), startTime, endTime);
        }

        xlights->SetEffectControls(effect->GetParentEffectLayer()->GetParentElement()->GetFullName(),
                                  effect->GetEffectName(), effect->GetSettings(),
                                  effect->GetPaletteMap(), effect->GetStartTimeMS(),
                                  effect->GetEndTimeMS(), false);
    }

    xlights->GetMainSequencer()->PanelRowHeadings->Refresh(false);
    xlights->GetMainSequencer()->PanelEffectGrid->Refresh(false);
}

void EffectsGrid::GenerateAIImageForPhrase(Effect* phraseEffect) {
    if (phraseEffect == nullptr) return;

    auto services = xlights->GetAIServices(aiType::TYPE::IMAGES);
    if (services.empty()) {
        wxMessageBox("No AI image generation services are registered.\n"
                     "Configure an AI service in the Settings menu.",
                     "AI Generate", wxICON_INFORMATION | wxOK, this);
        return;
    }

    aiBase* serv = services[0];
    if (services.size() > 1) {
        wxArrayString choices;
        for (auto s : services) choices.push_back(s->GetLLMName());
        wxSingleChoiceDialog pick(this, "Choose AI Image Generator", "AI Image Generator", choices);
        if (pick.ShowModal() == wxID_CANCEL) return;
        serv = services[pick.GetSelection()];
    }

    // The phrase has no model/row of its own (it lives on the Lyrics timing
    // track) - ask which model row the generated Pictures effect should land
    // on.
    wxArrayString rowChoices;
    std::vector<int> rowIndexes;
    for (size_t i = 0; i < mSequenceElements->GetVisibleRowInformationSize(); ++i) {
        Row_Information_Struct* ri = mSequenceElements->GetVisibleRowInformation(i);
        if (ri == nullptr || ri->element == nullptr || ri->element->GetType() == ElementType::ELEMENT_TYPE_TIMING) continue;
        rowChoices.push_back(ri->displayName);
        rowIndexes.push_back((int)i);
    }
    if (rowChoices.empty()) {
        wxMessageBox("There are no model rows to place the generated image on.", "AI Generate", wxICON_INFORMATION | wxOK, this);
        return;
    }

    wxSingleChoiceDialog rowPick(this, "Place the generated image on which row?", "Generate AI Image for Phrase", rowChoices);
    if (rowPick.ShowModal() == wxID_CANCEL) return;
    int targetRow = rowIndexes[rowPick.GetSelection()];

    AIImageDialog dlg(this, serv);
    dlg.PromptBox->SetValue(phraseEffect->GetEffectName());
    dlg.SetEmbeddedMode(true);
    if (dlg.ShowModal() != wxID_OK) return;

    const wxImage& img = dlg.GetCurrentImage();
    if (!img.IsOk()) return;

    wxString name = wxString::Format("Images/ai_phrase_%lld.png", (long long)wxDateTime::Now().GetTicks());
    std::string namePath = ToStdString(name);
    mSequenceElements->GetSequenceMedia().AddEmbeddedImage(namePath, wxImageToXlImage(img));

    std::string effectSettings = "E_TEXTCTRL_Pictures_Filename=" + namePath;
    DropEffectAt(targetRow, "Pictures", effectSettings, xlights_version_string, phraseEffect->GetStartTimeMS(), phraseEffect->GetEndTimeMS());
}

int MapHitLocationToEffectSelection(HitLocation location) {
    switch (location) {
    case HitLocation::NONE:
        return EFFECT_NOT_SELECTED;
    case HitLocation::LEFT:
    case HitLocation::LEFT_EDGE:
    case HitLocation::LEFT_EDGE_DISCONNECT:
    case HitLocation::FADE_IN_HANDLE:
        return EFFECT_LT_SELECTED;
    case HitLocation::RIGHT:
    case HitLocation::RIGHT_EDGE:
    case HitLocation::RIGHT_EDGE_DISCONNECT:
    case HitLocation::FADE_OUT_HANDLE:
        return EFFECT_RT_SELECTED;
    case HitLocation::CENTER:
        return EFFECT_SELECTED;
    }
    return EFFECT_NOT_SELECTED;
}

Effect* EffectsGrid::GetEffectAtRowAndTime(int row, int ms, int& index, HitLocation& selectionType, int y) {
    
    EffectLayer* effectLayer = mSequenceElements->GetVisibleEffectLayer(row);

    Effect* eff = nullptr;
    selectionType = HitLocation::NONE;

    if (effectLayer == nullptr) {
        spdlog::critical("EffectsGrid::GetEffectAtRowAndTime effectLayer is nullptr for row {} ... bailing out.", row);
        return nullptr;
    }

    if (effectLayer->HitTestEffectByTime(ms, index)) {
        eff = effectLayer->GetEffect(index);
        int startPos = GetClippedPositionFromTimeMS(eff->GetStartTimeMS());
        int endPos = GetClippedPositionFromTimeMS(eff->GetEndTimeMS());
        int position = GetClippedPositionFromTimeMS(ms);
        int mid = (startPos + endPos) / 2;

        if (effectLayer->IsFixedTimingLayer()) {
            selectionType = HitLocation::NONE;
        } else {
            double fadeInTime = eff->GetSettings().GetDouble("T_TEXTCTRL_Fadein");
            double fadeOutTime = eff->GetSettings().GetDouble("T_TEXTCTRL_Fadeout");
            int durationMS = eff->GetEndTimeMS() - eff->GetStartTimeMS();

            bool checkFadeIn = (fadeInTime > 0.0 && durationMS > 0);
            bool checkFadeOut = (fadeOutTime > 0.0 && durationMS > 0);

            int inTransitionEnd = startPos;
            if (checkFadeIn) {
                inTransitionEnd = startPos + (int)(std::min(fadeInTime * 1000.0 / (double)durationMS, 1.0) * (double)(endPos - startPos));
            }
            int outTransitionStart = endPos;
            if (checkFadeOut) {
                outTransitionStart = endPos - (int)(std::min(fadeOutTime * 1000.0 / (double)durationMS, 1.0) * (double)(endPos - startPos));
            }

            int yRowTop = row * DEFAULT_ROW_HEADING_HEIGHT;
            bool yNearTop = (y != -1 && abs(y - (yRowTop + FADE_HANDLE_CENTER_Y_OFFSET)) <= FADE_HANDLE_HIT_SLOP);

            if (!eff->IsLocked() && yNearTop && checkFadeIn && abs(position - inTransitionEnd) <= FADE_HANDLE_HIT_SLOP) {
                selectionType = HitLocation::FADE_IN_HANDLE;
            } else if (!eff->IsLocked() && yNearTop && checkFadeOut && abs(position - outTransitionStart) <= FADE_HANDLE_HIT_SLOP) {
                selectionType = HitLocation::FADE_OUT_HANDLE;
            } else if (!eff->IsLocked()) {
            // Effects do not get wider with the scaling: the edges leave the middle to move it by, as at 100%.
            const int edge = std::clamp((endPos - startPos) / 6, 6, FromDIP(6));
            if ((endPos - startPos) < FromDIP(8)) {
                // too small to really differentiate, just
                // provide ability to make the effect larger
                if (position < mid) {
                    selectionType = HitLocation::LEFT_EDGE;
                } else {
                    selectionType = HitLocation::RIGHT_EDGE;
                }
            } else if (position > endPos - edge) {
                selectionType = HitLocation::RIGHT_EDGE;
            } else if (position > endPos - 2 * edge) {
                selectionType = HitLocation::RIGHT_EDGE_DISCONNECT;
            } else if (position > mid + FromDIP(8)) {
                selectionType = HitLocation::RIGHT;
            } else if (position < startPos + edge) {
                selectionType = HitLocation::LEFT_EDGE;
            } else if (position < startPos + 2 * edge) {
                selectionType = HitLocation::LEFT_EDGE_DISCONNECT;
            } else if (position < mid - FromDIP(8)) {
                selectionType = HitLocation::LEFT;
            } else {
                selectionType = HitLocation::CENTER;
            }
        } else {
            selectionType = HitLocation::CENTER;
        }
    }
}
    return eff;
}

void EffectsGrid::ClearSelection() {
    EndLivePreview();
    mDragging = false;
    DropMarquee();
    ForgetFilteredSelection();
    mResizing = false;
    mEffectLayer = nullptr;
    mResizeEffectIndex = -1;
    mDragThresholdExceeded = false;
    mDragDropping = false;
    mDropStartX = 0;
    mDropEndX = 0;
    mCellRangeSelected = false;
    mPartialCellSelected = false;
    mDragStartRow = 0;
    mDragStartX = -1;
    mDragStartY = -1;
    ResetEffectMoveDragState();
    UnselectEffect();
    mSelectedEffect = nullptr;
    mRangeCursorRow = mRangeStartRow;
    mRangeCursorCol = mRangeStartCol;
    mRangeStartRow = -1;
    mRangeEndRow = -1;
    mRangeStartCol = -1;
    mRangeEndCol = -1;
    mResizeEffectIndex = -1;
    SetRCToolTip();
}

void EffectsGrid::mouseDown(wxMouseEvent& event) {

    mPartialCellSelected = false;
    mMouseOperationsCancelled = false;
    mIgnoreNextRelease = false;
    DropMarquee();
    ForgetFilteredSelection();

    _doubleClick = false;

    // if no shift key clear any cell range selections
    if (!event.ShiftDown()) {
        mCellRangeSelected = false;
        mRangeStartCol = mRangeEndCol = mRangeStartRow = mRangeEndRow = -1;
    }
    if (mSequenceElements == nullptr) {
        return;
    }
    SetFocus();
    if (!(event.ShiftDown() || event.ControlDown() || event.AltDown()) && mResizingMode == EFFECT_RESIZE_NO) {
        mSequenceElements->UnSelectAllEffects();
    }
    int selectedTimeMS = mTimeline->GetAbsoluteTimeMSfromPosition(event.GetX());
    mStartResizeTimeMS = selectedTimeMS;
    int row = GetRow(event.GetY());
    mSelectedRow = mSequenceElements->GetRowFromVisibleRow(row);
    if (row >= (int)mSequenceElements->GetVisibleRowInformationSize() || row < 0) {
        Draw();
        return;
    }
    mSequenceElements->get_undo_mgr().CreateUndoStep();
    mSequenceElements->get_undo_mgr().SetCaptureUndo(true);
    int effectIndex;
    HitLocation selectionType;
    int time = mTimeline->GetRawTimeMSfromPosition(event.GetX());
    Effect* selectedEffect = GetEffectAtRowAndTime(row, time, effectIndex, selectionType, event.GetY());
    bool wasSelectedForGroupDrag = (selectedEffect != nullptr &&
                                    selectedEffect->GetSelected() != EFFECT_NOT_SELECTED &&
                                    selectionType == HitLocation::CENTER &&
                                    mResizingMode == EFFECT_RESIZE_MOVE &&
                                    MultipleEffectsSelected() &&
                                    !(event.ShiftDown() || event.ControlDown()));
    if (selectedEffect != nullptr) {
        spdlog::debug("EffectsGrid::mouseDown effect selected {}.", (const char*)selectedEffect->GetEffectName().c_str());
        switch (selectionType) {
        case HitLocation::NONE:
            break;
        case HitLocation::LEFT_EDGE:
        case HitLocation::LEFT_EDGE_DISCONNECT:
        case HitLocation::FADE_IN_HANDLE:
            selectedTimeMS = selectedEffect->GetStartTimeMS();
            break;
        case HitLocation::LEFT:
        case HitLocation::CENTER:
        case HitLocation::RIGHT:
            if (mResizingMode == EFFECT_RESIZE_MOVE) {
                int spos = GetClippedPositionFromTimeMS(selectedEffect->GetStartTimeMS());
                int epos = GetClippedPositionFromTimeMS(selectedEffect->GetEndTimeMS());
                int selected_pos = spos + (epos - spos) / 2;
                selectedTimeMS = mTimeline->GetAbsoluteTimeMSfromPosition(selected_pos);
            }
            break;
        case HitLocation::RIGHT_EDGE:
        case HitLocation::RIGHT_EDGE_DISCONNECT:
        case HitLocation::FADE_OUT_HANDLE:
            selectedTimeMS = selectedEffect->GetEndTimeMS();
            break;
        }

        if (!(event.ShiftDown() || event.ControlDown() || event.AltDown())) {
            if (!wasSelectedForGroupDrag) {
                mSequenceElements->UnSelectAllEffects();
                if ((selectionType != HitLocation::CENTER) || ((selectionType == HitLocation::CENTER) && (mResizingMode == EFFECT_RESIZE_MOVE))) {
                    selectedEffect->SetSelected(MapHitLocationToEffectSelection(selectionType));
                }
            }
        }
        if (event.ControlDown()) {
            if (selectionType != HitLocation::NONE) {
                if (selectedEffect->GetSelected() == EFFECT_NOT_SELECTED) {
                    selectedEffect->SetSelected(MapHitLocationToEffectSelection(selectionType));
                } else {
                    selectedEffect->SetSelected(EFFECT_NOT_SELECTED);
                    selectedEffect = nullptr;
                    mSelectedEffect = nullptr;
                    mSelectedRow = -1;
                }
            }
        }

        if (mSequenceElements->GetSelectedTimingRow() >= 0) {
            switch (selectionType) {
            case HitLocation::NONE:
            case HitLocation::LEFT:
            case HitLocation::RIGHT:
                selectedEffect = nullptr;
                break;
            default:
                break;
            }
        }

        mEffectLayer = selectedEffect != nullptr ? mSequenceElements->GetVisibleEffectLayer(row) : nullptr;
        Element* element = mEffectLayer != nullptr ? mEffectLayer->GetParentElement() : nullptr;
        if (element != nullptr) {
            if (element->GetType() != ElementType::ELEMENT_TYPE_TIMING) {
                if (selectedEffect != mSelectedEffect) {
                    mSelectedEffect = selectedEffect;
                    RaiseSelectedEffectChanged(mSelectedEffect, false);
                }
                RaisePlayModelEffect(element, mSelectedEffect, false);
                RaiseSelectedRowChanged(element);
            } else {
                mSelectedEffect = selectedEffect;
            }
        }
    }

    if (!mMouseOperationsCancelled) {
        Row_Information_Struct* anchorRI = mSequenceElements->GetVisibleRowInformation(row);
        bool isTimingDrag = (anchorRI != nullptr && anchorRI->element->GetType() == ElementType::ELEMENT_TYPE_TIMING);
        if (!isTimingDrag && mResizingMode == EFFECT_RESIZE_MOVE && selectedEffect != nullptr) {
            // Ghost drag-to-move/copy: non-destructive drag with dim originals and ghost at target
            if (selectedEffect->GetSelected() == EFFECT_NOT_SELECTED)
                selectedEffect->SetSelected(EFFECT_SELECTED);
            mEffectMoveDragging = true;
            mEffectMoveDragThresholdExceeded = false;
            mEffectMoveDragGroup = wasSelectedForGroupDrag;
            mEffectMoveDragStartX = event.GetX();
            mEffectMoveDragStartY = event.GetY();
            mEffectMoveAnchorRow = row;
            mEffectMoveClickOffsetMS = selectedTimeMS - selectedEffect->GetStartTimeMS();
            mEffectMoveAnchorEffect = selectedEffect;
            mEffectMoveTargetRow = row;
            mEffectMoveTargetDeltaMS = 0;
            mEffectMoveHasCollision = false;
            mEffectMoveSnapshots.clear();
            // A model can also have a row in an expanded group. Its effects move once, from the row that was clicked.
            EffectLayer* clickedLayer = mSequenceElements->GetVisibleEffectLayer(row);
            std::set<EffectLayer*> layers;
            for (int vrow = 0; vrow < (int)mSequenceElements->GetVisibleRowInformationSize(); vrow++) {
                Row_Information_Struct* ri = mSequenceElements->GetVisibleRowInformation(vrow);
                if (ri->element->GetType() == ElementType::ELEMENT_TYPE_TIMING) continue;
                EffectLayer* el = mSequenceElements->GetVisibleEffectLayer(vrow);
                if (el == nullptr || (el == clickedLayer && vrow != row) || !layers.insert(el).second) continue;
                for (int i = 0; i < el->GetEffectCount(); i++) {
                    Effect* e = el->GetEffect(i);
                    if (e->GetSelected() != EFFECT_NOT_SELECTED && !e->IsLocked()) {
                        mEffectMoveSnapshots.push_back({e, el, e->GetStartTimeMS(), e->GetEndTimeMS(), vrow});
                    }
                }
            }
            mEffectLayer = mSequenceElements->GetVisibleEffectLayer(row);
            mResizeEffectIndex = effectIndex;
            if (!HasCapture()) CaptureMouse();
        } else if (mResizingMode != EFFECT_RESIZE_NO) {
            if (selectedEffect != nullptr) {
                BeginLivePreview();
                mStartFadeInSec = selectedEffect->GetSettings().GetDouble("T_TEXTCTRL_Fadein");
                mStartFadeOutSec = selectedEffect->GetSettings().GetDouble("T_TEXTCTRL_Fadeout");
                mResizing = true;
                mDragThresholdExceeded = false;
                mResizeEffectIndex = effectIndex;
                mDragEndX = event.GetX();
                mDragEndY = event.GetY();
                if (!HasCapture()) CaptureMouse();
            }
        } else {
            if (!mDragging) {
                if (!event.ShiftDown() || (mDragStartX == -1)) {
                    mDragStartX = event.GetX();
                    mDragStartTimeMS = mTimeline->GetRawTimeMSfromPosition(event.GetX());
                    mDragStartY = event.GetY();
                    mDragStartRow = mSequenceElements->GetFirstVisibleModelRow();
                    if (selectedEffect == nullptr) {
                        UnselectEffect();
                        mSelectedEffect = nullptr;
                        mSelectedRow = -1;
                    }
                }
                mDragging = true;
                mDragThresholdExceeded = false;
                mDragEndX = event.GetX();
                mDragEndY = event.GetY();
                if (event.ShiftDown()) {
                    mDragAddToSelection = false;
                    mAdditiveDragBaseSelection.clear();
                    UpdateSelectionRectangle();
                } else if (event.ControlDown()) {
                    mDragAddToSelection = true;
                    mAdditiveDragBaseSelection.clear();
                    for (int row = 0; row < mSequenceElements->GetAllRowInformationSize(); row++) {
                        EffectLayer* el = mSequenceElements->GetEffectLayer(mSequenceElements->GetAllRowInformation(row));
                        if (el == nullptr) continue;
                        for (int i = 0; i < el->GetEffectCount(); i++) {
                            Effect* e = el->GetEffect(i);
                            int selection = e->GetSelected();
                            if (selection != EFFECT_NOT_SELECTED)
                                mAdditiveDragBaseSelection.emplace_back(e, selection);
                        }
                    }
                    mAdditiveDragBaseChangeCount = mSequenceElements->GetChangeCount() + mSequenceElements->GetMasterViewChangeCount();
                    EstablishSelectionRectangle();
                } else {
                    mDragAddToSelection = false;
                    mAdditiveDragBaseSelection.clear();
                    EstablishSelectionRectangle();
                }
                if (!HasCapture()) CaptureMouse();
            }
        }
    }
    Draw();
    UpdateZoomPosition(selectedTimeMS);
}

Effect* EffectsGrid::GetSelectedEffect() const {
    // Edits outside the grid (import erase, layer removal, undo) can delete the
    // selected effect without clearing the selection. Check by pointer only when
    // the sequence has changed, so a freed effect is never dereferenced.
    // Both counters only grow; deleting a whole element bumps only the master-view one.
    const unsigned int changeCount = mSequenceElements == nullptr ? 0 : mSequenceElements->GetChangeCount() + mSequenceElements->GetMasterViewChangeCount();
    if (mSelectedEffect != nullptr && mSequenceElements != nullptr && mSelectedEffectCheckedChangeCount != changeCount) {
        EffectsGrid* self = const_cast<EffectsGrid*>(this);
        self->mSelectedEffectCheckedChangeCount = changeCount;
        if (!mSequenceElements->IsValidEffect(mSelectedEffect)) {
            self->mSelectedEffect = nullptr;
            self->mSelectedRow = -1;
        }
    }
    return mSelectedEffect;
}

bool EffectsGrid::AreAllSelectedEffectsOnTheSameElement() const {
    Element* selected = nullptr;

    for (int row = 0; row < mSequenceElements->GetAllRowInformationSize(); row++) {
        EffectLayer* el = mSequenceElements->GetEffectLayer(mSequenceElements->GetAllRowInformation(row));
        if (el->GetSelectedEffectCount() > 0) {
            if (selected == nullptr) {
                selected = el->GetParentElement();
            } else {
                if (selected != el->GetParentElement()) {
                    return false;
                }
            }
        }
    }

    return true;
}

int EffectsGrid::GetSelectedEffectCount(const std::string& effectName) const {
    int count = 0;
    if (mSequenceElements == nullptr) {
        return 0;
    }
    for (int row = 0; row < mSequenceElements->GetAllRowInformationSize(); row++) {
        EffectLayer* el = mSequenceElements->GetEffectLayer(mSequenceElements->GetAllRowInformation(row));
        count += el->GetSelectedEffectCount(effectName);
    }

    return count;
}

void EffectsGrid::ApplyEffectSettingToSelected(const std::string& effectName, const std::string id, const std::string value, ValueCurve* vc, const std::string& vcid) {
    Element* lastModel = nullptr;
    RangeAccumulator rangeAccumulator;

    ScopedCommandBatch batch(mSequenceElements->GetCommandExecutor(), "Bulk Edit");
    for (int row = 0; row < mSequenceElements->GetRowInformationSize(); row++) {
        Row_Information_Struct* ri = mSequenceElements->GetRowInformationFromRow(row);

        if (ri->element != lastModel && lastModel != nullptr && rangeAccumulator.size() > 0) {
            // send render events for all the ranges that changed
            // 1000 means if there is less than a second gap between ranges then we will just merge them
            // rangeAccumulator.Consolidate(1000);
            // for (auto it = rangeAccumulator.begin(); it != rangeAccumulator.end(); ++it)
            //{
            //    sendRenderEvent(lastModel->GetModelName(), it->first, it->second);
            //}

            // just send one render event for the whole model range
            // if there are big gaps this massively over-renders compared to the commented out code above
            rangeAccumulator.Consolidate(); // still need to consolidate before we access it
            sendRenderEvent(lastModel->GetModelName(), rangeAccumulator.front().first, rangeAccumulator.back().second);

            rangeAccumulator.clear();
        }
        lastModel = ri->element;

        if (ri->element->GetType() == ElementType::ELEMENT_TYPE_TIMING) {
            // skip timing rows
        } else {
            mSequenceElements->GetEffectLayer(row)->ApplyEffectSettingToSelected(this, mSequenceElements->get_undo_mgr(), effectName, id, value, vc, vcid, xlights->GetEffectManager(), rangeAccumulator);
        }
    }

    if (lastModel != nullptr && rangeAccumulator.size() > 0) {
        // send render events for all the ranges that changed
        // 1000 means if there is less than a second gap between ranges then we will just merge them
        // rangeAccumulator.Consolidate(1000);
        // for (auto it = rangeAccumulator.begin(); it != rangeAccumulator.end(); ++it)
        //{
        //    sendRenderEvent(lastModel->GetModelName(), it->first, it->second);
        //}

        // just send one render event for the whole model range
        // if there are big gaps this massively over-renders compared to the commented out code above
        rangeAccumulator.Consolidate(); // still need to consolidate before we access it
        sendRenderEvent(lastModel->GetModelName(), rangeAccumulator.front().first, rangeAccumulator.back().second);

        rangeAccumulator.clear();
    }
}

void EffectsGrid::ApplyCallbackToSelected(const std::string& effectName, const std::function<bool(Effect*)>& mutator) {
    Element* lastModel = nullptr;
    RangeAccumulator rangeAccumulator;

    ScopedCommandBatch batch(mSequenceElements->GetCommandExecutor(), "Bulk Edit");
    for (int row = 0; row < mSequenceElements->GetRowInformationSize(); row++) {
        Row_Information_Struct* ri = mSequenceElements->GetRowInformationFromRow(row);

        if (ri->element != lastModel && lastModel != nullptr && rangeAccumulator.size() > 0) {
            rangeAccumulator.Consolidate();
            sendRenderEvent(lastModel->GetModelName(), rangeAccumulator.front().first, rangeAccumulator.back().second);

            rangeAccumulator.clear();
        }
        lastModel = ri->element;

        if (ri->element->GetType() == ElementType::ELEMENT_TYPE_TIMING) {
            // skip timing rows
        } else {
            mSequenceElements->GetEffectLayer(row)->ApplyCallbackToSelected(this, mSequenceElements->get_undo_mgr(), effectName, mutator, xlights->GetEffectManager(), rangeAccumulator);
        }
    }

    if (lastModel != nullptr && rangeAccumulator.size() > 0) {
        rangeAccumulator.Consolidate();
        sendRenderEvent(lastModel->GetModelName(), rangeAccumulator.front().first, rangeAccumulator.back().second);

        rangeAccumulator.clear();
    }
}

void EffectsGrid::ApplyButtonPressToSelected(const std::string& effectName, const std::string id) {
    Element* lastModel = nullptr;
    RangeAccumulator rangeAccumulator;

    ScopedCommandBatch batch(mSequenceElements->GetCommandExecutor(), "Bulk Edit");
    for (int row = 0; row < mSequenceElements->GetRowInformationSize(); row++) {
        Row_Information_Struct* ri = mSequenceElements->GetRowInformationFromRow(row);

        if (ri->element != lastModel && lastModel != nullptr && rangeAccumulator.size() > 0) {
            // send render events for all the ranges that changed
            // 1000 means if there is less than a second gap between ranges then we will just merge them
            // rangeAccumulator.Consolidate(1000);
            // for (auto it = rangeAccumulator.begin(); it != rangeAccumulator.end(); ++it)
            //{
            //    sendRenderEvent(lastModel->GetModelName(), it->first, it->second);
            //}

            // just send one render event for the whole model range
            // if there are big gaps this massively over-renders compared to the commented out code above
            rangeAccumulator.Consolidate(); // still need to consolidate before we access it
            sendRenderEvent(lastModel->GetModelName(), rangeAccumulator.front().first, rangeAccumulator.back().second);

            rangeAccumulator.clear();
        }
        lastModel = ri->element;

        if (ri->element->GetType() == ElementType::ELEMENT_TYPE_TIMING) {
            // skip timing rows
        } else {
            mSequenceElements->GetEffectLayer(row)->ApplyButtonPressToSelected(this, mSequenceElements->get_undo_mgr(), effectName, id, xlights->GetEffectManager(), rangeAccumulator);
        }
    }

    if (lastModel != nullptr && rangeAccumulator.size() > 0) {
        // send render events for all the ranges that changed
        // 1000 means if there is less than a second gap between ranges then we will just merge them
        // rangeAccumulator.Consolidate(1000);
        // for (auto it = rangeAccumulator.begin(); it != rangeAccumulator.end(); ++it)
        //{
        //    sendRenderEvent(lastModel->GetModelName(), it->first, it->second);
        //}

        // just send one render event for the whole model range
        // if there are big gaps this massively over-renders compared to the commented out code above
        rangeAccumulator.Consolidate(); // still need to consolidate before we access it
        sendRenderEvent(lastModel->GetModelName(), rangeAccumulator.front().first, rangeAccumulator.back().second);

        rangeAccumulator.clear();
    }
}

void EffectsGrid::RemapSelectedDMXEffectValues(const std::vector<std::tuple<int, int, float, int, std::string>>& dmxmappings) {
    Element* lastModel = nullptr;
    RangeAccumulator rangeAccumulator;

    ScopedCommandBatch batch(mSequenceElements->GetCommandExecutor(), "Remap DMX Values");
    for (int row = 0; row < mSequenceElements->GetRowInformationSize(); row++) {
        Row_Information_Struct* ri = mSequenceElements->GetRowInformationFromRow(row);

        if (ri->element != lastModel && lastModel != nullptr && rangeAccumulator.size() > 0) {
            // send render events for all the ranges that changed
            // 1000 means if there is less than a second gap between ranges then we will just merge them
            // rangeAccumulator.Consolidate(1000);
            // for (auto it = rangeAccumulator.begin(); it != rangeAccumulator.end(); ++it)
            //{
            //    sendRenderEvent(lastModel->GetModelName(), it->first, it->second);
            //}

            // just send one render event for the whole model range
            // if there are big gaps this massively over-renders compared to the commented out code above
            rangeAccumulator.Consolidate(); // still need to consolidate before we access it
            sendRenderEvent(lastModel->GetModelName(), rangeAccumulator.front().first, rangeAccumulator.back().second);

            rangeAccumulator.clear();
        }
        lastModel = ri->element;

        if (ri->element->GetType() == ElementType::ELEMENT_TYPE_TIMING) {
            // skip timing rows
        } else {
            mSequenceElements->GetEffectLayer(row)->RemapSelectedDMXEffectValues(this, mSequenceElements->get_undo_mgr(), dmxmappings, xlights->GetEffectManager(), rangeAccumulator);
        }
    }

    if (lastModel != nullptr && rangeAccumulator.size() > 0) {
        // send render events for all the ranges that changed
        // 1000 means if there is less than a second gap between ranges then we will just merge them
        // rangeAccumulator.Consolidate(1000);
        // for (auto it = rangeAccumulator.begin(); it != rangeAccumulator.end(); ++it)
        //{
        //    sendRenderEvent(lastModel->GetModelName(), it->first, it->second);
        //}

        // just send one render event for the whole model range
        // if there are big gaps this massively over-renders compared to the commented out code above
        rangeAccumulator.Consolidate(); // still need to consolidate before we access it
        sendRenderEvent(lastModel->GetModelName(), rangeAccumulator.front().first, rangeAccumulator.back().second);

        rangeAccumulator.clear();
    }
}

void EffectsGrid::ConvertSelectedEffectsTo(const std::string& effectName) {
    Element* lastModel = nullptr;
    RangeAccumulator rangeAccumulator;
    const int newEffIdx = xlights->GetEffectManager().GetEffectIndex(effectName);

    // Capture defaults from the active effect UI once and apply to converted effects.
    std::string palette;
    std::string effectText = xlights->GetEffectTextFromWindows(palette);
    SettingsMap defaultEffectSettings;
    auto es = Split(effectText, ',');
    for (const auto& it : es) {
        if (StartsWith(it, "E_")) {
            auto sv = Split(it, '=');
            if (sv.size() == 2) {
                defaultEffectSettings[sv[0]] = sv[1];
            }
        }
    }

    ScopedCommandBatch batch(mSequenceElements->GetCommandExecutor(), "Convert Effects");
    for (int row = 0; row < mSequenceElements->GetRowInformationSize(); row++) {
        Row_Information_Struct* ri = mSequenceElements->GetRowInformationFromRow(row);

        if (ri->element != lastModel && lastModel != nullptr && rangeAccumulator.size() > 0) {
            // send render events for all the ranges that changed
            // 1000 means if there is less than a second gap between ranges then we will just merge them
            // rangeAccumulator.Consolidate(1000);
            // for (auto it = rangeAccumulator.begin(); it != rangeAccumulator.end(); ++it)
            //{
            //    sendRenderEvent(lastModel->GetModelName(), it->first, it->second);
            //}

            // just send one render event for the whole model range
            // if there are big gaps this massively over-renders compared to the commented out code above
            rangeAccumulator.Consolidate(); // still need to consolidate before we access it
            sendRenderEvent(lastModel->GetModelName(), rangeAccumulator.front().first, rangeAccumulator.back().second);

            rangeAccumulator.clear();
        }
        lastModel = ri->element;

        if (ri->element->GetType() == ElementType::ELEMENT_TYPE_TIMING) {
            // skip timing rows
        } else {
            EffectLayer* layer = mSequenceElements->GetEffectLayer(row);
            for (int i = 0; i < layer->GetEffectCount(); i++) {
                Effect* effect = layer->GetEffect(i);
                if ((effect->GetSelected() == EFFECT_LT_SELECTED) ||
                    (effect->GetSelected() == EFFECT_RT_SELECTED) ||
                    (effect->GetSelected() == EFFECT_SELECTED)) {
                    if (newEffIdx != effect->GetEffectIndex()) {
                        mSequenceElements->GetCommandExecutor().EditEffect(effect, [&](Effect& e) {
                            e.SetEffectIndex(newEffIdx);

                            SettingsMap newSettings;
                            for (const auto& it : e.GetSettings()) {
                                if (!StartsWith(it.first, "E_")) {
                                    newSettings[it.first] = it.second;
                                }
                            }
                            e.GetSettings() = newSettings;

                            for (const auto& it : defaultEffectSettings) {
                                e.GetSettings()[it.first] = it.second;
                            }
                        });
                    }

                    rangeAccumulator.Add(effect->GetStartTimeMS(), effect->GetEndTimeMS());
                }
            }
        }
    }

    if (lastModel != nullptr && rangeAccumulator.size() > 0) {
        // send render events for all the ranges that changed
        // 1000 means if there is less than a second gap between ranges then we will just merge them
        // rangeAccumulator.Consolidate(1000);
        // for (auto it = rangeAccumulator.begin(); it != rangeAccumulator.end(); ++it)
        //{
        //    sendRenderEvent(lastModel->GetModelName(), it->first, it->second);
        //}

        // just send one render event for the whole model range
        // if there are big gaps this massively over-renders compared to the commented out code above
        rangeAccumulator.Consolidate(); // still need to consolidate before we access it
        sendRenderEvent(lastModel->GetModelName(), rangeAccumulator.front().first, rangeAccumulator.back().second);

        rangeAccumulator.clear();
    }
}

Effect* EffectsGrid::ACDraw(ACTYPE type, ACSTYLE style, ACMODE mode, int intensity, int a, int b, int startMS, int endMS, int startRow, int endRow) {
    
    Effect* res = nullptr;
    bool first = false; // true; - if i change this back to true then first drawn effects will be selected

    if (type != ACTYPE::OFF && mode == ACMODE::MODENIL) {
        res = ACDraw(ACTYPE::OFF, style, mode, intensity, a, b, startMS, endMS, startRow, endRow);
    }

    for (int r = startRow; r <= endRow; ++r) {
        EffectLayer* el = mSequenceElements->GetEffectLayer(r);
        if (el == nullptr) {
            spdlog::critical("AAA GetEffectLayer {} about to crash ... so continuing", r);
            continue;
        }
        Element* e = el->GetParentElement();
        if (e == nullptr)
            spdlog::critical("BBB GetParentElement about to crash");

        if (e->GetType() != ElementType::ELEMENT_TYPE_TIMING) {
            switch (type) {
            case ACTYPE::OFF:
                // I can ignore mode ...
                // ... if it is already off then it wont do anything.
                // ... if it is on then this will already delete it
                for (auto i = 0; i < el->GetEffectCount(); ++i) {
                    Effect* eff = el->GetEffect(i);
                    if (eff == nullptr)
                        spdlog::critical("CCC GetEffect about to crash {}", i);

                    if (eff->GetStartTimeMS() >= endMS || eff->GetEndTimeMS() <= startMS) {
                        // can ignore these
                    } else if (eff->GetStartTimeMS() < startMS && eff->GetEndTimeMS() > endMS) {
                        if (!eff->IsLocked()) {
                            SettingsMap settings = eff->GetSettings();

                            int start = eff->GetStartTimeMS();
                            int end = eff->GetEndTimeMS();
                            TruncateEffect(el, eff, start, startMS);
                            Effect* ef = DuplicateAndTruncateEffect(el, settings, eff->GetPaletteAsString(), eff->GetEffectName(), start, end, endMS, end);
                            if (res == nullptr)
                                res = ef;
                        }
                    } else if (eff->GetStartTimeMS() < startMS) {
                        if (!eff->IsLocked()) {
                            // need to truncate it
                            TruncateEffect(el, eff, eff->GetStartTimeMS(), startMS);
                        }
                    } else if (eff->GetEndTimeMS() > endMS) {
                        if (!eff->IsLocked()) {
                            TruncateEffect(el, eff, endMS, eff->GetEndTimeMS());
                        }
                    } else if (!eff->IsLocked()) {
                        mSequenceElements->GetCommandExecutor().DeleteEffect(eff);
                        if (eff == mSelectedEffect) {
                            UnselectEffect();
                            mSelectedEffect = nullptr;
                        }
                        --i;
                    }
                }
                sendRenderEvent(el->GetParentElement()->GetModelName(), startMS, endMS);

                break;
            case ACTYPE::ON:
            case ACTYPE::SHIMMER:
            case ACTYPE::TWINKLE: {
                if (mode == ACMODE::FOREGROUND) {
                    for (auto i = 0; i < el->GetEffectCount(); ++i) {
                        Effect* eff = el->GetEffect(i);
                        if (eff == nullptr)
                            spdlog::critical("DDD GetEffect about to crash {}", i);

                        if (eff->GetStartTimeMS() < endMS && eff->GetEndTimeMS() > startMS) {
                            int start = std::max(eff->GetStartTimeMS(), startMS);
                            int end = std::min(eff->GetEndTimeMS(), endMS);

                            // remove the effect we are about to replace
                            if (!eff->IsLocked()) {
                                mSequenceElements->GetCommandExecutor().DeleteEffect(eff);
                            }
                            if (eff == mSelectedEffect) {
                                UnselectEffect();
                                mSelectedEffect = nullptr;
                            }

                            if (style == ACSTYLE::RAMPUPDOWN) {
                                Effect* ef = CreatePartialACEffect(el, type, startMS, endMS, start, end, a, b, a, first);
                                if (res == nullptr)
                                    res = ef;
                            } else if (style == ACSTYLE::INTENSITY) {
                                Effect* ef = CreatePartialACEffect(el, type, startMS, endMS, start, end, intensity, -1, intensity, first);
                                if (res == nullptr)
                                    res = ef;
                            } else if (style == ACSTYLE::RAMPUP) {
                                Effect* ef = CreatePartialACEffect(el, type, startMS, endMS, start, end, a, -1, b, first);
                                if (res == nullptr)
                                    res = ef;
                            } else if (style == ACSTYLE::RAMPDOWN) {
                                Effect* ef = CreatePartialACEffect(el, type, startMS, endMS, start, end, a, -1, b, first);
                                if (res == nullptr)
                                    res = ef;
                            }
                        }
                    }
                } else if (mode == ACMODE::BACKGROUND) {
                    int start = -1;
                    int end = -1;
                    for (auto i = 0; i < el->GetEffectCount(); ++i) {
                        Effect* eff = el->GetEffect(i);
                        if (eff == nullptr)
                            spdlog::critical("EEE GetEffect about to crash {}", i);

                        if (eff->GetStartTimeMS() < end) {
                            // this is an effect we just added
                        } else if (eff->GetStartTimeMS() <= startMS && eff->GetEndTimeMS() < endMS) {
                            start = 1; // anything but -1
                            end = eff->GetEndTimeMS();
                        } else if (eff->GetStartTimeMS() > startMS && eff->GetStartTimeMS() <= endMS && start == -1) {
                            start = startMS;
                            end = eff->GetEndTimeMS();
                            if (style == ACSTYLE::RAMPUPDOWN) {
                                Effect* ef = CreatePartialACEffect(el, type, startMS, endMS, start, eff->GetStartTimeMS(), a, b, a, first);
                                if (res == nullptr)
                                    res = ef;
                            } else if (style == ACSTYLE::INTENSITY) {
                                Effect* ef = CreatePartialACEffect(el, type, startMS, endMS, start, eff->GetStartTimeMS(), intensity, -1, intensity, first);
                                if (res == nullptr)
                                    res = ef;
                            } else if (style == ACSTYLE::RAMPUP) {
                                Effect* ef = CreatePartialACEffect(el, type, startMS, endMS, start, eff->GetStartTimeMS(), a, -1, b, first);
                                if (res == nullptr)
                                    res = ef;
                            } else if (style == ACSTYLE::RAMPDOWN) {
                                Effect* ef = CreatePartialACEffect(el, type, startMS, endMS, start, eff->GetStartTimeMS(), a, -1, b, first);
                                if (res == nullptr)
                                    res = ef;
                            }
                        } else if (eff->GetStartTimeMS() > startMS && eff->GetStartTimeMS() <= endMS) {
                            start = end;
                            if (eff->GetStartTimeMS() == end) {
                                // no gap
                            } else {
                                if (style == ACSTYLE::RAMPUPDOWN) {
                                    Effect* ef = CreatePartialACEffect(el, type, startMS, endMS, start, eff->GetStartTimeMS(), a, b, a, first);
                                    if (res == nullptr)
                                        res = ef;
                                } else if (style == ACSTYLE::INTENSITY) {
                                    Effect* ef = CreatePartialACEffect(el, type, startMS, endMS, start, eff->GetStartTimeMS(), intensity, -1, intensity, first);
                                    if (res == nullptr)
                                        res = ef;
                                } else if (style == ACSTYLE::RAMPUP) {
                                    Effect* ef = CreatePartialACEffect(el, type, startMS, endMS, start, eff->GetStartTimeMS(), a, -1, b, first);
                                    if (res == nullptr)
                                        res = ef;
                                } else if (style == ACSTYLE::RAMPDOWN) {
                                    Effect* ef = CreatePartialACEffect(el, type, startMS, endMS, start, eff->GetStartTimeMS(), a, -1, b, first);
                                    if (res == nullptr)
                                        res = ef;
                                }
                            }
                            end = eff->GetEndTimeMS();
                        } else if (eff->GetStartTimeMS() >= endMS && end != -1) {
                            start = end;
                            if (style == ACSTYLE::RAMPUPDOWN) {
                                Effect* ef = CreatePartialACEffect(el, type, startMS, endMS, start, endMS, a, b, a, first);
                                if (res == nullptr)
                                    res = ef;
                            } else if (style == ACSTYLE::INTENSITY) {
                                Effect* ef = CreatePartialACEffect(el, type, startMS, endMS, start, endMS, intensity, -1, intensity, first);
                                if (res == nullptr)
                                    res = ef;
                            } else if (style == ACSTYLE::RAMPUP) {
                                Effect* ef = CreatePartialACEffect(el, type, startMS, endMS, start, endMS, a, -1, b, first);
                                if (res == nullptr)
                                    res = ef;
                            } else if (style == ACSTYLE::RAMPDOWN) {
                                Effect* ef = CreatePartialACEffect(el, type, startMS, endMS, start, endMS, a, -1, b, first);
                                if (res == nullptr)
                                    res = ef;
                            }
                            end = -1;
                        }
                    }

                    if (end == -1 && start == -1) {
                        if (style == ACSTYLE::RAMPUPDOWN) {
                            Effect* ef = CreatePartialACEffect(el, type, startMS, endMS, startMS, endMS, a, b, a, first);
                            if (res == nullptr)
                                res = ef;
                        } else if (style == ACSTYLE::INTENSITY) {
                            Effect* ef = CreatePartialACEffect(el, type, startMS, endMS, startMS, endMS, intensity, -1, intensity, first);
                            if (res == nullptr)
                                res = ef;
                        } else if (style == ACSTYLE::RAMPUP) {
                            Effect* ef = CreatePartialACEffect(el, type, startMS, endMS, startMS, endMS, a, -1, b, first);
                            if (res == nullptr)
                                res = ef;
                        } else if (style == ACSTYLE::RAMPDOWN) {
                            Effect* ef = CreatePartialACEffect(el, type, startMS, endMS, startMS, endMS, a, -1, b, first);
                            if (res == nullptr)
                                res = ef;
                        }
                    } else if (end != -1) {
                        start = end;
                        if (style == ACSTYLE::RAMPUPDOWN) {
                            Effect* ef = CreatePartialACEffect(el, type, startMS, endMS, start, endMS, a, b, a, first);
                            if (res == nullptr)
                                res = ef;
                        } else if (style == ACSTYLE::INTENSITY) {
                            Effect* ef = CreatePartialACEffect(el, type, startMS, endMS, start, endMS, intensity, -1, intensity, first);
                            if (res == nullptr)
                                res = ef;
                        } else if (style == ACSTYLE::RAMPUP) {
                            Effect* ef = CreatePartialACEffect(el, type, startMS, endMS, start, endMS, a, -1, b, first);
                            if (res == nullptr)
                                res = ef;
                        } else if (style == ACSTYLE::RAMPDOWN) {
                            Effect* ef = CreatePartialACEffect(el, type, startMS, endMS, start, endMS, a, -1, b, first);
                            if (res == nullptr)
                                res = ef;
                        }
                    }
                } else {
                    if (style == ACSTYLE::RAMPUPDOWN) {
                        Effect* ef = CreateACEffect(el, type, startMS, endMS, a, b, a, first);
                        if (res == nullptr)
                            res = ef;
                    } else if (style == ACSTYLE::INTENSITY) {
                        Effect* ef = CreateACEffect(el, type, startMS, endMS, intensity, -1, intensity, first);
                        if (res == nullptr)
                            res = ef;
                    } else if (style == ACSTYLE::RAMPUP) {
                        Effect* ef = CreateACEffect(el, type, startMS, endMS, a, -1, b, first);
                        if (res == nullptr)
                            res = ef;
                    } else if (style == ACSTYLE::RAMPDOWN) {
                        Effect* ef = CreateACEffect(el, type, startMS, endMS, a, -1, b, first);
                        if (res == nullptr)
                            res = ef;
                    }
                }
                sendRenderEvent(el->GetParentElement()->GetModelName(), startMS, endMS);
            } break;
            case ACTYPE::SELECT:
            case ACTYPE::NILTYPEOVERRIDE:
                break;
            }

            first = false;
        }
    }

    return res;
}

void EffectsGrid::ACCascade(int startMS, int endMS, int startCol, int endCol, int startRow, int endRow) {
    EffectLayer* el = mSequenceElements->GetEffectLayer(startRow);
    if (el == nullptr)
        return;
    Element* e = el->GetParentElement();

    int inc = 1;
    if (startRow > endRow)
        inc = -1;

    if (e->GetType() == ElementType::ELEMENT_TYPE_TIMING)
        return;

    // exclude timing from end rows
    EffectLayer* eler = mSequenceElements->GetEffectLayer(endRow);
    if (eler == nullptr)
        return;
    Element* eer = eler->GetParentElement();
    while (eer->GetType() == ElementType::ELEMENT_TYPE_TIMING) {
        endRow -= inc;

        if (startRow == endRow)
            return;

        eler = mSequenceElements->GetEffectLayer(endRow);
        if (eler == nullptr)
            return;
        eer = eler->GetParentElement();
    }

    int extraLayers = 0;
    std::list<EffectLayer*> uniqueLayers;
    for (int i = std::min(startRow, endRow); i <= std::max(startRow, endRow); i++) {
        if (i != startRow) {
            EffectLayer* elTarget = mSequenceElements->GetEffectLayer(i);
            if (std::find(uniqueLayers.begin(), uniqueLayers.end(), elTarget) == uniqueLayers.end() && elTarget != el) {
                uniqueLayers.push_back(elTarget);
            } else {
                ++extraLayers;
            }
        }
    }

    int actualStart = -1;
    int actualEnd = -1;

    for (auto i = 0; i < el->GetEffectCount(); ++i) {
        Effect* eff = el->GetEffect(i);

        if (eff->GetStartTimeMS() <= startMS && eff->GetEndTimeMS() > startMS) {
            actualStart = startMS;
        } else if (eff->GetStartTimeMS() >= startMS && eff->GetStartTimeMS() < endMS && actualStart == -1) {
            actualStart = eff->GetStartTimeMS();
        }

        if (eff->GetStartTimeMS() < endMS && eff->GetEndTimeMS() >= endMS) {
            actualEnd = endMS;
        } else if (eff->GetEndTimeMS() >= startMS && eff->GetEndTimeMS() <= endMS && actualEnd < eff->GetEndTimeMS()) {
            actualEnd = eff->GetEndTimeMS();
        }
    }

    if ((actualStart == -1 && actualEnd == -1) || startRow == endRow)
        return;

    int spaceToCascade;
    int dirFactor = 1;
    if (startCol > endCol) {
        // cascade to left
        spaceToCascade = actualStart - startMS;
        dirFactor = -1;
    } else {
        // cascade right ... the default
        spaceToCascade = endMS - actualEnd;
    }

    int perRowOffsetMS = 0;
    if (startRow != endRow) {
        perRowOffsetMS = spaceToCascade / (abs(startRow - endRow) - extraLayers);
    }

    std::list<EffectLayer*> layerUsed;
    int seenExtraLayers = 0;
    if (spaceToCascade == 0) {
        // just do a copy
        for (int i = std::min(startRow, endRow); i <= std::max(startRow, endRow); i++) {
            if (i != startRow) {
                EffectLayer* elTarget = mSequenceElements->GetEffectLayer(i);
                Element* eTarget = elTarget->GetParentElement();

                if (eTarget->GetType() != ElementType::ELEMENT_TYPE_TIMING && el != elTarget) {
                    if (std::find(layerUsed.begin(), layerUsed.end(), elTarget) == layerUsed.end()) {
                        layerUsed.push_back(elTarget);
                        // erase everything in the target first
                        ACDraw(ACTYPE::OFF, ACSTYLE::INTENSITY, ACMODE::MODENIL, 0, 0, 0, startMS, endMS, i, i);

                        if (eTarget->GetType() != ElementType::ELEMENT_TYPE_TIMING) {
                            for (auto j = 0; j < el->GetEffectCount(); ++j) {
                                Effect* eff = el->GetEffect(j);

                                if (eff->GetStartTimeMS() < startMS && eff->GetEndTimeMS() > startMS) {
                                    // copy end
                                    DuplicateAndTruncateEffect(elTarget, eff->GetSettings(), eff->GetPaletteAsString(), eff->GetEffectName(), eff->GetStartTimeMS(), eff->GetEndTimeMS(), startMS, std::min(endMS, eff->GetEndTimeMS()));
                                } else if (eff->GetStartTimeMS() >= startMS && eff->GetStartTimeMS() < endMS && eff->GetEndTimeMS() > endMS) {
                                    // copy start
                                    DuplicateAndTruncateEffect(elTarget, eff->GetSettings(), eff->GetPaletteAsString(), eff->GetEffectName(), eff->GetStartTimeMS(), eff->GetEndTimeMS(), eff->GetStartTimeMS(), endMS);
                                } else if (eff->GetStartTimeMS() <= startMS && eff->GetEndTimeMS() >= endMS) {
                                    DuplicateAndTruncateEffect(elTarget, eff->GetSettings(), eff->GetPaletteAsString(), eff->GetEffectName(), eff->GetStartTimeMS(), eff->GetEndTimeMS(), startMS, endMS);
                                } else if (eff->GetStartTimeMS() >= startMS && eff->GetEndTimeMS() <= endMS) {
                                    // copy whole
                                    auto& exec = mSequenceElements->GetCommandExecutor();
                                    Effect* effNew = exec.AddEffect(elTarget, eff->GetEffectName(), eff->GetSettingsAsString(), eff->GetPaletteAsString(), eff->GetStartTimeMS(), eff->GetEndTimeMS(), EFFECT_NOT_SELECTED, false);
                                    if (effNew != nullptr) {
                                        exec.SetEffectLocked(effNew, false, false);
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    } else {
        for (int r = startRow + inc; r != endRow + inc; r += inc) {
            int cascades = dirFactor * abs(r - startRow - seenExtraLayers);
            int cascadeMS = TimeLine::RoundToMultipleOfPeriod(cascades * perRowOffsetMS, mSequenceElements->GetFrequency());

            EffectLayer* elTarget = mSequenceElements->GetEffectLayer(r);
            Element* eTarget = elTarget->GetParentElement();

            if (eTarget->GetType() != ElementType::ELEMENT_TYPE_TIMING && el != elTarget) {
                if (std::find(layerUsed.begin(), layerUsed.end(), elTarget) == layerUsed.end()) {
                    layerUsed.push_back(elTarget);

                    // erase everything in the target first
                    ACDraw(ACTYPE::OFF, ACSTYLE::INTENSITY, ACMODE::MODENIL, 0, 0, 0, startMS, endMS, r, r);

                    for (auto j = 0; j < el->GetEffectCount(); ++j) {
                        Effect* eff = el->GetEffect(j);

                        if (eff->GetStartTimeMS() < startMS && eff->GetEndTimeMS() > startMS) {
                            // copy end
                            DuplicateAndTruncateEffect(elTarget, eff->GetSettings(), eff->GetPaletteAsString(), eff->GetEffectName(), eff->GetStartTimeMS(), eff->GetEndTimeMS(), startMS, eff->GetEndTimeMS(), cascadeMS);
                        } else if (eff->GetStartTimeMS() >= startMS && eff->GetStartTimeMS() < endMS && eff->GetEndTimeMS() > endMS) {
                            // copy start
                            DuplicateAndTruncateEffect(elTarget, eff->GetSettings(), eff->GetPaletteAsString(), eff->GetEffectName(), eff->GetStartTimeMS(), eff->GetEndTimeMS(), eff->GetStartTimeMS(), endMS, cascadeMS);
                        } else if (eff->GetStartTimeMS() >= startMS && eff->GetEndTimeMS() <= endMS) {
                            // copy whole
                            auto& exec = mSequenceElements->GetCommandExecutor();
                            Effect* effNew = exec.AddEffect(elTarget, eff->GetEffectName(), eff->GetSettingsAsString(), eff->GetPaletteAsString(), eff->GetStartTimeMS() + cascadeMS, eff->GetEndTimeMS() + cascadeMS, EFFECT_NOT_SELECTED, false);
                            if (effNew != nullptr) {
                                exec.SetEffectLocked(effNew, false, false);
                            }
                        }
                    }
                }
            }
        }
    }
}

int EffectsGrid::GetEffectBrightnessAt(std::string effName, SettingsMap settings, float pos, long startMS, long endMS) {
    if (effName == "On") {
        return (settings.GetInt("E_TEXTCTRL_Eff_On_End", 100) - settings.GetInt("E_TEXTCTRL_Eff_On_Start", 100)) * pos + settings.GetInt("E_TEXTCTRL_Eff_On_Start", 100);
    } else if (effName == "Twinkle") {
        if (wxString(settings.Get("C_VALUECURVE_Brightness", "")).Contains("Active=TRUE")) {
            ValueCurve vc(settings.Get("C_VALUECURVE_Brightness", ""));
            vc.SetLimits(0, 400);
            return vc.GetOutputValueAt(pos, startMS, endMS);
        } else {
            return settings.GetInt("C_SLIDER_Brightness", 100);
        }
    }

    return 100;
}

std::string EffectsGrid::TruncateEffectSettings(SettingsMap settings, std::string name, int originalStartMS, int originalEndMS, int startMS, int endMS) {
    int originalLength = originalEndMS - originalStartMS;
    double startPos = ((double)startMS - (double)originalStartMS) / (double)originalLength;
    double endPos = ((double)endMS - (double)originalStartMS) / (double)originalLength;

    if (name == "On") {
        int startBrightness = GetEffectBrightnessAt(name, settings, 0.0, startMS, endMS);
        int endBrightness = GetEffectBrightnessAt(name, settings, 1.0, startMS, endMS);

        if (startBrightness != endBrightness) {
            int newStartBrightness = (endBrightness - startBrightness) * startPos + startBrightness;
            int newEndBrightness = (endBrightness - startBrightness) * endPos + startBrightness;
            settings["E_TEXTCTRL_Eff_On_Start"] = std::to_string(newStartBrightness);
            settings["E_TEXTCTRL_Eff_On_End"] = std::to_string(newEndBrightness);
        }
    } else if (name == "Twinkle") {
        if (wxString(settings.Get("C_VALUECURVE_Brightness", "")).Contains("Active=TRUE")) {
            ValueCurve vc(settings.Get("C_VALUECURVE_Brightness", ""));
            vc.SetLimits(0, 400);

            TruncateBrightnessValueCurve(vc, startPos, endPos, startMS, endMS, originalLength);

            settings["C_VALUECURVE_Brightness"] = vc.Serialise();
        }
    }

    return settings.AsString();
}

Effect* EffectsGrid::DuplicateAndTruncateEffect(EffectLayer* el, SettingsMap settings, std::string palette, std::string name, int originalStartMS, int originalEndMS, int startMS, int endMS, int offsetMS) {
    Effect* res = nullptr;
    std::string ss = TruncateEffectSettings(settings, name, originalStartMS, originalEndMS, startMS, endMS);
    auto& exec = mSequenceElements->GetCommandExecutor();

    if (name == "On") {
        Effect* eff = exec.AddEffect(el, name, ss, palette, startMS + offsetMS, endMS + offsetMS, EFFECT_NOT_SELECTED, false);
        if (res == nullptr)
            res = eff;
        if (eff != nullptr) {
            exec.SetEffectLocked(eff, false, false);
        }
    } else if (name == "Twinkle") {
        Effect* eff = exec.AddEffect(el, name, ss, palette, startMS + offsetMS, endMS + offsetMS, EFFECT_NOT_SELECTED, false);
        if (res == nullptr)
            res = eff;
        if (eff != nullptr) {
            exec.SetEffectLocked(eff, false, false);
        }
    } else {
        Effect* eff = exec.AddEffect(el, name, settings.AsString(), palette, startMS + offsetMS, endMS + offsetMS, EFFECT_NOT_SELECTED, false);
        if (res == nullptr)
            res = eff;
        if (eff != nullptr) {
            exec.SetEffectLocked(eff, false, false);
        }
    }
    return res;
}

void EffectsGrid::TruncateBrightnessValueCurve(ValueCurve& vc, double startPos, double endPos, int startMS, int endMS, int originalLength) {
    if (vc.GetType() == "Ramp") {
        if (startPos != 0) {
            int newStartBrightness = vc.GetOutputValueAt(startPos, startMS, endMS);
            vc.SetParameter1(newStartBrightness / 4);
        }
        if (endPos != 1.0) {
            int newEndBrightness = vc.GetOutputValueAt(endPos, startMS, endMS);
            vc.SetParameter2(newEndBrightness / 4);
        }
    }
}

void EffectsGrid::TruncateEffect(EffectLayer* el, Effect* eff, int startMS, int endMS) {
    wxASSERT(!eff->IsLocked());

    int originalLength = eff->GetEndTimeMS() - eff->GetStartTimeMS();
    double startPos = ((double)startMS - (double)eff->GetStartTimeMS()) / (double)originalLength;
    double endPos = ((double)endMS - (double)eff->GetStartTimeMS()) / (double)originalLength;
    std::string name = eff->GetEffectName();

    if (eff->GetStartTimeMS() == startMS && endMS < eff->GetEndTimeMS()) {
        // chop off the end
        mSequenceElements->GetCommandExecutor().EditEffect(eff, [&](Effect&) {
            eff->SetEndTimeMS(endMS);

            // now fix the brightness ... the hard part
            if (name == "On") {
                int startBrightness = GetEffectBrightnessAt(eff->GetEffectName(), eff->GetSettings(), 0.0, startMS, endMS);
                int endBrightness = GetEffectBrightnessAt(eff->GetEffectName(), eff->GetSettings(), 1.0, startMS, endMS);

                if (startBrightness != endBrightness) {
                    int newEndBrightness = (endBrightness - startBrightness) * endPos + startBrightness;
                    eff->GetSettings()["E_TEXTCTRL_Eff_On_End"] = std::to_string(newEndBrightness);
                    eff->IncrementChangeCount();
                    RaiseSelectedEffectChanged(eff, false, true);
                }
            } else if (name == "Twinkle") {
                if (wxString(eff->GetSettings().Get("C_VALUECURVE_Brightness", "")).Contains("Active=TRUE")) {
                    ValueCurve vc(eff->GetSettings().Get("C_VALUECURVE_Brightness", ""));
                    vc.SetLimits(0, 400);

                    TruncateBrightnessValueCurve(vc, startPos, endPos, startMS, endMS, originalLength);

                    eff->GetSettings()["C_VALUECURVE_Brightness"] = vc.Serialise();
                    eff->IncrementChangeCount();
                    RaiseSelectedEffectChanged(eff, false, true);
                }
            }
        });
    } else if (eff->GetEndTimeMS() == endMS && startMS > eff->GetStartTimeMS()) {
        // chop off the start
        mSequenceElements->GetCommandExecutor().EditEffect(eff, [&](Effect&) {
            eff->SetStartTimeMS(startMS);

            // now fix the brightness ... the hard part
            if (name == "On") {
                int startBrightness = GetEffectBrightnessAt(eff->GetEffectName(), eff->GetSettings(), 0.0, startMS, endMS);
                int endBrightness = GetEffectBrightnessAt(eff->GetEffectName(), eff->GetSettings(), 1.0, startMS, endMS);

                if (startBrightness != endBrightness) {
                    int newStartBrightness = (endBrightness - startBrightness) * startPos + startBrightness;
                    eff->GetSettings()["E_TEXTCTRL_Eff_On_Start"] = std::to_string(newStartBrightness);
                    eff->IncrementChangeCount();
                    RaiseSelectedEffectChanged(eff, false, true);
                }
            } else if (name == "Twinkle") {
                if (wxString(eff->GetSettings().Get("C_VALUECURVE_Brightness", "")).Contains("Active=TRUE")) {
                    ValueCurve vc(eff->GetSettings().Get("C_VALUECURVE_Brightness", ""));
                    vc.SetLimits(0, 400);

                    TruncateBrightnessValueCurve(vc, startPos, endPos, startMS, endMS, originalLength);

                    eff->GetSettings()["C_VALUECURVE_Brightness"] = vc.Serialise();
                    eff->IncrementChangeCount();
                    RaiseSelectedEffectChanged(eff, false, true);
                }
            }
        });
    } else if (eff->GetStartTimeMS() < startMS && eff->GetEndTimeMS() > endMS) {
        // chop start and end
        // I dont think I need this
        wxASSERT(false);
    } else if (eff->GetStartTimeMS() == startMS && eff->GetEndTimeMS() == endMS) {
        // dont need to do anything
    } else {
        // this case cant be handled
        wxASSERT(false);
    }
}

Effect* EffectsGrid::CreateACEffect(EffectLayer* el, std::string name, std::string settings, int startMS, int endMS, bool select, std::string pal) {
    Effect* res = nullptr;
    // because an element may appear multiple times when drawing this stops an error being reported
    // it assumes we always correctly pre-clear the area we are drawing in
    // if we dont this will prevent the effect from being created.
    if (!el->HasEffectsInTimeRange(startMS, endMS)) {
        std::string palette = "C_BUTTON_Palette1=#FFFFFF,C_CHECKBOX_Palette1=1";
        if (pal != "") {
            palette += "," + pal;
        }
        Effect* eff = mSequenceElements->GetCommandExecutor().AddEffect(el, name, settings, palette, startMS, endMS, (select ? EFFECT_SELECTED : EFFECT_NOT_SELECTED), false);
        if (res == nullptr)
            res = eff;
    }
    return res;
}

Effect* EffectsGrid::CreateACEffect(EffectLayer* el, ACTYPE type, int startMS, int endMS, int startBrightness, int midBrightness, int endBrightness, bool select) {
    Effect* res = nullptr;
    std::string settings = "";
    std::string pal = "";

    if (type == ACTYPE::ON) {
        if (midBrightness == -1) {
            if (startBrightness != 100 || endBrightness != 100) {
                settings = wxString::Format("E_TEXTCTRL_Eff_On_End=%i,E_TEXTCTRL_Eff_On_Start=%i", endBrightness, startBrightness).ToStdString();
            }
            Effect* ef = CreateACEffect(el, "On", settings, startMS, endMS, select);
            if (res == nullptr)
                res = ef;
        } else {
            int mid = TimeLine::RoundToMultipleOfPeriod((startMS + endMS) / 2, mSequenceElements->GetFrequency());
            if (startBrightness != 100 || midBrightness != 100) {
                settings = wxString::Format("E_TEXTCTRL_Eff_On_End=%i,E_TEXTCTRL_Eff_On_Start=%i", midBrightness, startBrightness).ToStdString();
            }
            Effect* ef = CreateACEffect(el, "On", settings, startMS, mid, select);
            if (res == nullptr)
                res = ef;

            if (endBrightness != 100 || midBrightness != 100) {
                settings = wxString::Format("E_TEXTCTRL_Eff_On_End=%i,E_TEXTCTRL_Eff_On_Start=%i", endBrightness, midBrightness).ToStdString();
            }
            ef = CreateACEffect(el, "On", settings, mid, endMS, select);
            if (res == nullptr)
                res = ef;
        }
    } else if (type == ACTYPE::SHIMMER) {
        if (midBrightness == -1) {
            if (startBrightness != 100 || endBrightness != 100) {
                settings = wxString::Format("E_CHECKBOX_On_Shimmer=1,E_TEXTCTRL_Eff_On_End=%i,E_TEXTCTRL_Eff_On_Start=%i", endBrightness, startBrightness).ToStdString();
            } else {
                settings = "E_CHECKBOX_On_Shimmer=1";
            }
            Effect* ef = CreateACEffect(el, "On", settings, startMS, endMS, select);
            if (res == nullptr)
                res = ef;
        } else {
            int mid = TimeLine::RoundToMultipleOfPeriod((startMS + endMS) / 2, mSequenceElements->GetFrequency());
            if (startBrightness != 100 || midBrightness != 100) {
                settings = wxString::Format("E_CHECKBOX_On_Shimmer=1,E_TEXTCTRL_Eff_On_End=%i,E_TEXTCTRL_Eff_On_Start=%i", midBrightness, startBrightness).ToStdString();
            } else {
                settings = "E_CHECKBOX_On_Shimmer=1";
            }
            Effect* ef = CreateACEffect(el, "On", settings, startMS, mid, select);
            if (res == nullptr)
                res = ef;

            if (endBrightness != 100 || midBrightness != 100) {
                settings = wxString::Format("E_CHECKBOX_On_Shimmer=1,E_TEXTCTRL_Eff_On_End=%i,E_TEXTCTRL_Eff_On_Start=%i", endBrightness, midBrightness).ToStdString();
            } else {
                settings = "E_CHECKBOX_On_Shimmer=1";
            }
            ef = CreateACEffect(el, "On", settings, mid, endMS, select);
            if (res == nullptr)
                res = ef;
        }
    } else if (type == ACTYPE::TWINKLE) {
        if (midBrightness == -1 || (midBrightness == startBrightness && midBrightness == endBrightness)) {
            if (startBrightness == endBrightness) {
                // Intensity
                if (startBrightness != 100) {
                    settings = wxString::Format("C_SLIDER_Brightness=%i", startBrightness).ToStdString();
                }
            } else {
                // Ramp
                pal = wxString::Format("C_VALUECURVE_Brightness=Active=TRUE|Id=ID_VALUECURVE_Brightness|Type=Ramp|Min=0.00|Max=400.00|P1=%i|P2=%i|", startBrightness / 4, endBrightness / 4).ToStdString();
            }
            Effect* ef = CreateACEffect(el, "Twinkle", settings, startMS, endMS, select, pal);
            if (res == nullptr)
                res = ef;
        } else {
            // ramp up/down
            int mid = TimeLine::RoundToMultipleOfPeriod((startMS + endMS) / 2, mSequenceElements->GetFrequency());

            pal = wxString::Format("C_VALUECURVE_Brightness=Active=TRUE|Id=ID_VALUECURVE_Brightness|Type=Ramp|Min=0.00|Max=400.00|P1=%i|P2=%i|", startBrightness / 4, midBrightness / 4).ToStdString();

            Effect* ef = CreateACEffect(el, "Twinkle", settings, startMS, mid, select, pal);
            if (res == nullptr)
                res = ef;

            pal = wxString::Format("C_VALUECURVE_Brightness=Active=TRUE|Id=ID_VALUECURVE_Brightness|Type=Ramp|Min=0.00|Max=400.00|P1=%i|P2=%i|", midBrightness / 4, endBrightness / 4).ToStdString();

            ef = CreateACEffect(el, "Twinkle", settings, mid, endMS, select, pal);
            if (res == nullptr)
                res = ef;
        }
    }

    return res;
}

Effect* EffectsGrid::CreatePartialACEffect(EffectLayer* el, ACTYPE type, int startMS, int endMS, int partialStart, int partialEnd, int startBrightness, int midBrightness, int endBrightness, bool select) {
    Effect* res = nullptr;
    std::string palette = "C_BUTTON_Palette1=#FFFFFF,C_CHECKBOX_Palette1=1";

    if (type == ACTYPE::ON) {
        if (midBrightness == -1) {
            SettingsMap settings;
            if (startBrightness != 100 || endBrightness != 100) {
                settings["E_TEXTCTRL_Eff_On_End"] = std::to_string(endBrightness);
                settings["E_TEXTCTRL_Eff_On_Start"] = std::to_string(startBrightness);
            }
            Effect* ef = DuplicateAndTruncateEffect(el, settings, palette, "On", startMS, endMS, partialStart, partialEnd);
            if (res == nullptr)
                res = ef;
        } else {
            SettingsMap settings;
            int mid = TimeLine::RoundToMultipleOfPeriod((startMS + endMS) / 2, mSequenceElements->GetFrequency());
            if (startBrightness != 100 || midBrightness != 100) {
                settings["E_TEXTCTRL_Eff_On_End"] = std::to_string(midBrightness);
                settings["E_TEXTCTRL_Eff_On_Start"] = std::to_string(startBrightness);
            }
            if (partialStart < mid) {
                Effect* ef = DuplicateAndTruncateEffect(el, settings, palette, "On", startMS, endMS, partialStart, std::min(mid, partialEnd));
                if (res == nullptr)
                    res = ef;
            }

            settings.clear();
            if (endBrightness != 100 || midBrightness != 100) {
                settings["E_TEXTCTRL_Eff_On_End"] = std::to_string(endBrightness);
                settings["E_TEXTCTRL_Eff_On_Start"] = std::to_string(midBrightness);
            }
            if (partialEnd > mid) {
                Effect* ef = DuplicateAndTruncateEffect(el, settings, palette, "On", startMS, endMS, std::max(mid, partialStart), partialEnd);
                if (res == nullptr)
                    res = ef;
            }
        }
    } else if (type == ACTYPE::SHIMMER) {
        if (midBrightness == -1) {
            SettingsMap settings;
            settings["E_CHECKBOX_On_Shimmer"] = "1";
            if (startBrightness != 100 || endBrightness != 100) {
                settings["E_TEXTCTRL_Eff_On_End"] = std::to_string(endBrightness);
                settings["E_TEXTCTRL_Eff_On_Start"] = std::to_string(startBrightness);
            }
            Effect* ef = DuplicateAndTruncateEffect(el, settings, palette, "On", startMS, endMS, partialStart, partialEnd);
            if (res == nullptr)
                res = ef;
        } else {
            SettingsMap settings;
            settings["E_CHECKBOX_On_Shimmer"] = "1";
            int mid = TimeLine::RoundToMultipleOfPeriod((startMS + endMS) / 2, mSequenceElements->GetFrequency());
            if (startBrightness != 100 || midBrightness != 100) {
                settings["E_TEXTCTRL_Eff_On_End"] = std::to_string(midBrightness);
                settings["E_TEXTCTRL_Eff_On_Start"] = std::to_string(startBrightness);
            }
            if (partialStart < mid) {
                Effect* ef = DuplicateAndTruncateEffect(el, settings, palette, "On", startMS, endMS, partialStart, std::min(mid, partialEnd));
                if (res == nullptr)
                    res = ef;
            }

            settings.clear();
            settings["E_CHECKBOX_On_Shimmer"] = "1";
            if (endBrightness != 100 || midBrightness != 100) {
                settings["E_TEXTCTRL_Eff_On_End"] = std::to_string(endBrightness);
                settings["E_TEXTCTRL_Eff_On_Start"] = std::to_string(midBrightness);
            }
            if (partialEnd > mid) {
                Effect* ef = DuplicateAndTruncateEffect(el, settings, palette, "On", startMS, endMS, std::max(mid, partialStart), partialEnd);
                if (res == nullptr)
                    res = ef;
            }
        }
    } else if (type == ACTYPE::TWINKLE) {
        if (midBrightness == -1 || (midBrightness == startBrightness && midBrightness == endBrightness)) {
            SettingsMap settings;
            if (startBrightness == endBrightness) {
                // Intensity
                if (startBrightness != 100) {
                    settings["C_SLIDER_Brightness"] = std::to_string(startBrightness);
                }
            } else {
                // Ramp
                settings["C_VALUECURVE_Brightness"] = wxString::Format("Active=TRUE|Id=ID_VALUECURVE_Brightness|Type=Ramp|Min=0.00|Max=400.00|P1=%i|P2=%i|", startBrightness / 4, endBrightness / 4);
            }
            Effect* ef = DuplicateAndTruncateEffect(el, settings, palette, "Twinkle", startMS, endMS, partialStart, partialEnd);
            if (res == nullptr)
                res = ef;
        } else {
            SettingsMap settings;
            // ramp up/down
            int mid = TimeLine::RoundToMultipleOfPeriod((startMS + endMS) / 2, mSequenceElements->GetFrequency());

            settings["C_VALUECURVE_Brightness"] = wxString::Format("Active=TRUE|Id=ID_VALUECURVE_Brightness|Type=Ramp|Min=0.00|Max=400.00|P1=%i|P2=%i|", startBrightness / 4, midBrightness / 4);

            if (partialStart < mid) {
                Effect* ef = DuplicateAndTruncateEffect(el, settings, palette, "Twinkle", startMS, endMS, partialStart, std::min(mid, partialEnd));
                if (res == nullptr)
                    res = ef;
            }

            settings.clear();
            settings["C_VALUECURVE_Brightness"] = wxString::Format("Active=TRUE|Id=ID_VALUECURVE_Brightness|Type=Ramp|Min=0.00|Max=400.00|P1=%i|P2=%i|", midBrightness / 4, endBrightness / 4);

            if (partialEnd > mid) {
                Effect* ef = DuplicateAndTruncateEffect(el, settings, palette, "Twinkle", startMS, endMS, std::max(mid, partialStart), partialEnd);
                if (res == nullptr)
                    res = ef;
            }
        }
    }
    return res;
}

void EffectsGrid::ACFill(ACTYPE type, int startMS, int endMS, int startRow, int endRow) {
    if (type == ACTYPE::SELECT) {
        type = ACTYPE::ON;
    }

    for (int r = std::min(startRow, endRow); r <= std::max(startRow, endRow); r++) {
        EffectLayer* el = mSequenceElements->GetEffectLayer(r);
        if (el == nullptr || el->GetParentElement()->GetType() == ElementType::ELEMENT_TYPE_TIMING)
            continue;

        int startBrightness = 0;
        int startTime = startMS;
        bool done = false;

        for (auto j = 0; j < el->GetEffectCount(); ++j) {
            Effect* eff = el->GetEffect(j);

            if (eff->GetEndTimeMS() >= startMS && eff->GetStartTimeMS() <= startMS && eff->GetEndTimeMS() < endMS) {
                startBrightness = GetEffectBrightnessAt(eff->GetEffectName(), eff->GetSettings(), 1.0, startMS, endMS);
                if (eff->GetEndTimeMS() > startTime) {
                    startTime = eff->GetEndTimeMS();
                }
            } else if (eff->GetStartTimeMS() > startMS && eff->GetStartTimeMS() <= endMS) {
                int endBrightness = GetEffectBrightnessAt(eff->GetEffectName(), eff->GetSettings(), 0.0, startMS, endMS);

                if (startTime < eff->GetStartTimeMS() && (startBrightness != 0 || endBrightness != 0)) {
                    CreateACEffect(el, type, startTime, eff->GetStartTimeMS(), startBrightness, -1, endBrightness, false);
                }

                startTime = eff->GetEndTimeMS();

                if (startTime >= endMS) {
                    done = true;
                    break;
                }

                startBrightness = GetEffectBrightnessAt(eff->GetEffectName(), eff->GetSettings(), 1.0, startMS, endMS);
            } else if (eff->GetStartTimeMS() > endMS) {
                if (startTime < endMS && startBrightness != 0) {
                    CreateACEffect(el, type, startTime, endMS, startBrightness, -1, 0, false);
                }

                done = true;
                break;
            } else if (eff->GetStartTimeMS() <= startMS && eff->GetEndTimeMS() >= endMS) {
                done = true;
                break;
            }
        }

        if (!done) {
            // ramp to end
            if (startBrightness != 0) {
                CreateACEffect(el, type, startTime, endMS, startBrightness, -1, 0, false);
            }
        }
        sendRenderEvent(el->GetParentElement()->GetModelName(), startMS, endMS);
    }
}

bool EffectsGrid::IsACActive() {
    return xlights->IsACActive();
}

void EffectsGrid::MakeRowVisible(int row) {
    if (row < mSequenceElements->GetFirstVisibleModelRow()) {
        ((MainSequencer*)mParent)->ScrollToRow(row);
    } else if (row > mSequenceElements->GetFirstVisibleModelRow() + mSequenceElements->GetMaxModelsDisplayed()) {
        ((MainSequencer*)mParent)->ScrollToRow(std::max(0, row - mSequenceElements->GetMaxModelsDisplayed()));
    }
}

void EffectsGrid::MakeColVisible(int col) {
    EffectLayer* tel = mSequenceElements->GetVisibleEffectLayer(mSequenceElements->GetSelectedTimingRow());
    if (tel == nullptr)
        return;
    Effect* eff = tel->GetEffect(col);
    if (eff == nullptr)
        return;

    int startTime, endTime;
    ((MainSequencer*)mParent)->PanelTimeLine->GetViewableTimeRange(startTime, endTime);

    if (endTime - startTime < eff->GetEndTimeMS() - eff->GetStartTimeMS()) {
        // full column is not visible
        ((MainSequencer*)mParent)->PanelTimeLine->SetStartTimeMS(eff->GetStartTimeMS());
    } else if (startTime > eff->GetStartTimeMS()) {
        ((MainSequencer*)mParent)->PanelTimeLine->SetStartTimeMS(eff->GetStartTimeMS());
    } else if (endTime < eff->GetEndTimeMS()) {
        ((MainSequencer*)mParent)->PanelTimeLine->SetStartTimeMS(eff->GetEndTimeMS() - (endTime - startTime));
    }
    ((MainSequencer*)mParent)->UpdateEffectGridHorizontalScrollBar();
}

bool EffectsGrid::HandleACKey(wxChar key, bool shift) {
    if (HasCapture())
        return false;

    ACTYPE old_type;
    ACSTYLE old_style;
    ACTOOL old_tool;
    ACMODE old_mode;
    xlights->GetACSettings(old_type, old_style, old_tool, old_mode);

    if (mRangeStartRow == -1 || mRangeStartCol == -1 || mRangeEndRow == -1 || mRangeEndCol == -1) {
        SetRCToolTip();
        // nothing selected
        return false;
    }

    if (key == 'h' || key == 'H') {
        xlights->SetACSettings(ACTOOL::CASCADE);
        DoACDraw(true);
        if (old_type == ACTYPE::SELECT)
            xlights->SetACSettings(old_type);
        return true;
    } else if (key == 'f' || key == 'F') {
        xlights->SetACSettings(ACTOOL::FILL);
        DoACDraw(true);
        if (old_type == ACTYPE::SELECT)
            xlights->SetACSettings(old_type);
        return true;
    } else if (key == 'n' || key == 'N') {
        xlights->SetACSettings(ACTYPE::ON);
        DoACDraw(true);
        if (old_type == ACTYPE::SELECT)
            xlights->SetACSettings(old_type);
        return true;
    } else if (key == (wxChar)WXK_DELETE) {
        xlights->SetACSettings(ACTYPE::OFF);
        DoACDraw(true);
        if (old_type == ACTYPE::SELECT)
            xlights->SetACSettings(old_type);
        return true;
    } else if (key == 'k' || key == 'K') {
        xlights->SetACSettings(ACTYPE::TWINKLE);
        DoACDraw(true);
        if (old_type == ACTYPE::SELECT)
            xlights->SetACSettings(old_type);
        return true;
    } else if (key == 'l' || key == 'L') {
        xlights->SetACSettings(ACTYPE::SELECT);
        DoACDraw(true);
        return true;
    } else if (key == 's' || key == 'S') {
        xlights->SetACSettings(ACTYPE::SHIMMER);
        DoACDraw(true);
        if (old_type == ACTYPE::SELECT)
            xlights->SetACSettings(old_type);
        return true;
    } else if (key == 'i' || key == 'I') {
        xlights->SetACSettings(ACSTYLE::INTENSITY);
        DoACDraw(true);
        if (old_type == ACTYPE::SELECT)
            xlights->SetACSettings(old_type);
        return true;
    } else if (key == 'u' || key == 'U') {
        xlights->SetACSettings(ACSTYLE::RAMPUP);
        DoACDraw(true);
        if (old_type == ACTYPE::SELECT)
            xlights->SetACSettings(old_type);
        return true;
    } else if (key == 'd' || key == 'D') {
        xlights->SetACSettings(ACSTYLE::RAMPDOWN);
        DoACDraw(true);
        if (old_type == ACTYPE::SELECT)
            xlights->SetACSettings(old_type);
        return true;
    } else if (key == 'a' || key == 'A') {
        xlights->SetACSettings(ACSTYLE::RAMPUPDOWN);
        DoACDraw(true);
        if (old_type == ACTYPE::SELECT)
            xlights->SetACSettings(old_type);
        return true;
    } else if (key == 'g' || key == 'G') {
        xlights->SetACSettings(ACMODE::FOREGROUND);
        if (old_type == ACTYPE::SELECT)
            xlights->SetACSettings(old_type);
        return true;
    } else if (key == 'b' || key == 'B') {
        xlights->SetACSettings(ACMODE::BACKGROUND);
        if (old_type == ACTYPE::SELECT)
            xlights->SetACSettings(old_type);
        return true;
    } else if (key == (wxChar)WXK_UP) {
        if (mSequenceElements->GetSelectedTimingRow() == -1) {
            mCellRangeSelected = false;
        } else {
            EffectLayer* tel = mSequenceElements->GetVisibleEffectLayer(mSequenceElements->GetSelectedTimingRow());
            if (tel == nullptr)
                return true;
            Effect* eff = tel->GetEffect(0);
            if (eff != nullptr && mSequenceElements->GetFirstVisibleModelRow() != -1 && ((mRangeCursorRow == -1 || mRangeCursorCol == -1))) {
                mRangeStartCol = 0;
                mRangeEndCol = 0;
                mRangeStartRow = mSequenceElements->GetFirstVisibleModelRow();
                mRangeEndRow = mRangeStartRow;
                mRangeCursorCol = mRangeStartCol;
                mRangeCursorRow = mRangeStartRow;
                mCellRangeSelected = true;
            }
        }

        if (mCellRangeSelected) {
            if (shift) {
                if (mRangeCursorRow > mRangeStartRow) {
                    mRangeCursorRow--;
                    mRangeEndRow = mRangeCursorRow;
                } else {
                    if (mRangeStartRow > mSequenceElements->GetNumberOfTimingRows()) {
                        mRangeCursorRow--;
                        mRangeStartRow = mRangeCursorRow;
                    }
                }
            } else {
                if (mRangeCursorRow > mSequenceElements->GetNumberOfTimingRows()) {
                    mRangeCursorRow--;
                }
                mRangeStartRow = mRangeCursorRow;
                mRangeEndRow = mRangeCursorRow;
                mRangeStartCol = mRangeCursorCol;
                mRangeEndCol = mRangeCursorCol;
            }
            Draw();
        }
        mDropStartTimeMS = GetMSFromColumn(mRangeCursorCol);
        mDropRow = mSequenceElements->GetVisibleRow(mRangeCursorRow);
        SetRCToolTip();
        MakeRowVisible(mRangeCursorRow - mSequenceElements->GetNumberOfTimingRows());
        return true;
    } else if (key == (wxChar)WXK_DOWN) {
        if (mSequenceElements->GetSelectedTimingRow() == -1) {
            mCellRangeSelected = false;
        } else {
            EffectLayer* tel = mSequenceElements->GetVisibleEffectLayer(mSequenceElements->GetSelectedTimingRow());
            if (tel == nullptr)
                return true;
            Effect* eff = tel->GetEffect(0);
            if (eff != nullptr && mSequenceElements->GetFirstVisibleModelRow() != -1 && ((mRangeEndRow == -1 || mRangeStartRow == -1 || mRangeStartCol == -1 || mRangeEndRow == -1))) {
                mRangeStartCol = 0;
                mRangeEndCol = 0;
                mRangeStartRow = mSequenceElements->GetFirstVisibleModelRow();
                mRangeEndRow = mRangeStartRow;
                mCellRangeSelected = true;
            }

            if (mRangeCursorCol == -1) {
                mRangeCursorCol = mRangeStartCol;
                mRangeCursorRow = mRangeStartRow;
            }
        }

        if (mCellRangeSelected) {
            if (shift) {
                if (mRangeCursorRow < mRangeEndRow) {
                    ++mRangeCursorRow;
                    mRangeStartRow = mRangeCursorRow;
                } else {
                    if (mRangeEndRow < mSequenceElements->GetRowInformationSize() - 1) {
                        ++mRangeCursorRow;
                        mRangeEndRow = mRangeCursorRow;
                    }
                }
            } else {
                if (mRangeCursorRow < mSequenceElements->GetRowInformationSize() - 1) {
                    ++mRangeCursorRow;
                }
                mRangeStartRow = mRangeCursorRow;
                mRangeEndRow = mRangeCursorRow;
                mRangeEndCol = mRangeCursorCol;
                mRangeStartCol = mRangeCursorCol;
            }
            Draw();
        }
        mDropStartTimeMS = GetMSFromColumn(mRangeCursorCol);
        mDropRow = mSequenceElements->GetVisibleRow(mRangeCursorRow);

        SetRCToolTip();
        MakeRowVisible(mRangeCursorRow - mSequenceElements->GetNumberOfTimingRows() + 1);
        return true;
    } else if (key == (wxChar)WXK_LEFT) {
        if (mSequenceElements->GetSelectedTimingRow() == -1) {
            mCellRangeSelected = false;
        } else {
            EffectLayer* tel = mSequenceElements->GetVisibleEffectLayer(mSequenceElements->GetSelectedTimingRow());
            if (tel == nullptr)
                return true;
            Effect* eff = tel->GetEffect(0);
            if (eff != nullptr && mSequenceElements->GetFirstVisibleModelRow() != -1 && ((mRangeEndRow == -1 || mRangeStartRow == -1 || mRangeStartCol == -1 || mRangeEndRow == -1))) {
                mRangeStartCol = 0;
                mRangeEndCol = 0;
                mRangeStartRow = mSequenceElements->GetFirstVisibleModelRow();
                mRangeEndRow = mRangeStartRow;
                mCellRangeSelected = true;
            }

            if (mRangeCursorCol == -1) {
                mRangeCursorCol = mRangeStartCol;
                mRangeCursorRow = mRangeStartRow;
            }
        }

        if (mCellRangeSelected) {
            EffectLayer* tel = mSequenceElements->GetVisibleEffectLayer(mSequenceElements->GetSelectedTimingRow());
            if (tel == nullptr)
                return true;
            Effect* eff = tel->GetEffect(mRangeEndCol - 1);
            if (eff != nullptr) {
                if (shift) {
                    if (mRangeCursorCol > mRangeStartCol) {
                        mRangeCursorCol--;
                        mRangeEndCol = mRangeCursorCol;
                    } else {
                        if (mRangeCursorCol > 0) {
                            mRangeCursorCol--;
                            mRangeStartCol = mRangeCursorCol;
                        }
                    }
                } else {
                    if (mRangeCursorCol > 0) {
                        mRangeCursorCol--;
                    }
                    mRangeStartCol = mRangeCursorCol;
                    mRangeEndCol = mRangeStartCol;
                    mRangeStartRow = mRangeCursorRow;
                    mRangeEndRow = mRangeCursorRow;
                }
                Draw();
            }
        }
        mDropStartTimeMS = GetMSFromColumn(mRangeCursorCol);
        mDropRow = mSequenceElements->GetVisibleRow(mRangeCursorRow);

        SetRCToolTip();
        MakeColVisible(mRangeCursorCol);
        return true;
    } else if (key == (wxChar)WXK_RIGHT) {
        if (mSequenceElements->GetSelectedTimingRow() == -1) {
            mCellRangeSelected = false;
        } else {
            EffectLayer* tel = mSequenceElements->GetVisibleEffectLayer(mSequenceElements->GetSelectedTimingRow());
            if (tel == nullptr)
                return true;
            Effect* eff = tel->GetEffect(0);
            if (eff != nullptr && mSequenceElements->GetFirstVisibleModelRow() != -1 && ((mRangeEndRow == -1 || mRangeStartRow == -1 || mRangeStartCol == -1 || mRangeEndRow == -1))) {
                mRangeStartCol = 0;
                mRangeEndCol = 0;
                mRangeStartRow = mSequenceElements->GetFirstVisibleModelRow();
                mRangeEndRow = mRangeStartRow;
                mCellRangeSelected = true;
            }
            if (mRangeCursorCol == -1) {
                mRangeCursorCol = mRangeStartCol;
                mRangeCursorRow = mRangeStartRow;
            }
        }

        if (mCellRangeSelected) {
            EffectLayer* tel = mSequenceElements->GetVisibleEffectLayer(mSequenceElements->GetSelectedTimingRow());
            if (tel == nullptr)
                return true;
            Effect* eff1 = tel->GetEffect(mRangeStartCol + 1);
            Effect* eff2 = tel->GetEffect(mRangeEndCol + 1);
            if (eff1 != nullptr && eff2 != nullptr) {
                if (mRangeCursorCol < mRangeEndCol) {
                    ++mRangeCursorCol;
                    mRangeStartCol = mRangeCursorCol;
                } else {
                    ++mRangeCursorCol;
                    mRangeEndCol = mRangeCursorCol;
                }

                if (!shift) {
                    mRangeEndCol = mRangeCursorCol;
                    mRangeStartCol = mRangeCursorCol;
                    mRangeEndRow = mRangeCursorRow;
                    mRangeStartRow = mRangeCursorRow;
                }
            } else {
                if (!shift) {
                    mRangeEndCol = mRangeCursorCol;
                    mRangeStartCol = mRangeCursorCol;
                    mRangeEndRow = mRangeCursorRow;
                    mRangeStartRow = mRangeCursorRow;
                }
            }
            Draw();
        }
        mDropStartTimeMS = GetMSFromColumn(mRangeCursorCol);
        mDropRow = mSequenceElements->GetVisibleRow(mRangeCursorRow);

        SetRCToolTip();
        MakeColVisible(mRangeCursorCol);
        return true;
    }
    return false;
}

bool EffectsGrid::DoACDraw(bool keyboard, ACTYPE typeOverride, ACSTYLE styleOverride, ACTOOL toolOverride, ACMODE modeOverride) {
    if (mSequenceElements == nullptr) {
        return false;
    }

    // dont do AC if there is no timing selected
    if (mSequenceElements->GetSelectedTimingRow() == -1) {
        return false;
    }

    if (mRangeStartRow < 0 || mRangeEndRow < 0 || mRangeStartCol < 0 || mRangeEndCol < 0) {
        return false;
    }

    ACTYPE type;
    ACSTYLE style;
    ACTOOL tool;
    ACMODE mode;
    xlights->GetACSettings(type, style, tool, mode);

    if (typeOverride != ACTYPE::NILTYPEOVERRIDE) {
        type = typeOverride;
    }
    if (styleOverride != ACSTYLE::NILSTYLEOVERRIDE) {
        style = styleOverride;
    }
    if (toolOverride != ACTOOL::NILTOOLOVERRIDE) {
        tool = toolOverride;
    }
    if (modeOverride != ACMODE::NILMODEOVERRIDE) {
        mode = modeOverride;
    }

    if (type == ACTYPE::SELECT && tool != ACTOOL::CASCADE && tool != ACTOOL::FILL) {
        return false;
    }

    int intensity = xlights->GetACIntensity();
    int a, b;
    xlights->GetACRampValues(a, b);

    mSequenceElements->get_undo_mgr().CreateUndoStep();

    int startMS = 0;
    int endMS = 0;
    EffectLayer* tel = mSequenceElements->GetVisibleEffectLayer(mSequenceElements->GetSelectedTimingRow());
    if (tel == nullptr)
        return false;
    Effect* eff1 = tel->GetEffect(mRangeStartCol);
    Effect* eff2 = tel->GetEffect(mRangeEndCol);
    if (eff1 != nullptr) {
        if (mRangeStartCol <= mRangeEndCol) {
            startMS = eff1->GetStartTimeMS();
        } else {
            startMS = eff1->GetEndTimeMS();
        }
    }
    if (eff2 != nullptr) {
        if (mRangeStartCol <= mRangeEndCol) {
            endMS = eff2->GetEndTimeMS();
        } else {
            endMS = eff2->GetStartTimeMS();
        }
    }

    if (tool == ACTOOL::FILL) {
        ACFill(type, std::min(startMS, endMS), std::max(startMS, endMS), mRangeStartRow, mRangeEndRow);
    } else if (tool == ACTOOL::CASCADE) {
        int startr = mRangeStartRow;
        int endr = mRangeEndRow;

        int startc = mRangeStartCol;
        int endc = mRangeEndCol;

        if (keyboard) {
            if (startr == mRangeCursorRow) {
                startr = mRangeEndRow;
                endr = mRangeStartRow;
            }
            if (startc == mRangeCursorCol) {
                startc = mRangeEndCol;
                endc = mRangeStartCol;
            }
        }

        ACCascade(std::min(startMS, endMS), std::max(startMS, endMS), startc, endc, startr, endr);
    } else {
        ACDraw(type, style, mode, intensity, a, b, std::min(startMS, endMS), std::max(startMS, endMS), std::min(mRangeStartRow, mRangeEndRow), std::max(mRangeStartRow, mRangeEndRow));
    }

    Draw();
    sendRenderDirtyEvent();

    return true;
}

void EffectsGrid::mouseReleased(wxMouseEvent& event) {
    if (mSequenceElements == nullptr)
        return;

    // The end of a cancelled drag is not a click on the cell under the mouse.
    if (mIgnoreNextRelease) {
        mIgnoreNextRelease = false;
        return;
    }

    if (mDragging && xlights->IsACActive()) {
        ReleaseMouse();
        mDragging = false;
        mDragThresholdExceeded = false;

        if (DoACDraw()) {
            mRangeCursorCol = mRangeStartCol;
            mRangeCursorRow = mRangeStartRow;
            mRangeStartRow = -1;
            mRangeStartCol = -1;
            mRangeEndRow = -1;
            mRangeEndCol = -1;
            mCellRangeSelected = false;
            SetRCToolTip();
        }
    } else {
        bool checkForEmptyCell = false;
        if (HasCapture()) {
            ReleaseMouse();
        }
        if (mEffectMoveDragging) {
            static const wxCursor s_default(wxCURSOR_DEFAULT);
            SetCursor(s_default);
            mEffectMoveDragging = false;
            if (mEffectMoveDragThresholdExceeded && !mEffectMoveHasCollision && !mEffectMoveSnapshots.empty()) {
                ApplyEffectMoveDrag();
                // A plain same-row move doesn't otherwise notify the effect panel at all
                // (ApplyEffectMoveDrag only reassigns mSelectedEffect for the cross-row/copy
                // case). A Moving Head effect with "Link end position to next Moving Head
                // effect" checked needs to know when its own end time moves, since that
                // changes which effect is now "next" -- refresh it same as a resize does.
                if (mSelectedEffect != nullptr &&
                    mSelectedEffect->GetSettings().Get("E_CHECKBOX_MHLinkToNext", "") == "1") {
                    RaiseSelectedEffectChanged(mSelectedEffect, false);
                }
            } else if (!mEffectMoveDragThresholdExceeded && mEffectMoveDragGroup && mEffectMoveAnchorEffect != nullptr) {
                // Click-without-drag on a group member: narrow selection to just the clicked effect
                mSequenceElements->UnSelectAllEffects();
                mEffectMoveAnchorEffect->SetSelected(EFFECT_SELECTED);
                mSelectedEffect = mEffectMoveAnchorEffect;
                RaiseSelectedEffectChanged(mSelectedEffect, false);
            }
            ((MainSequencer*)mParent)->PanelWaveForm->ClearEffectDragOverride();
            ResetEffectMoveDragState();
        } else if (mResizing) {
            EndLivePreview();
            if (mEffectLayer != nullptr && mEffectLayer->GetParentElement()->GetType() != ElementType::ELEMENT_TYPE_TIMING) {
                if (MultipleEffectsSelected()) {
                    std::string lastModel;
                    int startMS = 99999999;
                    int endMS = -1;
                    for (int row = 0; row < mSequenceElements->GetRowInformationSize(); row++) {
                        EffectLayer* el = mSequenceElements->GetEffectLayer(row);
                        if (el->GetParentElement()->GetModelName() != lastModel) {
                            if (endMS != -1) {
                                sendRenderEvent(lastModel, startMS, endMS);
                            }
                            startMS = 99999999;
                            endMS = -1;
                            lastModel = el->GetParentElement()->GetModelName();
                        }
                        if (el->GetSelectedEffectCount() > 0) {
                            int startDirty, endDirty;
                            Element* me = el->GetParentElement();
                            if (me->GetType() == ElementType::ELEMENT_TYPE_SUBMODEL || me->GetType() == ElementType::ELEMENT_TYPE_STRAND) {
                                me = ((SubModelElement*)me)->GetModelElement();
                            }
                            me->GetDirtyRange(startDirty, endDirty);
                            if (startDirty != -1) {
                                adjustMS(startDirty, startMS, endMS);
                                adjustMS(endDirty, startMS, endMS);
                            }
                        }
                    }
                    if (endMS != -1) {
                        sendRenderEvent(lastModel, startMS, endMS);
                    }
                } else {
                    int stime = mStartResizeTimeMS;
                    int timeMS = mTimeline->GetAbsoluteTimeMSfromPosition(event.GetX());
                    int min = stime;
                    int max = stime;
                    adjustMS(timeMS, min, max);
                    Effect* effect = mEffectLayer->GetEffect(mResizeEffectIndex);
                    if (effect) {
                        adjustMS(mEffectLayer->GetEffect(mResizeEffectIndex)->GetStartTimeMS(), min, max);
                        adjustMS(mEffectLayer->GetEffect(mResizeEffectIndex)->GetEndTimeMS(), min, max);
                        if (mSelectedEffect != nullptr &&
                            mSelectedEffect->GetSelected() == EFFECT_LT_SELECTED &&
                            mResizeEffectIndex > 0) {
                            // also have to re-render the effect to the left
                            adjustMS(mEffectLayer->GetEffect(mResizeEffectIndex - 1)->GetStartTimeMS(), min, max);
                            adjustMS(mEffectLayer->GetEffect(mResizeEffectIndex - 1)->GetEndTimeMS(), min, max);
                        } else if (mSelectedEffect != nullptr &&
                                   mSelectedEffect->GetSelected() == EFFECT_RT_SELECTED &&
                                   mResizeEffectIndex < (mEffectLayer->GetEffectCount() - 1)) {
                            adjustMS(mEffectLayer->GetEffect(mResizeEffectIndex + 1)->GetStartTimeMS(), min, max);
                            adjustMS(mEffectLayer->GetEffect(mResizeEffectIndex + 1)->GetEndTimeMS(), min, max);
                        }
                        int startDirty, endDirty;
                        Element* me = mEffectLayer->GetParentElement();
                        if (me->GetType() == ElementType::ELEMENT_TYPE_SUBMODEL || me->GetType() == ElementType::ELEMENT_TYPE_STRAND) {
                            me = ((SubModelElement*)me)->GetModelElement();
                        }
                        me->GetDirtyRange(startDirty, endDirty);
                        if (startDirty != -1) {
                            adjustMS(startDirty, min, max);
                            adjustMS(endDirty, min, max);
                        }
                        if (!effect->IsRenderDisabled()) {
                            sendRenderEvent(mEffectLayer->GetParentElement()->GetModelName(), min, max);
                        }
                        RaisePlayModelEffect(mEffectLayer->GetParentElement(), effect, false);
                        // Also refresh the panel for a plain resize of a Moving Head effect with
                        // "Link end position to next Moving Head effect" checked: SyncLinkToNext()
                        // only re-fires from ValidateWindow when the effect panel is re-validated,
                        // and dragging this effect's edge up against the next Moving Head effect is
                        // exactly the case Link needs to react to (its end time, and therefore which
                        // effect is now "next", just changed).
                        if (event.ShiftDown() || mResizingMode == EFFECT_RESIZE_FADE_IN || mResizingMode == EFFECT_RESIZE_FADE_OUT ||
                            effect->GetSettings().Get("E_CHECKBOX_MHLinkToNext", "") == "1") {
                            RaiseSelectedEffectChanged(effect, false);
                        }
                    }
                }
            }

            // if dragging an effect endpoint move the selection point with it so it will
            // focus on that spot if you zoom afterwards.
            if (mSelectedEffect != nullptr && mSelectedEffect->GetSelected() == EFFECT_LT_SELECTED) {
                int selected_time = (int)(mSelectedEffect->GetStartTimeMS());
                UpdateZoomPosition(selected_time);
            } else if (mSelectedEffect != nullptr && mSelectedEffect->GetSelected() == EFFECT_RT_SELECTED) {
                int selected_time = (int)(mSelectedEffect->GetEndTimeMS());
                UpdateZoomPosition(selected_time);
            }
        } else if (mDragging) {
            UnsetToolTip();
            // The empty cell check would clear what a drag or shift-click selected by time
            const bool selectedByTime = mRangeStartCol < 0 && (mDragThresholdExceeded || event.ShiftDown());
            mDragging = false;
            mDragThresholdExceeded = false;
            bool clicked = mDragStartX == event.GetX() && mDragStartY == event.GetY();
            if (clicked || (!mDragAddToSelection && !selectedByTime && mSequenceElements->GetNumberOfActiveTimingEffects() > 0)) {
                checkForEmptyCell = true;
            }
            mDragAddToSelection = false;
            mAdditiveDragBaseSelection.clear();
        } else if (!event.ControlDown()) {
            checkForEmptyCell = true;
        }

        if (checkForEmptyCell) {
            int row = GetRow(event.GetY());
            if (mSequenceElements->GetSelectedTimingRow() >= 0 && row < (int)mSequenceElements->GetVisibleRowInformationSize()) {
                CheckForPartialCell(event.GetX());
                if (mPartialCellSelected) {
                    mSelectedRow = -1;
                    mSequenceElements->UnSelectAllEffects();
                    UnselectEffect(true);
                } else if (!mCellRangeSelected && !_doubleClick) {
                    EffectLayer* el = mSequenceElements->GetVisibleEffectLayer(row);
                    if (el != nullptr) {
                        mDropStartTimeMS = mTimeline->GetAbsoluteTimeMSfromPosition(event.GetX());
                        mDropEndTimeMS = mDropStartTimeMS + 1000;
                        mDropStartX = mTimeline->GetPositionFromTimeMS(mDropStartTimeMS);
                        mDropEndX = mTimeline->GetPositionFromTimeMS(mDropEndTimeMS);
                        AdjustDropLocations(event.GetX(), el);
                        mPartialCellSelected = true;
                        mDropRow = row;
                        mSequenceElements->UnSelectAllEffects();
                        UnselectEffect(true);
                    }
                }
            } else if (row >= 0 && row < (int)mSequenceElements->GetVisibleRowInformationSize()) {
                EffectLayer* el = mSequenceElements->GetVisibleEffectLayer(row);
                int startTime = mTimeline->GetAbsoluteTimeMSfromPosition(event.GetX());
                int effectIndex = 0;
                if (el != nullptr) {
                    if (el->HitTestEffectByTime(startTime, effectIndex)) {
                        el->GetEffect(effectIndex)->SetSelected(EFFECT_SELECTED);
                    } else {
                        mDropStartTimeMS = mTimeline->GetAbsoluteTimeMSfromPosition(event.GetX());
                        mDropEndTimeMS = mDropStartTimeMS + 1000;
                        mDropStartX = mTimeline->GetPositionFromTimeMS(mDropStartTimeMS);
                        mDropEndX = mTimeline->GetPositionFromTimeMS(mDropEndTimeMS);
                        AdjustDropLocations(event.GetX(), el);
                        mPartialCellSelected = true;
                        mDropRow = row;
                        mSequenceElements->UnSelectAllEffects();
                        UnselectEffect(true);
                    }
                }
            }
        }

        EndLivePreview();
        mResizing = false;
        mDragThresholdExceeded = false;
        mDragDropping = false;
        mEffectLayer = nullptr;
        mResizeEffectIndex = -1;
        Draw();
        mSequenceElements->get_undo_mgr().SetCaptureUndo(false);
        mSequenceElements->get_undo_mgr().RemoveUnusedMarkers();
    }
    _doubleClick = false;
    // Last: the code above can unselect the effect, and loading the panels can open a dialog.
    FinishMarquee();
}

void EffectsGrid::CheckForPartialCell(int x_pos) {
    // 

    mPartialCellSelected = false;
    // make sure a valid row and column is selected
    if (mRangeStartCol >= 0 && mRangeStartRow >= 0) {
        // check for only single cell selection
        if (mRangeStartRow == mRangeEndRow && mRangeStartCol == mRangeEndCol) {
            EffectLayer* tel = mSequenceElements->GetVisibleEffectLayer(mSequenceElements->GetSelectedTimingRow());
            EffectLayer* el = mSequenceElements->GetEffectLayer(mRangeStartRow);

            if (el == nullptr) {
                // I have seen a log where this happened so now skipping code below - KW
                // spdlog::critical("EffectsGrid::CheckForPartialCell el is nullptr ... this is going to crash.");
            } else {
                int startTime = mTimeline->GetAbsoluteTimeMSfromPosition(x_pos);
                int effectIndex = 0;
                if (!el->HitTestEffectByTime(startTime, effectIndex)) {
                    Effect* eff = tel->GetEffect(mRangeStartCol);

                    if (eff != nullptr) {
                        mDropStartX = mTimeline->GetPositionFromTimeMS(eff->GetStartTimeMS());
                        mDropEndX = mTimeline->GetPositionFromTimeMS(eff->GetEndTimeMS());
                        mDropStartTimeMS = eff->GetStartTimeMS();
                        mDropEndTimeMS = eff->GetEndTimeMS();
                        mDropRow = mSequenceElements->GetVisibleRow(mRangeStartRow);
                        if (AdjustDropLocations(x_pos, el)) {
                            mPartialCellSelected = true;
                        }
                    }
                }
            }
        }
    }
}

void EffectsGrid::Resize(int position, bool offset, bool control) {
    if (mSequenceElements == nullptr)
        return;

    if (!xlights->AbortRender())
        return;

    if (mResizingMode == EFFECT_RESIZE_MOVE && !mDragThresholdExceeded) {
        int dx = abs(position - mTimeline->GetPositionFromTimeMS(mStartResizeTimeMS));
        if (dx < DRAG_THRESHOLD) {
            return;
        }
        mDragThresholdExceeded = true;
    }

    int new_time = -1;

    // Snap to timing marks logic
    if ((xlights->GetSnapToTimingMarks() && !control) || (!xlights->GetSnapToTimingMarks() && control)) {
        if (mSequenceElements->GetSelectedTimingRow() >= 0) {
            int time = mTimeline->GetRawTimeMSfromPosition(position);
            int time_plus_one = mTimeline->GetRawTimeMSfromPosition(position + 1);
            int times = 2;
            while (time_plus_one == time && times < 11) {
                time_plus_one = mTimeline->GetAbsoluteTimeMSfromPosition(position + times);
                ++times;
            }
            int time_delta = (time_plus_one - time) * (10 / (times - 1)); // snap within 10 pixels
            if (time_delta == 0)
                time_delta = 25;
            EffectLayer* tel = mSequenceElements->GetVisibleEffectLayer(mSequenceElements->GetSelectedTimingRow());

            if (tel != nullptr) {
                if (tel->GetEffectCount() > 0) {
                    int time1 = -1000;
                    int time2 = 100000000;
                    // see if inside an effect
                    Effect* eff1 = tel->GetEffectAtTime(time);
                    if (eff1 != nullptr) {
                        time1 = eff1->GetStartTimeMS();
                        time2 = eff1->GetEndTimeMS();

                        if ((time - time1) <= time_delta) {
                            new_time = time1;
                        } else {
                            if ((time2 - time) <= time_delta) {
                                new_time = time2;
                            }
                        }
                    } else {
                        eff1 = tel->GetEffectBeforeTime(time);
                        Effect* eff2 = tel->GetEffectAfterTime(time);

                        if (eff1 != nullptr) {
                            time1 = eff1->GetEndTimeMS();
                        }
                        if (eff2 != nullptr) {
                            time2 = eff2->GetStartTimeMS();
                        }

                        if ((time - time1) <= time_delta) {
                            new_time = time1;
                        } else {
                            if ((time2 - time) <= time_delta) {
                                new_time = time2;
                            }
                        }
                    }
                }
            }
        }
    }

    if ((wxGetKeyState(WXK_SHIFT) || mResizingMode == EFFECT_RESIZE_FADE_IN || mResizingMode == EFFECT_RESIZE_FADE_OUT) && mResizingMode != EFFECT_RESIZE_MOVE && mResizingMode != EFFECT_RESIZE_NO && !MultipleEffectsSelected()) {
        if (new_time != -1) {
            ResizeSingleEffectMS(new_time);
        } else {
            ResizeSingleEffect(position);
        }
        if (mSequenceElements->get_undo_mgr().ChangeCaptured()) {
            mSequenceElements->get_undo_mgr().SetCaptureUndo(false);
        }
        return;
    }

    if (new_time != -1) {
        if (MultipleEffectsSelected() || mResizingMode == EFFECT_RESIZE_MOVE) {
            ResizeMoveMultipleEffectsMS(new_time, offset);
        } else {
            ResizeSingleEffectMS(new_time);
        }
    } else {
        if (MultipleEffectsSelected() || mResizingMode == EFFECT_RESIZE_MOVE) {
            ResizeMoveMultipleEffects(position, offset);
        } else {
            ResizeSingleEffect(position);
        }
    }

    if (mSequenceElements->get_undo_mgr().ChangeCaptured()) {
        mSequenceElements->get_undo_mgr().SetCaptureUndo(false);
    }

    // KW - I am commenting this out because it is causing a large number of render events
    // when you drag or resize an effect. I have tested some scenarios and it seems to be ok
    // If we encounter scenarios where it isnt it would be better to send the render dirty
    // event from the calling functions. I have temporarily added logging for all click and
    // drag events to try to help us identify why we miss rendering when we do
    // 
    // spdlog::debug("EffectsGrid::Resize would have sent render dirty event");
    // sendRenderDirtyEvent();
}

void EffectsGrid::ScrollBy(int by) {
    if (by == 0) {
        return;
    }
    mDropRow = mSequenceElements->ScrollVisibleRow(mDropRow, by);
    ((MainSequencer*)mParent)->PanelRowHeadings->ScrollBy(by);
    if (mEffectMoveDragging) {
        // Only the distance between these rows and the target counts, so off the top they just go on below 0
        mEffectMoveAnchorRow -= by;
        for (auto& snap : mEffectMoveSnapshots) {
            snap.origVisibleRow -= by;
        }
        if (mEffectMoveDragThresholdExceeded) {
            UpdateEffectMoveDragState(mLastDragX, mLastDragY, mLastDragSnap, mLastDragAlt, mLastDragShift);
        }
    }
}

void EffectsGrid::RebuildRows(const std::function<void()>& rebuild) {
    RowHeading* rowHeadings = ((MainSequencer*)mParent)->PanelRowHeadings;
    FilteredSelection& kept = mFilteredSelection;
    // With no row now, it is still hidden or was deselected since. It does not change while its row
    // is stood in for by another row of the same model, so that it goes back to its own.
    const auto keep = [this](FilteredRows& rows, int firstRow, int lastRow) {
        if (firstRow < 0) {
            if (!rows.hidden) rows.ids.clear();
        } else if (mSequenceElements->FindRows(rows.ids) != firstRow || static_cast<int>(rows.ids.size()) != lastRow - firstRow + 1) {
            rows.ids = mSequenceElements->GetRowIds(firstRow, lastRow);
        }
    };
    const int headingRow = mSequenceElements->GetRowFromVisibleRow(rowHeadings->GetSelectedRow());
    keep(kept.heading, headingRow, headingRow);
    const int dropRow = mSequenceElements->GetRowFromVisibleRow(mDropRow);
    keep(kept.dropRow, dropRow, dropRow);
    if (dropRow >= 0) {
        kept.partialCell = mPartialCellSelected;
    }
    const int rangeTop = std::min(mRangeStartRow, mRangeEndRow);
    keep(kept.range, rangeTop, std::max(mRangeStartRow, mRangeEndRow));
    if (rangeTop >= 0) {
        kept.cellRange = mCellRangeSelected;
        kept.rangeTop = rangeTop;
        kept.rangeStartRow = mRangeStartRow;
        kept.rangeEndRow = mRangeEndRow;
        kept.rangeCursorRow = std::clamp(mRangeCursorRow, rangeTop, std::max(mRangeStartRow, mRangeEndRow));
        kept.rangeStartCol = mRangeStartCol;
        kept.rangeEndCol = mRangeEndCol;
        kept.rangeCursorCol = mRangeCursorCol;
        kept.dragStartRow = mDragStartRow;
        kept.dragStartX = mDragStartX;
    }
    const auto selectedIds = mSequenceElements->GetRowIds(mSelectedRow, mSelectedRow);

    rebuild();

    const int newHeadingRow = mSequenceElements->FindRows(kept.heading.ids);
    kept.heading.hidden = newHeadingRow == -1;
    rowHeadings->SetSelectedRow(mSequenceElements->GetVisibleRow(newHeadingRow));
    mSelectedRow = mSequenceElements->FindRows(selectedIds);
    if (mSelectedRow == -1 && GetSelectedEffect() != nullptr) {
        // An effect stays selected while its row is not shown
        mSelectedRow = GetEffectRow(mSelectedEffect);
    }
    const int newRangeTop = mSequenceElements->FindRows(kept.range.ids);
    kept.range.hidden = newRangeTop == -1;
    if (newRangeTop == -1) {
        mCellRangeSelected = false;
        mRangeStartCol = mRangeEndCol = mRangeStartRow = mRangeEndRow = -1;
        mRangeCursorRow = mRangeCursorCol = -1;
        mDragStartX = -1; // shift-click starts a new range
    } else {
        const int moved = newRangeTop - kept.rangeTop;
        mCellRangeSelected = kept.cellRange;
        mRangeStartRow = kept.rangeStartRow + moved;
        mRangeEndRow = kept.rangeEndRow + moved;
        mRangeCursorRow = kept.rangeCursorRow + moved;
        mRangeStartCol = kept.rangeStartCol;
        mRangeEndCol = kept.rangeEndCol;
        mRangeCursorCol = kept.rangeCursorCol;
        mDragStartRow = kept.dragStartRow + moved;
        mDragStartX = kept.dragStartX;
    }
    // Without its range the cell is no paste target either
    const bool rangeHidden = kept.range.hidden && !kept.range.ids.empty();
    mDropRow = rangeHidden ? -1 : mSequenceElements->GetVisibleRow(mSequenceElements->FindRows(kept.dropRow.ids));
    kept.dropRow.hidden = mDropRow == -1;
    mPartialCellSelected = mDropRow != -1 && kept.partialCell;
    if (!mSequenceElements->HasModelRowFilter()) {
        ForgetFilteredSelection();
    }
    SetRCToolTip();
}

void EffectsGrid::MoveSelectedEffectUp(bool shift) {
    

    if (mSequenceElements == nullptr)
        return;

    if (mSequenceElements->GetSelectedTimingRow() == -1) {
        mCellRangeSelected = false;
    }
    if (!mCellRangeSelected) {
        // Abort before reading the selection, not after: AbortRender pumps the
        // event loop while it waits, and a key repeat or selection change that
        // runs in there can clear or replace mSelectedEffect.
        if (GetLayersWithSelectedEffects().empty() || !xlights->AbortRender()) {
            return;
        }
    }
    if (mCellRangeSelected) {
        if (shift) {
            if (mRangeEndRow > mRangeStartRow) {
                mRangeEndRow--;
            }
        } else {
            if (mRangeStartRow > mSequenceElements->GetNumberOfTimingRows()) {
                mRangeStartRow--;
                mRangeEndRow--;
            }
        }
        SetRCToolTip();
        UpdateSelectedEffects();
        MakeRowVisible(mRangeEndRow - mSequenceElements->GetNumberOfTimingRows() - 1);
        Draw();
    } else if (!MultipleEffectsSelected() && mSelectedEffect != nullptr && !mSelectedEffect->IsLocked() && mSelectedRow > 0) {
        spdlog::debug("EffectsGrid::MoveSelectedEffectUp moving single effect.");

        EffectLayer* el = mSelectedEffect->GetParentEffectLayer();
        int row = GetLayerRow(el) - 1;
        while (row >= mSequenceElements->GetNumberOfTimingRows()) {
            EffectLayer* new_el = mSequenceElements->GetEffectLayer(row);
            if (new_el != nullptr) {
                if (new_el->GetRangeIsClearMS(mSelectedEffect->GetStartTimeMS(), mSelectedEffect->GetEndTimeMS())) {
                    mSequenceElements->get_undo_mgr().CreateUndoStep();
                    Effect* ef = mSequenceElements->GetCommandExecutor().AddEffect(new_el,
                                                                                   mSelectedEffect->GetEffectName(),
                                                                                   SettingsForMovedEffect(mSelectedEffect, new_el),
                                                                                   mSelectedEffect->GetPaletteAsString(),
                                                                                   mSelectedEffect->GetStartTimeMS(),
                                                                                   mSelectedEffect->GetEndTimeMS(),
                                                                                   EFFECT_SELECTED,
                                                                                   false);
                    if (ef != nullptr) {
                        mSelectedRow = row;
                        mSelectedEffect = ef;
                        el->DeleteSelectedEffects(mSequenceElements->get_undo_mgr());
                        RaiseSelectedEffectChanged(ef, false, true);
                        sendRenderDirtyEvent();
                        MakeRowVisible(mSelectedRow - mSequenceElements->GetNumberOfTimingRows() + 1); // if off bottom
                        MakeRowVisible(mSelectedRow - mSequenceElements->GetNumberOfTimingRows());
                    } else {
                        spdlog::warn("Problem adding effect when moving effect up {}", (const char*)mSelectedEffect->GetEffectName().c_str());
                    }
                    Draw();
                    return;
                }
            }
            row--;
        }
    } else {
        spdlog::debug("EffectsGrid::MoveSelectedEffectUp moving multiple effects.");

        // Find the minimum offset to move all selected effects up, skipping over blocked rows
        int first_model_row = mSequenceElements->GetNumberOfTimingRows();
        int move_offset = 0;
        if (mSequenceElements->GetEffectLayer(first_model_row)->GetSelectedEffectCount() == 0) {
            for (int offset = 1; offset < mSequenceElements->GetRowInformationSize() - first_model_row && move_offset == 0; offset++) {
                bool all_clear = true;
                for (int row = first_model_row + 1; row < mSequenceElements->GetRowInformationSize() && all_clear; row++) {
                    if (mSequenceElements->GetEffectLayer(row)->GetSelectedEffectCount() > 0) {
                        int target_row = row - offset;
                        if (target_row < first_model_row) {
                            all_clear = false;
                            break;
                        }
                        EffectLayer* target_el = mSequenceElements->GetEffectLayer(target_row);
                        int num_eff = mSequenceElements->GetEffectLayer(row)->GetEffectCount();
                        for (int i = 0; i < num_eff && all_clear; ++i) {
                            Effect* eff = mSequenceElements->GetEffectLayer(row)->GetEffect(i);
                            if (eff->GetSelected() && !eff->IsLocked()) {
                                if (!target_el->GetRangeIsClearMS(eff->GetStartTimeMS(), eff->GetEndTimeMS(), true)) {
                                    all_clear = false;
                                }
                            }
                        }
                    }
                }
                if (all_clear) {
                    move_offset = offset;
                }
            }
        }
        if (move_offset > 0) // found a valid offset, so now move them all up
        {
            // Tag all selected effects so we don't move them twice
            ((MainSequencer*)mParent)->TagAllSelectedEffects();

            mSequenceElements->get_undo_mgr().CreateUndoStep();
            int min_source_row = -1;
            for (int row = first_model_row + 1; row < mSequenceElements->GetRowInformationSize(); row++) {
                EffectLayer* el2 = mSequenceElements->GetEffectLayer(row);
                if (mSequenceElements->GetEffectLayer(row)->GetTaggedEffectCount() > 0) {
                    if (min_source_row == -1) min_source_row = row;
                    EffectLayer* el1 = mSequenceElements->GetEffectLayer(row - move_offset);
                    int num_effects = mSequenceElements->GetEffectLayer(row)->GetEffectCount();
                    for (int i = 0; i < num_effects; ++i) {
                        Effect* eff = el2->GetEffect(i);
                        if (eff->GetSelected() && eff->GetTagged() && !eff->IsLocked()) {
                            eff->SetTagged(false);
                            Effect* ef = mSequenceElements->GetCommandExecutor().AddEffect(el1,
                                                                                           eff->GetEffectName(),
                                                                                           SettingsForMovedEffect(eff, el1),
                                                                                           eff->GetPaletteAsString(),
                                                                                           eff->GetStartTimeMS(),
                                                                                           eff->GetEndTimeMS(),
                                                                                           EFFECT_SELECTED,
                                                                                           false);
                            if (ef != nullptr) {
                                mSelectedEffect = ef;
                            } else {
                                spdlog::warn("Error adding effect when moving multiple effects up {}", (const char*)eff->GetEffectName().c_str());
                            }
                        }
                    }
                    mSelectedRow = row;
                    el2->DeleteSelectedEffects(mSequenceElements->get_undo_mgr());
                }
            }
            mCellRangeSelected = false;
            mRangeStartCol = mRangeEndCol = mRangeStartRow = mRangeEndRow = -1;
            if (min_source_row != -1) {
                RaiseSelectedEffectChanged(mSelectedEffect, false);
                MakeRowVisible(min_source_row - first_model_row - move_offset);
            }
            sendRenderDirtyEvent();
            Draw();
        }
    }
}

void EffectsGrid::MoveSelectedEffectDown(bool shift) {
    

    if (mSequenceElements == nullptr)
        return;

    if (mSequenceElements->GetSelectedTimingRow() == -1) {
        mCellRangeSelected = false;
    }
    if (!mCellRangeSelected) {
        // Abort before reading the selection, not after: AbortRender pumps the
        // event loop while it waits, and a key repeat or selection change that
        // runs in there can clear or replace mSelectedEffect.
        if (GetLayersWithSelectedEffects().empty() || !xlights->AbortRender()) {
            return;
        }
    }
    if (mCellRangeSelected) {
        if (shift) {
            if (mRangeEndRow < mSequenceElements->GetRowInformationSize() - 1) {
                ++mRangeEndRow;
            }
        } else {
            if (mRangeStartRow < mSequenceElements->GetRowInformationSize() - 1) {
                ++mRangeStartRow;
                ++mRangeEndRow;
            }
        }
        SetRCToolTip();
        UpdateSelectedEffects();
        MakeRowVisible(mRangeEndRow - mSequenceElements->GetNumberOfTimingRows() + 1);
        Draw();
    } else if (!MultipleEffectsSelected() && mSelectedEffect != nullptr && !mSelectedEffect->IsLocked() && mSelectedRow >= 0) {
        spdlog::debug("EffectsGrid::MoveSelectedEffectDown moving single effect.");

        EffectLayer* el = mSelectedEffect->GetParentEffectLayer();
        int row = GetLayerRow(el);
        if (row < 0) {
            return;
        }
        // Every timing row counts, shown or not, and a mark stays among them
        const bool isMark = row < mSequenceElements->GetNumberOfTimingRows();
        const int notShown = mSequenceElements->GetTotalNumberOfTimingRows() - mSequenceElements->GetNumberOfTimingRows();
        row = (isMark ? mSequenceElements->GetFullTimingRow(row) : row + notShown) + 1;
        const int end = isMark ? mSequenceElements->GetTotalNumberOfTimingRows() : mSequenceElements->GetAllRowInformationSize();
        while (row < end) {
            EffectLayer* new_el = mSequenceElements->GetEffectLayer(mSequenceElements->GetAllRowInformation(row));
            if (new_el != nullptr) {
                if (new_el->GetRangeIsClearMS(mSelectedEffect->GetStartTimeMS(), mSelectedEffect->GetEndTimeMS())) {
                    mSequenceElements->get_undo_mgr().CreateUndoStep();
                    Effect* ef = mSequenceElements->GetCommandExecutor().AddEffect(new_el,
                                                                                   mSelectedEffect->GetEffectName(),
                                                                                   SettingsForMovedEffect(mSelectedEffect, new_el),
                                                                                   mSelectedEffect->GetPaletteAsString(),
                                                                                   mSelectedEffect->GetStartTimeMS(),
                                                                                   mSelectedEffect->GetEndTimeMS(),
                                                                                   EFFECT_SELECTED,
                                                                                   false);
                    if (ef != nullptr) {
                        if (isMark) {
                            ((MainSequencer*)mParent)->ShowTimingTrack(new_el->GetParentElement());
                        }
                        mSelectedRow = GetLayerRow(new_el);
                        mSelectedEffect = ef;
                        el->DeleteSelectedEffects(mSequenceElements->get_undo_mgr());
                        RaiseSelectedEffectChanged(ef, false, true);
                        sendRenderDirtyEvent();
                        if (!isMark) {
                            MakeRowVisible(mSelectedRow - mSequenceElements->GetNumberOfTimingRows()); // if scroll off
                            MakeRowVisible(mSelectedRow - mSequenceElements->GetNumberOfTimingRows() + 1);
                        }
                    } else {
                        spdlog::warn("Error adding effect when moving effects down {}", (const char*)mSelectedEffect->GetEffectName().c_str());
                    }
                    Draw();
                    return;
                }
            }
            ++row;
        }
    } else {
        spdlog::debug("EffectsGrid::MoveSelectedEffectDown moving multiple effects.");

        // Find the minimum offset to move all selected effects down, skipping over blocked rows
        int first_model_row = mSequenceElements->GetNumberOfTimingRows();
        int last_row = mSequenceElements->GetRowInformationSize() - 1;
        int move_offset = 0;
        if (mSequenceElements->GetEffectLayer(last_row)->GetSelectedEffectCount() == 0) {
            for (int offset = 1; offset <= last_row - first_model_row && move_offset == 0; offset++) {
                bool all_clear = true;
                for (int row = last_row - 1; row >= first_model_row && all_clear; row--) {
                    if (mSequenceElements->GetEffectLayer(row)->GetSelectedEffectCount() > 0) {
                        int target_row = row + offset;
                        if (target_row > last_row) {
                            all_clear = false;
                            break;
                        }
                        EffectLayer* target_el = mSequenceElements->GetEffectLayer(target_row);
                        int num_eff = mSequenceElements->GetEffectLayer(row)->GetEffectCount();
                        for (int i = 0; i < num_eff && all_clear; ++i) {
                            Effect* eff = mSequenceElements->GetEffectLayer(row)->GetEffect(i);
                            if (eff->GetSelected() && !eff->IsLocked()) {
                                if (!target_el->GetRangeIsClearMS(eff->GetStartTimeMS(), eff->GetEndTimeMS(), true)) {
                                    all_clear = false;
                                }
                            }
                        }
                    }
                }
                if (all_clear) {
                    move_offset = offset;
                }
            }
        }
        if (move_offset > 0) // found a valid offset, so now move them all down
        {
            // Tag all selected effects so we don't move them twice
            ((MainSequencer*)mParent)->TagAllSelectedEffects();

            mSequenceElements->get_undo_mgr().CreateUndoStep();
            int max_source_row = -1;
            for (int row = last_row; row > first_model_row; row--) {
                EffectLayer* el1 = mSequenceElements->GetEffectLayer(row - 1);
                if (mSequenceElements->GetEffectLayer(row - 1)->GetTaggedEffectCount() > 0) {
                    if (max_source_row == -1) max_source_row = row - 1;
                    EffectLayer* el2 = mSequenceElements->GetEffectLayer(row - 1 + move_offset);
                    int num_effects = mSequenceElements->GetEffectLayer(row - 1)->GetEffectCount();
                    for (int i = 0; i < num_effects; ++i) {
                        Effect* eff = el1->GetEffect(i);
                        if (eff->GetSelected() && eff->GetTagged() && !eff->IsLocked()) {
                            eff->SetTagged(false);
                            Effect* ef = mSequenceElements->GetCommandExecutor().AddEffect(el2,
                                                                                           eff->GetEffectName(),
                                                                                           SettingsForMovedEffect(eff, el2),
                                                                                           eff->GetPaletteAsString(),
                                                                                           eff->GetStartTimeMS(),
                                                                                           eff->GetEndTimeMS(),
                                                                                           EFFECT_SELECTED,
                                                                                           false);
                            if (ef != nullptr) {
                                mSelectedEffect = ef;
                            } else {
                                spdlog::warn("Error adding effect when moving multiple effects down {}", (const char*)eff->GetEffectName().c_str());
                            }
                        }
                    }
                    mSelectedRow = row;
                    el1->DeleteSelectedEffects(mSequenceElements->get_undo_mgr());
                }
            }
            mCellRangeSelected = false;
            mRangeStartCol = mRangeEndCol = mRangeStartRow = mRangeEndRow = -1;
            if (max_source_row != -1) {
                RaiseSelectedEffectChanged(mSelectedEffect, false);
                MakeRowVisible((max_source_row - first_model_row) + move_offset + 1);
                MakeRowVisible((max_source_row - first_model_row) + move_offset);
            }
            sendRenderDirtyEvent();
            Draw();
        }
    }
}

void EffectsGrid::MoveSelectedEffectRight(bool shift, bool control, bool alt) {
    

    if (mSequenceElements == nullptr)
        return; // a sequence must be open

    spdlog::debug("EffectsGrid::MoveSelectedEffectRight.");

    if (mSequenceElements->GetSelectedTimingRow() == -1) {
        mCellRangeSelected = false;
    }

    bool force = false;
    if (mCellRangeSelected) {
        EffectLayer* tel = mSequenceElements->GetVisibleEffectLayer(mSequenceElements->GetSelectedTimingRow());
        Effect* eff1 = tel->GetEffect(mRangeStartCol + 1);
        Effect* eff2 = tel->GetEffect(mRangeEndCol + 1);
        if (eff1 != nullptr && eff2 != nullptr) {
            ++mRangeEndCol;
            if (!shift) {
                ++mRangeStartCol;
            }
            SetRCToolTip();
            UpdateSelectedEffects();
            MakeColVisible(mRangeEndCol);
            Draw();
        }
    } else {
        int by = mSequenceElements->GetMinPeriod();

        bool buttup = false;

        if (control && mSelectedEffect != nullptr && mSequenceElements->GetSelectedTimingRow() >= 0) {
            EffectLayer* tel = mSequenceElements->GetVisibleEffectLayer(mSequenceElements->GetSelectedTimingRow());
            if (tel != nullptr) {
                // Align the end of the whole selection, not just the primary effect's
                int selStart = mSelectedEffect->GetStartTimeMS();
                int selEnd = mSelectedEffect->GetEndTimeMS();
                GetSelectedEffectsTimeRange(selStart, selEnd);
                Effect* teff = tel->GetEffectAtTime(selEnd);
                if (teff != nullptr && (selEnd == teff->GetEndTimeMS())) {
                    teff = tel->GetEffectAtTime(selEnd + 1);
                }
                if (teff == nullptr) {
                    teff = tel->GetEffectAfterTime(selEnd);
                    if (teff == nullptr) {
                        by = mTimeline->GetTimeLength() - selEnd;
                    } else {
                        by = teff->GetStartTimeMS() - selEnd;
                    }
                } else {
                    by = teff->GetEndTimeMS() - selEnd;
                }
                if (!MultipleEffectsSelected() && !shift) {
                    int col = -1;
                    for (int index = 0; index < tel->GetEffectCount(); index++) {
                        Effect* tim_ef = tel->GetEffect(index);
                        if (mSelectedEffect->GetEndTimeMS() >= tim_ef->GetStartTimeMS() && mSelectedEffect->GetEndTimeMS() < tim_ef->GetEndTimeMS()) {
                            col = index;
                            break;
                        }
                    }
                    if (col >= 0) {
                        int effect_length_ms = mSelectedEffect->GetEndTimeMS() - mSelectedEffect->GetStartTimeMS();
                        EffectLayer* el = mSelectedEffect->GetParentEffectLayer();
                        Effect* timing_effect = tel->GetEffect(col);
                        while (timing_effect != nullptr && col < tel->GetEffectCount()) {
                            int new_end_time_ms = timing_effect->GetEndTimeMS();
                            int start_time_for_check = new_end_time_ms - effect_length_ms;
                            if (start_time_for_check < mSelectedEffect->GetEndTimeMS()) {
                                start_time_for_check = mSelectedEffect->GetEndTimeMS();
                            }
                            if (el->GetRangeIsClearMS(start_time_for_check, new_end_time_ms)) {
                                by = timing_effect->GetEndTimeMS() - mSelectedEffect->GetEndTimeMS();
                                force = true;
                                break;
                            }
                            ++col;
                            if (col < tel->GetEffectCount()) {
                                timing_effect = tel->GetEffect(col);
                            }
                        }
                    }
                }
            }
        } else {
            buttup = true;
        }

        mSequenceElements->get_undo_mgr().CreateUndoStep();
        mSequenceElements->get_undo_mgr().SetCaptureUndo(true);
        BeginLivePreview();
        if (control && shift) {
            if (buttup) {
                ButtUpStretchMultipleEffects(true);
            } else {
                StretchMultipleEffectsByTime(by);
            }
        } else if (control) {
            if (buttup) {
                ButtUpResizeMoveMultipleEffects(true);
            } else {
                ResizeMoveMultipleEffectsByTime(by, force);
            }
        } else {
            ResizeMoveMultipleEffectsByTime(by, force);
        }
        EndLivePreview();
        mSequenceElements->get_undo_mgr().SetCaptureUndo(false);

        // None of the resize/stretch helpers above notify the effect panel (they only
        // touch effect timing, not selection). A Moving Head effect with "Link end
        // position to next Moving Head effect" checked needs to know its end time moved,
        // since that changes which effect is now "next" -- refresh it same as a mouse
        // drag does.
        if (mSelectedEffect != nullptr &&
            mSelectedEffect->GetSettings().Get("E_CHECKBOX_MHLinkToNext", "") == "1") {
            RaiseSelectedEffectChanged(mSelectedEffect, false);
        }

        sendRenderDirtyEvent();
        Draw();
    }
}

void EffectsGrid::MoveSelectedEffectLeft(bool shift, bool control, bool alt) {
    

    if (mSequenceElements == nullptr)
        return;

    spdlog::debug("EffectsGrid::MoveSelectedEffectLeft.");

    if (mSequenceElements->GetSelectedTimingRow() == -1) {
        mCellRangeSelected = false;
    }

    bool force = false;
    if (mCellRangeSelected) {
        EffectLayer* tel = mSequenceElements->GetVisibleEffectLayer(mSequenceElements->GetSelectedTimingRow());
        Effect* eff = tel->GetEffect(mRangeEndCol - 1);
        if (eff != nullptr) {
            if (shift) {
                if (mRangeEndCol > mRangeStartCol) {
                    mRangeEndCol--;
                }
            } else if (mRangeStartCol > 0) {
                mRangeStartCol--;
                mRangeEndCol--;
            }
            SetRCToolTip();
            UpdateSelectedEffects();
            MakeColVisible(mRangeStartCol);
            Draw();
        }
    } else {
        int by = -1 * mSequenceElements->GetMinPeriod();
        bool buttup = false;

        if (control && mSelectedEffect != nullptr && mSequenceElements->GetSelectedTimingRow() >= 0) {
            EffectLayer* tel = mSequenceElements->GetVisibleEffectLayer(mSequenceElements->GetSelectedTimingRow());
            if (tel != nullptr) {
                // Align the start of the whole selection, not just the primary effect's
                int selStart = mSelectedEffect->GetStartTimeMS();
                int selEnd = mSelectedEffect->GetEndTimeMS();
                GetSelectedEffectsTimeRange(selStart, selEnd);
                Effect* teff = tel->GetEffectAtTime(selStart);
                if (teff != nullptr && (selStart == teff->GetStartTimeMS())) {
                    teff = tel->GetEffectAtTime(selStart - 1);
                }
                if (teff == nullptr) {
                    teff = tel->GetEffectBeforeTime(selStart);
                    if (teff == nullptr) {
                        by = -1 * selStart;
                    } else {
                        by = -1 * (selStart - teff->GetEndTimeMS());
                    }
                } else {
                    by = -1 * (selStart - teff->GetStartTimeMS());
                }
                if (!MultipleEffectsSelected() && !shift) {
                    int col = -1;
                    for (int index = 0; index < tel->GetEffectCount(); index++) {
                        Effect* tim_ef = tel->GetEffect(index);
                        if (mSelectedEffect->GetStartTimeMS() == tim_ef->GetStartTimeMS() && mSelectedEffect->GetStartTimeMS() < tim_ef->GetEndTimeMS()) {
                            col = index - 1;
                            break;
                        } else if (mSelectedEffect->GetStartTimeMS() > tim_ef->GetStartTimeMS() && mSelectedEffect->GetStartTimeMS() < tim_ef->GetEndTimeMS()) {
                            col = index;
                            break;
                        }
                    }
                    if (col >= 0) {
                        int effect_length_ms = mSelectedEffect->GetEndTimeMS() - mSelectedEffect->GetStartTimeMS();
                        EffectLayer* el = mSelectedEffect->GetParentEffectLayer();
                        Effect* timing_effect = tel->GetEffect(col);
                        while (timing_effect != nullptr && col >= 0) {
                            int new_end_time_ms = timing_effect->GetStartTimeMS() + effect_length_ms;
                            int end_time_for_check = new_end_time_ms;
                            if (end_time_for_check > mSelectedEffect->GetStartTimeMS()) {
                                end_time_for_check = mSelectedEffect->GetStartTimeMS();
                            }
                            if (el->GetRangeIsClearMS(timing_effect->GetStartTimeMS(), end_time_for_check)) {
                                by = timing_effect->GetStartTimeMS() - mSelectedEffect->GetStartTimeMS();
                                force = true;
                                break;
                            }
                            col--;
                            if (col >= 0) {
                                timing_effect = tel->GetEffect(col);
                            }
                        }
                    }
                }
            }
        }

        else {
            buttup = true;
        }

        mSequenceElements->get_undo_mgr().CreateUndoStep();
        mSequenceElements->get_undo_mgr().SetCaptureUndo(true);
        BeginLivePreview();
        if (control && shift) {
            if (buttup) {
                ButtUpStretchMultipleEffects(false);
            } else {
                StretchMultipleEffectsByTime(by);
            }
        } else if (control) {
            if (buttup) {
                ButtUpResizeMoveMultipleEffects(false);
            } else {
                ResizeMoveMultipleEffectsByTime(by, force);
            }
        } else {
            ResizeMoveMultipleEffectsByTime(by, force);
        }
        EndLivePreview();
        mSequenceElements->get_undo_mgr().SetCaptureUndo(false);

        // See the matching comment in MoveSelectedEffectRight: a Moving Head effect
        // linked to the next one needs the panel refreshed after its timing moves.
        if (mSelectedEffect != nullptr &&
            mSelectedEffect->GetSettings().Get("E_CHECKBOX_MHLinkToNext", "") == "1") {
            RaiseSelectedEffectChanged(mSelectedEffect, false);
        }

        Draw();
        sendRenderDirtyEvent();
    }
}

std::list<Effect*> EffectsGrid::GetSelectedEffects() const {
    std::list<Effect*> res;

    for (int i = 0; i < mSequenceElements->GetAllRowInformationSize(); i++) {
        EffectLayer* el = mSequenceElements->GetEffectLayer(mSequenceElements->GetAllRowInformation(i));

        for (int x = 0; x < el->GetEffectCount(); x++) {
            Effect* ef = el->GetEffect(x);
            if (ef->GetSelected() != EFFECT_NOT_SELECTED) {
                res.push_back(ef);
            }
        }
    }

    return res;
}

void EffectsGrid::LockEffects(bool lock) {
    if (mSequenceElements == nullptr)
        return;

    if (mSelectedEffect != nullptr || AtLeastOneEffectSelected()) {
        auto efs = GetSelectedEffects();
        // add in the selected effect if we didnt get it
        if (mSelectedEffect != nullptr) {
            bool found = false;
            for (auto it = efs.begin(); it != efs.end(); ++it) {
                if ((*it) == mSelectedEffect) {
                    found = true;
                    break;
                }
            }

            if (!found) {
                efs.push_back(mSelectedEffect);
            }
        }

        if (efs.size() > 0) {
            mSequenceElements->get_undo_mgr().CreateUndoStep();
            auto& exec = mSequenceElements->GetCommandExecutor();
            for (auto it = efs.begin(); it != efs.end(); ++it) {
                exec.SetEffectLocked(*it, lock);
            }
        }
    }
}

void EffectsGrid::DisableRenderEffects(bool disable) {
    if (mSequenceElements == nullptr)
        return;

    if (mSelectedEffect != nullptr || AtLeastOneEffectSelected()) {
        auto efs = GetSelectedEffects();
        // add in the selected effect if we didnt get it
        if (mSelectedEffect != nullptr) {
            bool found = false;
            for (auto it = efs.begin(); it != efs.end(); ++it) {
                if ((*it) == mSelectedEffect) {
                    found = true;
                    break;
                }
            }

            if (!found) {
                efs.push_back(mSelectedEffect);
            }
        }

        if (efs.size() > 0) {
            auto& exec = mSequenceElements->GetCommandExecutor();
            for (auto it = efs.begin(); it != efs.end(); ++it) {
                exec.SetEffectRenderDisabled(*it, disable, false);
            }
        }
    }
}

void EffectsGrid::EnDisableSelectedModelWithRefresh(int iOverrideState) {
    if (EnDisableSelectedModel(iOverrideState)) {
        //
        // refresh the Sequencer Grid
        //
        wxCommandEvent eventForceRefresh(EVT_FORCE_SEQUENCER_REFRESH);
        wxPostEvent(GetParent(), eventForceRefresh);
    }
}

bool EffectsGrid::EnDisableSelectedModel(int iOverrideState) {
    // iOverrideState : -1 = flip models disabled state, 1 = disable, 0 = enable)
    // if iOverrideState = -1 then flip current state of model, otherwise use iOverrideState value to set the disabled state

    bool bNeedRefresh = false;

    SetCursor(wxCURSOR_WAIT);

    int row1 = GetStartRow();
    int row2 = GetEndRow();

    if (row1 == -1)
        row1 = row2 = mSelectedRow;

    if (row1 != -1) {
        EffectLayer* el = nullptr;
        Element* element = nullptr;

        wxASSERT(iOverrideState >= -1 && iOverrideState <= 1);

        if ((el = mSequenceElements->GetEffectLayer(row1)) != nullptr)
            if ((element = el->GetParentElement()) != nullptr) {
                //
                // take flipped (disabled) state of first item so it can be applied to every item that is selected
                //
                bool bAmIDisabledNow = (iOverrideState == -1 ? !element->IsRenderDisabled() : iOverrideState == 1);

                for (int row = row1; row <= row2; row++) {
                    if ((el = mSequenceElements->GetEffectLayer(row)) != nullptr)
                        if ((element = el->GetParentElement()) != nullptr) {
                            ElementEdits::SetRenderDisabled(*mSequenceElements, element, bAmIDisabledNow, false);
                            bNeedRefresh = true;
                        }
                }
            }
    }
    SetCursor(wxCURSOR_ARROW);

    return bNeedRefresh;
}

void EffectsGrid::EnDisableRenderEffectsWithRefresh(int iOverrideState) {
    if (EnDisableRenderEffects(iOverrideState)) {
        //
        // refresh the Sequencer Grid
        //
        wxCommandEvent eventForceRefresh(EVT_FORCE_SEQUENCER_REFRESH);
        wxPostEvent(GetParent(), eventForceRefresh);
    }
}

bool EffectsGrid::EnDisableRenderEffects(int iOverrideState) {
    bool bNeedRefresh = false;

    if (mSequenceElements == nullptr)
        return bNeedRefresh;

    if (mSelectedEffect != nullptr || AtLeastOneEffectSelected()) {
        auto efs = GetSelectedEffects();
        // add in the selected effect if we didnt get it
        if (mSelectedEffect != nullptr) {
            bool found = false;
            for (auto it = efs.begin(); it != efs.end(); ++it) {
                if ((*it) == mSelectedEffect) {
                    found = true;
                    break;
                }
            }

            if (!found) {
                efs.push_back(mSelectedEffect);
            }
        }

        if (efs.size() > 0) {
            wxASSERT(iOverrideState >= -1 && iOverrideState <= 1);

            //
            // take flipped (disabled) state of first item and apply to every item in the list
            //
            bool bAmIDisabledNow = (iOverrideState == -1 ? !(*efs.begin())->IsEffectRenderDisabled() : iOverrideState == 1);

            auto& exec = mSequenceElements->GetCommandExecutor();
            for (auto it = efs.begin(); it != efs.end(); ++it) {
                exec.SetEffectRenderDisabled(*it, bAmIDisabledNow, false);
            }
            bNeedRefresh = true;
        }
    }
    return bNeedRefresh;
}

void EffectsGrid::EnDisableSelectedModelOrEffectsWithRefresh(int iOverrideState) {
    if (EnDisableSelectedModelOrEffects(iOverrideState)) {
        //
        // refresh the Sequencer Grid
        //
        wxCommandEvent eventForceRefresh(EVT_FORCE_SEQUENCER_REFRESH);
        wxPostEvent(GetParent(), eventForceRefresh);
    }
}

bool EffectsGrid::EnDisableSelectedModelOrEffects(int iOverrideState) {
    bool bNeedRefresh = false;
    //
    // process endis effects first
    // will return true if effects were enabled or disabled
    // will return false if no effects were selected
    //      when false (no effects were selected) call endis model

    bNeedRefresh = EnDisableRenderEffects(iOverrideState);

    if (bNeedRefresh == false) {
        bNeedRefresh = EnDisableSelectedModel(iOverrideState);
    }

    return bNeedRefresh;
}

void EffectsGrid::ResetEffect() {
    if (mSequenceElements == nullptr)
        return;
    if (mSelectedEffect == nullptr)
        return;

    // The reset reaches the effect through the settings panel, whose next
    // change records the effect's complete previous state as its own step.
    xLightsApp::GetFrame()->EndPanelEditBurst();
    xLightsApp::GetFrame()->ResetPanelDefaultSettings(mSelectedEffect->GetEffectName(), nullptr, false);
    xLightsApp::GetFrame()->SavePanelsOnceEnabled(mSelectedEffect);
}

void EffectsGrid::SetEffectsDescription() {
    if (mSequenceElements == nullptr)
        return;

    bool oktocont = true;
    if (mSelectedEffect != nullptr || AtLeastOneEffectSelected()) {
        auto efs = GetSelectedEffects();
        // add in the selected effect if we didnt get it
        if (mSelectedEffect != nullptr) {
            bool found = false;
            for (auto it = efs.begin(); it != efs.end(); ++it) {
                if ((*it) == mSelectedEffect) {
                    found = true;
                    break;
                }
            }

            if (!found) {
                efs.push_back(mSelectedEffect);
            }
        }

        // check if any have a different description
        wxString description = "";
        SettingsMap& sm = efs.front()->GetSettings();
        if (sm.Contains("X_Effect_Description")) {
            description = sm["X_Effect_Description"];
        }

        for (auto it = efs.begin(); it != efs.end(); ++it) {
            SettingsMap& sma = (*it)->GetSettings();
            wxString thisdescription = "";
            if (sma.Contains("X_Effect_Description")) {
                thisdescription = sma["X_Effect_Description"];
            }

            if (description != thisdescription) {
                if (wxMessageBox("Effects already have differing descriptions. Are you sure you want to change them all to the same value", "Overwrite description", wxYES_NO) == wxYES) {
                    if (description == "")
                        description = thisdescription;
                    break;
                } else {
                    oktocont = false;
                    break;
                }
            }
        }

        if (oktocont && efs.size() > 0) {
            wxTextEntryDialog dlg(this, "Enter a description to associate with this effect", "Description", description);
            OptimiseDialogPosition(&dlg);
            if (dlg.ShowModal() == wxID_OK) {
                mSequenceElements->get_undo_mgr().CreateUndoStep();
                description = dlg.GetValue();

                auto& exec = mSequenceElements->GetCommandExecutor();
                for (auto it = efs.begin(); it != efs.end(); ++it) {
                    if (description == "" && (*it)->GetSettings().Contains("X_Effect_Description")) {
                        exec.SetEffectSetting(*it, "X_Effect_Description", std::nullopt, false);
                    } else if (description != "") {
                        exec.SetEffectSetting(*it, "X_Effect_Description", description.ToStdString(), false);
                    }
                }
            }
        }
    }
}

void EffectsGrid::SetEffectsTiming() {
    if (mSequenceElements == nullptr ||
        mSelectedEffect == nullptr ||
        MultipleEffectsSelected() ||
        (mSelectedEffect != nullptr && mSelectedEffect->IsLocked())) {
        return;
    }

    EffectLayer* el = mSelectedEffect->GetParentEffectLayer();

    if (el->IsFixedTimingLayer())
        return;

    EffectTimingDialog dlg(this, mSelectedEffect, el, mTimeline->GetTimeFrequency(), mTimeline->GetSequenceEnd());
    OptimiseDialogPosition(&dlg);
    if (dlg.ShowModal() == wxID_OK) {
        mSequenceElements->get_undo_mgr().CreateUndoStep();

        mSequenceElements->GetCommandExecutor().MoveEffect(mSelectedEffect, dlg.GetStartTime(), dlg.GetEndTime(), false);
        ForceRefresh();
    }
}

void EffectsGrid::DeleteSelectedEffects() {
    if (mSequenceElements == nullptr) {
        return;
    }

    mSequenceElements->get_undo_mgr().CreateUndoStep();
    for (int i = 0; i < mSequenceElements->GetAllRowInformationSize(); i++) {
        Element* element = mSequenceElements->GetAllRowInformation(i)->element;
        EffectLayer* el = mSequenceElements->GetEffectLayer(mSequenceElements->GetAllRowInformation(i));
        int start = 99999999;
        int end = -1;
        for (int x = 0; x < el->GetEffectCount(); x++) {
            Effect* ef = el->GetEffect(x);
            if (ef->GetSelected() != EFFECT_NOT_SELECTED && !ef->IsLocked() && !el->IsFixedTimingLayer()) {
                if (ef->GetStartTimeMS() < start) {
                    start = ef->GetStartTimeMS();
                }
                if (ef->GetEndTimeMS() > end) {
                    end = ef->GetEndTimeMS();
                }
            }
        }
        if (end > 0) {
            RenderCommandEvent event(element->GetModelName(), start, end, true, true);
            wxPostEvent(mParent, event);
            el->DeleteSelectedEffects(mSequenceElements->get_undo_mgr());
        }
    }
    UnselectEffect();
    mSelectedEffect = nullptr;
    _rightClickEffect = nullptr;
    mSelectedRow = -1;
    mResizing = false;
    mDragging = false;
    DropMarquee();
    mEffectLayer = nullptr;
    mResizeEffectIndex = -1;
    ForceRefresh();

    // we need to update the row headings due to the effect indicator and this might be the last effect on the model
    wxCommandEvent eventRowHeaderChanged(EVT_ROW_HEADINGS_CHANGED);
    wxPostEvent(this, eventRowHeaderChanged);
}

void EffectsGrid::AlignSelectedEffects(EFF_ALIGN_MODE align_mode) {
    

    // TODO :  Fix so that rendering occurs where effects used to exist and their new location
    if (mSequenceElements == nullptr || mSelectedEffect == nullptr) {
        return;
    }

    spdlog::debug("EffectsGrid::AlignSelectedEffects.");

    int sel_eff_start = mSelectedEffect->GetStartTimeMS();
    int sel_eff_end = mSelectedEffect->GetEndTimeMS();
    int sel_eff_center = 0;
    if (align_mode == ALIGN_CENTERPOINTS) {
        sel_eff_center = sel_eff_end - sel_eff_start;
        if (sel_eff_center < mSequenceElements->GetMinPeriod()) {
            sel_eff_center = sel_eff_start;
        } else {
            sel_eff_center = sel_eff_start + sel_eff_center / 2;
        }
    }
    mSequenceElements->get_undo_mgr().CreateUndoStep();
    int rows_to_process = mSequenceElements->GetRowInformationSize();
    std::vector<bool> reserved;
    int first_model_row = mSequenceElements->GetNumberOfTimingRows();
    for (int i = first_model_row; i < rows_to_process; i++) {
        Element* element = mSequenceElements->GetRowInformation(i)->element;
        EffectLayer* el = mSequenceElements->GetEffectLayer(i);
        for (int x = 0; x < el->GetEffectCount(); x++) {
            Effect* ef = el->GetEffect(x);
            if (ef->GetSelected() != EFFECT_NOT_SELECTED && !ef->IsLocked() && !el->IsFixedTimingLayer()) {
                int align_start, align_end, align_delta;
                if (align_mode == ALIGN_START_TIMES) {
                    align_start = sel_eff_start;
                    if (ef->GetEndTimeMS() > sel_eff_start) {
                        align_end = ef->GetEndTimeMS();
                    } else {
                        align_delta = align_start - ef->GetStartTimeMS();
                        align_end = ef->GetEndTimeMS() + align_delta;
                    }
                } else if (align_mode == ALIGN_END_TIMES) {
                    align_end = sel_eff_end;
                    if (ef->GetStartTimeMS() < sel_eff_end) {
                        align_start = ef->GetStartTimeMS();
                    } else {
                        align_delta = align_end - ef->GetEndTimeMS();
                        align_start = ef->GetStartTimeMS() + align_delta;
                    }
                } else if (align_mode == ALIGN_BOTH_TIMES) {
                    align_start = sel_eff_start;
                    align_end = sel_eff_end;
                } else if (align_mode == ALIGN_CENTERPOINTS) {
                    int eff_center = ef->GetEndTimeMS() - ef->GetStartTimeMS();
                    if (eff_center < mSequenceElements->GetMinPeriod()) {
                        eff_center = ef->GetStartTimeMS();
                    } else {
                        eff_center = ef->GetStartTimeMS() + eff_center / 2;
                    }
                    align_delta = sel_eff_center - eff_center;
                    align_start = ef->GetStartTimeMS() + align_delta;
                    align_end = ef->GetEndTimeMS() + align_delta;
                } else if (align_mode == ALIGN_MATCH_DURATION) {
                    align_delta = sel_eff_end - sel_eff_start;
                    align_start = ef->GetStartTimeMS();
                    align_end = align_start + align_delta;
                } else if (align_mode == ALIGN_START_TIMES_SHIFT) {
                    align_start = sel_eff_start;
                    align_delta = align_start - ef->GetStartTimeMS();
                    align_end = ef->GetEndTimeMS() + align_delta;
                } else if (align_mode == ALIGN_END_TIMES_SHIFT) {
                    align_end = sel_eff_end;
                    align_delta = align_end - ef->GetEndTimeMS();
                    align_start = ef->GetStartTimeMS() + align_delta;
                } else {
                    return;
                }
                if (align_start < 0) {
                    align_start = 0;
                }

                // adjust times so effect doesn't block himself
                bool all_clear = false;
                int str_time_for_check = align_start;
                int end_time_for_check = align_end;
                if (align_mode == ALIGN_BOTH_TIMES) {
                    if (align_start < ef->GetStartTimeMS() && align_end > ef->GetEndTimeMS()) {
                        if (el->GetRangeIsClearMS(align_start, ef->GetStartTimeMS()) &&
                            el->GetRangeIsClearMS(ef->GetEndTimeMS(), align_end)) {
                            all_clear = true;
                        }
                    }
                }
                if (!all_clear) {
                    if (align_start >= ef->GetStartTimeMS() && align_end <= ef->GetEndTimeMS()) {
                        all_clear = true;
                    } else {
                        // time for check excludes the time of the effect we are adjusting
                        // otherwise the check for a clash always fails
                        if (align_end > ef->GetStartTimeMS() && align_end <= ef->GetEndTimeMS()) {
                            end_time_for_check = std::min(mSelectedEffect->GetEndTimeMS(), ef->GetStartTimeMS());
                        } else if (align_start >= ef->GetStartTimeMS() && align_start < ef->GetEndTimeMS()) {
                            str_time_for_check = std::max(mSelectedEffect->GetStartTimeMS(), ef->GetEndTimeMS());
                        }
                    }
                }

                if (all_clear || el->GetRangeIsClearMS(str_time_for_check, end_time_for_check)) {
                    if (!ef->IsLocked() && !el->IsFixedTimingLayer()) {
                        mSequenceElements->GetCommandExecutor().MoveEffect(ef, align_start, align_end);
                    }
                } else if (mSequenceElements->GetRowInformation(i)->nodeIndex != -1) {
                    std::string name = ef->GetEffectName();
                    std::string settings = ef->GetSettingsAsString();
                    std::string palette = ef->GetPaletteAsString();
                    auto& exec = mSequenceElements->GetCommandExecutor();
                    bool wasSelectedEffect = (ef == mSelectedEffect);
                    exec.DeleteEffect(ef);
                    if (wasSelectedEffect) {
                        mSelectedEffect = nullptr;
                    }
                    EffectLayer* new_el = EffectsGrid::FindOpenLayer(element, align_start, align_end);
                    element->SetCollapsed(false);
                    exec.AddEffect(new_el, name, settings, palette, align_start, align_end, EFFECT_NOT_SELECTED, false);
                    mSequenceElements->PopulateRowInformation();
                    rows_to_process = mSequenceElements->GetRowInformationSize();
                    x--; // need to reprocess this index since effect was added.
                }
            }
        }
    }
    sendRenderDirtyEvent();
    xlights->DoForceSequencerRefresh();
}

void EffectsGrid::CloseGap() {
    int sel_eff_start = mSelectedEffect->GetStartTimeMS();
    int sel_eff_end = mSelectedEffect->GetEndTimeMS();

    std::vector<std::tuple<Effect*, int, int>> selectedEffects;

    for (int i = 0; i < mSequenceElements->GetAllRowInformationSize(); i++) {
        auto* el = mSequenceElements->GetEffectLayer(mSequenceElements->GetAllRowInformation(i));
        for (auto* ef : el->GetEffects()) {
            if (ef->GetSelected() != EFFECT_NOT_SELECTED) {
                auto const st = ef->GetStartTimeMS();
                auto const end = ef->GetEndTimeMS();
                selectedEffects.emplace_back(ef, st, end);
            }
        }
    }

    std::sort(selectedEffects.begin(), selectedEffects.end(),
              [](const std::tuple<Effect*, int, int>& a, const std::tuple<Effect*, int, int>& b) {
                  return std::get<1>(a) < std::get<1>(b);
              });

    size_t selectedIndex = 0;
    for (size_t i = 0; i < selectedEffects.size(); i++) {
        if (std::get<0>(selectedEffects[i]) == mSelectedEffect) {
            selectedIndex = i;
            break;
        }
    }

    mSequenceElements->get_undo_mgr().CreateUndoStep();
    for (int i = selectedIndex - 1; i >= 0; i--) {
        Effect* ef = std::get<0>(selectedEffects[i]);
        int originalStart = std::get<1>(selectedEffects[i]);
        int originalEnd = std::get<2>(selectedEffects[i]);

        if (ef->IsLocked()) {
            continue;
        }

        int nextEffectStart = (i == (int)(selectedIndex - 1)) ? sel_eff_start : std::get<0>(selectedEffects[i + 1])->GetStartTimeMS();
        int gap = nextEffectStart - originalEnd;

        if (gap > 0) {
            mSequenceElements->GetCommandExecutor().MoveEffect(ef, originalStart + gap, originalEnd + gap);
        }
    }

    int lastUnlockedEndTime = sel_eff_end;

    for (size_t i = selectedIndex + 1; i < selectedEffects.size(); i++) {
        Effect* ef = std::get<0>(selectedEffects[i]);
        int originalStart = std::get<1>(selectedEffects[i]);
        int originalEnd = std::get<2>(selectedEffects[i]);

        if (ef->IsLocked()) {
            lastUnlockedEndTime = originalEnd;
            continue;
        }

        int gap = originalStart - lastUnlockedEndTime;

        if (gap > 0) {
            mSequenceElements->GetCommandExecutor().MoveEffect(ef, originalStart - gap, originalEnd - gap);
        }

        lastUnlockedEndTime = ef->GetEndTimeMS();
    }

    sendRenderDirtyEvent();
    xlights->DoForceSequencerRefresh();
}

void EffectsGrid::AlignSelectedEffectsToTimingMark() {
    auto* timing = GetActiveTimingElement();
    if (nullptr == timing) {
        return;
    }
    auto* tel = timing->GetEffectLayer(0);
    if (nullptr == tel) {
        return;
    }
    auto GetClosestMark = [&tel](int const timeMS) {
        int closest = std::numeric_limits<int>::max();
        int closest_MS = std::numeric_limits<int>::max();
        for (int index = 0; index < tel->GetEffectCount(); index++) {
            auto* tim_ef = tel->GetEffect(index);
            auto const time_ms_st = std::abs(timeMS - tim_ef->GetStartTimeMS());
            if (time_ms_st < closest) {
                closest = time_ms_st;
                closest_MS = tim_ef->GetStartTimeMS();
            }
            auto const time_ms_end = std::abs(timeMS - tim_ef->GetEndTimeMS());
            if (time_ms_end < closest) {
                closest = time_ms_end;
                closest_MS = tim_ef->GetEndTimeMS();
            }
        }
        return closest_MS;
    };
    // returns the timing mark boundaries immediately at/before and after timeMS
    auto GetSurroundingMarks = [&tel](int const timeMS) {
        int prev = std::numeric_limits<int>::min();
        int next = std::numeric_limits<int>::max();
        for (int index = 0; index < tel->GetEffectCount(); index++) {
            auto* tim_ef = tel->GetEffect(index);
            for (int boundary : { tim_ef->GetStartTimeMS(), tim_ef->GetEndTimeMS() }) {
                if (boundary <= timeMS && boundary > prev) {
                    prev = boundary;
                }
                if (boundary > timeMS && boundary < next) {
                    next = boundary;
                }
            }
        }
        return std::make_pair(prev, next);
    };
    // true if any effect other than self overlaps [t1MS, t2MS). HitTestEffectBetweenTime
    // is not usable here as it misses effects that span the range without a boundary in it (#6652)
    auto RangeOccupied = [](EffectLayer* layer, Effect* self, int t1MS, int t2MS) {
        for (auto* other : layer->GetEffects()) {
            if (other != self && other->GetStartTimeMS() < t2MS && other->GetEndTimeMS() > t1MS) {
                return true;
            }
        }
        return false;
    };
    mSequenceElements->get_undo_mgr().CreateUndoStep();
    for (int i = 0; i < mSequenceElements->GetAllRowInformationSize(); i++) {
        auto* el = mSequenceElements->GetEffectLayer(mSequenceElements->GetAllRowInformation(i));
        for (int k = 0; k < 20; k++) {//crappy recursion
            bool moved{ false };
            for (auto* ef : el->GetEffects()) {
                if ((ef->GetSelected() != EFFECT_NOT_SELECTED) && !ef->IsLocked() && !el->IsFixedTimingLayer()) {
                    auto const st = ef->GetStartTimeMS();
                    auto const end = ef->GetEndTimeMS();
                    auto closest_st = GetClosestMark(st);
                    auto closest_end = GetClosestMark(end);
                    if (closest_st == std::numeric_limits<int>::max() ||
                        closest_end == std::numeric_limits<int>::max()) {
                        continue;
                    }
                    if (closest_st == closest_end) {
                        // both ends are nearest the same mark, so snapping each end to its
                        // closest mark would collapse the effect. Snap to the timing cell
                        // around the effect's midpoint instead of doing nothing (#6659)
                        auto const [cell_st, cell_end] = GetSurroundingMarks((st + end) / 2);
                        if (cell_st == std::numeric_limits<int>::min() ||
                            cell_end == std::numeric_limits<int>::max()) {
                            continue; // effect is before the first or after the last mark
                        }
                        closest_st = cell_st;
                        closest_end = cell_end;
                    }
                    if (closest_st == st && closest_end == end) { // skip if nothing changed
                        continue;
                    }
                    // only a move that expands the effect can collide with a neighbour
                    auto const has_pre = closest_st < st && RangeOccupied(el, ef, closest_st, st);
                    auto const has_post = closest_end > end && RangeOccupied(el, ef, end, closest_end);
                    if (has_pre && has_post) { // skip if another effect in the way
                        continue;
                    }
                    int new_st = st;
                    int new_end = end;
                    if (!has_pre && closest_st != st) {
                        new_st = closest_st;
                        moved = true;
                    }
                    if (!has_post && closest_end != end) {
                        new_end = closest_end;
                        moved = true;
                    }
                    if (new_st != st || new_end != end) {
                        mSequenceElements->GetCommandExecutor().MoveEffect(ef, new_st, new_end);
                    }
                }
            }
            if (!moved) {
                break;
            }
        }
    }

    sendRenderDirtyEvent();
}

bool EffectsGrid::PapagayoEffectsSelected() const {
    for (int i = 0; i < (int)mSequenceElements->GetVisibleRowInformationSize(); i++) {
        EffectLayer* el = mSequenceElements->GetVisibleEffectLayer(i);
        if (el && el->GetParentElement()->GetType() == ElementType::ELEMENT_TYPE_TIMING) {
            if (el->GetParentElement()->GetEffectLayerCount() > 1) {
                if (el->GetSelectedEffectCount() > 0) {
                    return true;
                }
            }
        }
    }
    return false;
}

bool EffectsGrid::AtLeastOneEffectSelected() const {
    for (int i = 0; i < mSequenceElements->GetAllRowInformationSize(); i++) {
        EffectLayer* el = mSequenceElements->GetEffectLayer(mSequenceElements->GetAllRowInformation(i));
        if (el->GetSelectedEffectCount() > 0) {
            return true;
        }
    }
    return false;
}

std::set<EffectLayer*> EffectsGrid::GetLayersWithSelectedEffects() const {
    std::set<EffectLayer*> layers;
    for (int i = 0; i < mSequenceElements->GetAllRowInformationSize(); i++) {
        EffectLayer* el = mSequenceElements->GetEffectLayer(mSequenceElements->GetAllRowInformation(i));
        if (el && (el->GetSelectedEffectCount() > 0)) {
            layers.insert(el);
        }
    }
    return layers;
}

bool EffectsGrid::MultipleEffectsSelected() const {
    int count = 0;
    for (auto layer : GetLayersWithSelectedEffects()) {
        count += layer->GetSelectedEffectCount();
        if (count > 1) {
            return true;
        }
    }
    return false;
}

bool EffectsGrid::GetSelectedEffectsTimeRange(int& startMS, int& endMS) const {
    bool found = false;
    for (auto layer : GetLayersWithSelectedEffects()) {
        for (int i = 0; i < layer->GetEffectCount(); i++) {
            Effect* eff = layer->GetEffect(i);
            if (eff->GetSelected() == EFFECT_NOT_SELECTED) {
                continue;
            }
            if (!found) {
                startMS = eff->GetStartTimeMS();
                endMS = eff->GetEndTimeMS();
                found = true;
            } else {
                startMS = std::min(startMS, eff->GetStartTimeMS());
                endMS = std::max(endMS, eff->GetEndTimeMS());
            }
        }
    }
    return found;
}

bool EffectsGrid::OneCellSelected() {
    if (mCellRangeSelected) {
        if (mRangeStartCol == mRangeEndCol && mRangeStartRow == mRangeEndRow) {
            mDropRow = mSequenceElements->GetVisibleRow(mRangeStartRow);
            return true;
        }
    }
    return false;
}

bool EffectsGrid::ScrollToDropRow() {
    const int row = mSequenceElements->GetRowFromVisibleRow(mDropRow);
    const int modelRow = row - mSequenceElements->GetNumberOfTimingRows();
    if (modelRow >= 0 && row < mSequenceElements->GetRowInformationSize()) {
        // Scrolling moves mDropRow along
        MakeRowVisible(modelRow + 1); // if off bottom
        MakeRowVisible(modelRow);
    }
    return mDropRow >= 0 && mSequenceElements->GetVisibleRowInformation(mDropRow) != nullptr;
}

Effect* EffectsGrid::OldPaste(const wxString& data, const wxString& pasteDataVersion) {
    

    Effect* res = nullptr;

    if (mSequenceElements == nullptr)
        return res;

    spdlog::debug("EffectsGrid::OldPaste.");

    bool paste_by_cell = ((MainSequencer*)mParent)->PasteByCellActive();
    ((MainSequencer*)mParent)->PanelRowHeadings->SetCanPaste(false);
    if (mPartialCellSelected || OneCellSelected()) {
        if (!ScrollToDropRow()) {
            return res;
        }
        wxArrayString all_efdata = wxSplit(data, '\n');
        if (all_efdata.size() == 0) {
            return res;
        }
        if (all_efdata.size() > 2) // multi-effect paste
        {
            wxArrayString eff1data = wxSplit(all_efdata[0], '\t');
            if (eff1data.size() < 7) {
                // this code assumes at least 7 so dont go there
                wxASSERT(false);
            } else {
                int column_start_time = wxAtoi(eff1data[6]);
                int drop_time_offset = wxAtoi(eff1data[3]);
                EffectLayer* tel = mSequenceElements->GetVisibleEffectLayer(mSequenceElements->GetSelectedTimingRow());
                if (column_start_time < 0 || tel == nullptr) {
                    drop_time_offset = mDropStartTimeMS - drop_time_offset;
                } else {
                    drop_time_offset = mDropStartTimeMS - column_start_time;
                }
                int drop_row = mDropRow;
                int start_row = wxAtoi(eff1data[5]);
                int drop_row_offset = drop_row - start_row;
                mSequenceElements->get_undo_mgr().CreateUndoStep();
                for (size_t i = 0; i < all_efdata.size() - 1; i++) {
                    wxArrayString efdata = wxSplit(all_efdata[i], '\t');
                    if (efdata.size() < 7) {
                        break;
                    }
                    int new_start_time = wxAtoi(efdata[3]);
                    int new_end_time = wxAtoi(efdata[4]);
                    new_start_time += drop_time_offset;
                    new_end_time += drop_time_offset;
                    int eff_row = wxAtoi(efdata[5]);
                    drop_row = eff_row + drop_row_offset + mSequenceElements->GetFirstVisibleModelRow();
                    Row_Information_Struct* row_info = mSequenceElements->GetRowInformationFromRow(drop_row);
                    if (row_info == nullptr)
                        break;
                    Element* elem = row_info->element;
                    if (elem == nullptr)
                        break;
                    EffectLayer* el = mSequenceElements->GetEffectLayer(row_info);
                    if (el == nullptr)
                        break;
                    if (el->GetRangeIsClearMS(new_start_time, new_end_time)) {
                        int effectIndex = xlights->GetEffectManager().GetEffectIndex(efdata[0].ToStdString());
                        if (effectIndex >= 0) {
                            auto& exec = mSequenceElements->GetCommandExecutor();
                            Effect* ef = exec.AddEffect(el,
                                                        efdata[0].ToStdString(),
                                                        efdata[1].ToStdString(),
                                                        efdata[2].ToStdString(),
                                                        new_start_time,
                                                        new_end_time,
                                                        EFFECT_NOT_SELECTED,
                                                        false);
                            if (res == nullptr)
                                res = ef;

                            if (ef != nullptr) {
                                exec.EditEffect(ef, [&](Effect& e) {
                                    e.SetLocked(false);
                                    if (xlights->GetEffectManager().GetEffect(efdata[0].ToStdString())->needToAdjustSettings(pasteDataVersion.ToStdString())) {
                                        xlights->GetEffectManager().GetEffect(efdata[0].ToStdString())->adjustSettings(pasteDataVersion.ToStdString(), &e, false);
                                    }
                                    PrepareEffectFiles(&e);
                                });
                                if (_pastingNewEffect && !(_keepNamedState && !std::as_const(*ef).GetSettings()["E_CHOICE_Faces_UseState"].empty())) {
                                    ApplyFaceStateOutline(ef);
                                }
                                if (!ef->GetPaletteMap().empty() && !ef->IsRenderDisabled()) {
                                    sendRenderEvent(el->GetParentElement()->GetModelName(),
                                                    new_start_time,
                                                    new_end_time, true);
                                }
                            }
                        }
                    }
                }
                mPartialCellSelected = false;
            }
        } else {
            wxArrayString efdata = wxSplit(all_efdata[0], '\t');
            if (efdata.size() < 3) {
                return res;
            }
            if (efdata[0] == "Random") {
                Effect* ef = FillRandomEffects();
                if (res == nullptr)
                    res = ef;
            } else {
                if (mCellRangeSelected && !mPartialCellSelected) {
                    EffectLayer* tel = mSequenceElements->GetVisibleEffectLayer(mSequenceElements->GetSelectedTimingRow());
                    // the range columns index marks on the selected timing row, which may have been hidden or edited since
                    Effect* startMark = tel != nullptr ? tel->GetEffect(mRangeStartCol) : nullptr;
                    Effect* endMark = tel != nullptr ? tel->GetEffect(mRangeEndCol) : nullptr;
                    if (startMark != nullptr && endMark != nullptr) {
                        mDropStartTimeMS = startMark->GetStartTimeMS();
                        mDropEndTimeMS = endMark->GetEndTimeMS();
                        mDropRow = mSequenceElements->GetVisibleRow(mRangeStartRow);
                    }
                }
                int effectIndex = xlights->GetEffectManager().GetEffectIndex(efdata[0].ToStdString());
                if (effectIndex >= 0) {
                    int end_time = mDropEndTimeMS;
                    if ((efdata.size() == 7) && GetActiveTimingElement() == nullptr) // use original effect length if no timing track is active
                    {
                        int drop_time_offset = wxAtoi(efdata[3]);
                        drop_time_offset = mDropStartTimeMS - drop_time_offset;
                        end_time = wxAtoi(efdata[4]);
                        end_time += drop_time_offset;
                    }
                    EffectLayer* el = mSequenceElements->GetVisibleEffectLayer(mDropRow);
                    if (el != nullptr && el->GetRangeIsClearMS(mDropStartTimeMS, end_time)) {
                        auto& exec = mSequenceElements->GetCommandExecutor();
                        mSequenceElements->get_undo_mgr().CreateUndoStep();
                        Effect* ef = exec.AddEffect(el,
                                                    efdata[0].ToStdString(),
                                                    efdata[1].ToStdString(),
                                                    efdata[2].ToStdString(),
                                                    mDropStartTimeMS,
                                                    end_time,
                                                    EFFECT_SELECTED,
                                                    false);
                        if (res == nullptr)
                            res = ef;

                        if (ef != nullptr) {
                            exec.EditEffect(ef, [&](Effect& e) {
                                e.SetLocked(false);
                                if (xlights->GetEffectManager().GetEffect(efdata[0].ToStdString())->needToAdjustSettings(pasteDataVersion.ToStdString())) {
                                    xlights->GetEffectManager().GetEffect(efdata[0].ToStdString())->adjustSettings(pasteDataVersion.ToStdString(), &e, false);
                                }
                                PrepareEffectFiles(&e);
                            });
                            if (_pastingNewEffect && !(_keepNamedState && !std::as_const(*ef).GetSettings()["E_CHOICE_Faces_UseState"].empty())) {
                                ApplyFaceStateOutline(ef);
                            }
                            if (!ef->GetPaletteMap().empty() && !ef->IsRenderDisabled()) {
                                sendRenderEvent(el->GetParentElement()->GetModelName(),
                                                mDropStartTimeMS,
                                                mDropEndTimeMS, true);
                            }
                            RaiseSelectedEffectChanged(ef, true);
                            mSelectedEffect = ef;
                            mPartialCellSelected = false;
                            mSelectedRow = GetEffectRow(ef);
                        }
                    }
                }
            }
        }
    } else if (mCellRangeSelected) {
        wxArrayString all_efdata = wxSplit(data, '\n');
        if (all_efdata.size() == 0) {
            return res;
        }
        if (all_efdata.size() <= 2) // only single effect paste allowed for range
        {
            wxArrayString efdata = wxSplit(all_efdata[0], '\t');
            if (efdata.size() < 3) {
                return res;
            }
            if (efdata[0] == "Random") {
                Effect* ef = FillRandomEffects();
                if (res == nullptr)
                    res = ef;
            } else {
                int row1 = mRangeStartRow;
                int row2 = mRangeEndRow;
                if (row1 > row2) {
                    std::swap(row1, row2);
                }
                int col1 = mRangeStartCol;
                int col2 = mRangeEndCol;
                if (col1 > col2) {
                    std::swap(col1, col2);
                }
                for (int row = row1; row <= row2; row++) {
                    EffectLayer* tel = mSequenceElements->GetVisibleEffectLayer(mSequenceElements->GetSelectedTimingRow());
                    if (paste_by_cell) {
                        EffectLayer* tel1 = mSequenceElements->GetVisibleEffectLayer(mSequenceElements->GetSelectedTimingRow());
                        int timingIndex1 = mRangeStartCol;
                        int timingIndex2 = mRangeEndCol;
                        if (timingIndex1 > timingIndex2) {
                            std::swap(timingIndex1, timingIndex2);
                        }
                        if (timingIndex1 != -1 && timingIndex2 != -1) {
                            mSequenceElements->get_undo_mgr().CreateUndoStep();
                            for (int row4 = row1; row4 <= row2; row4++) {
                                EffectLayer* effectLayer = mSequenceElements->GetEffectLayer(row4);
                                // One render for each run of new effects in the row, not one for each cell.
                                RangeAccumulator addedRanges;
                                for (int i = timingIndex1; i <= timingIndex2; i++) {
                                    Effect* eff = tel1->GetEffect(i);
                                    if (effectLayer != nullptr && effectLayer->GetRangeIsClearMS(eff->GetStartTimeMS(), eff->GetEndTimeMS())) {
                                        auto& exec = mSequenceElements->GetCommandExecutor();
                                        Effect* ef = exec.AddEffect(effectLayer,
                                                                    efdata[0].ToStdString(),
                                                                    efdata[1].ToStdString(),
                                                                    efdata[2].ToStdString(),
                                                                    eff->GetStartTimeMS(),
                                                                    eff->GetEndTimeMS(),
                                                                    EFFECT_SELECTED,
                                                                    false);
                                        if (res == nullptr)
                                            res = ef;
                                        if (ef != nullptr) {
                                            exec.EditEffect(ef, [&](Effect& e) {
                                                e.SetLocked(false);
                                                if (xlights->GetEffectManager().GetEffect(efdata[0].ToStdString())->needToAdjustSettings(pasteDataVersion.ToStdString())) {
                                                    xlights->GetEffectManager().GetEffect(efdata[0].ToStdString())->adjustSettings(pasteDataVersion.ToStdString(), &e, false);
                                                }
                                                PrepareEffectFiles(&e);
                                            });
                                            if (_pastingNewEffect && !(_keepNamedState && !std::as_const(*ef).GetSettings()["E_CHOICE_Faces_UseState"].empty())) {
                                                ApplyFaceStateOutline(ef);
                                            }
                                            if (!ef->GetPaletteMap().empty() && !ef->IsRenderDisabled()) {
                                                addedRanges.Add(eff->GetStartTimeMS(), eff->GetEndTimeMS());
                                            }
                                            RaiseSelectedEffectChanged(ef, true);
                                            mSelectedEffect = ef;
                                        }
                                    }
                                }
                                addedRanges.Consolidate();
                                for (const auto& [startMS, endMS] : addedRanges) {
                                    sendRenderEvent(effectLayer->GetParentElement()->GetModelName(), startMS, endMS, true);
                                }
                            }
                        }
                    } else {
                        mSequenceElements->get_undo_mgr().CreateUndoStep();
                        int start_time = tel->GetEffect(col1)->GetStartTimeMS();
                        int end_time = tel->GetEffect(col2)->GetEndTimeMS();
                        EffectLayer* el = mSequenceElements->GetEffectLayer(row);
                        if (el != nullptr && el->GetRangeIsClearMS(start_time, end_time)) {
                            int effectIndex = xlights->GetEffectManager().GetEffectIndex(efdata[0].ToStdString());
                            if (effectIndex >= 0) {
                                auto& exec = mSequenceElements->GetCommandExecutor();
                                Effect* ef = exec.AddEffect(el,
                                                            efdata[0].ToStdString(),
                                                            efdata[1].ToStdString(),
                                                            efdata[2].ToStdString(),
                                                            start_time,
                                                            end_time,
                                                            EFFECT_SELECTED,
                                                            false);
                                if (res == nullptr)
                                    res = ef;
                                if (ef != nullptr) {
                                    exec.EditEffect(ef, [&](Effect& e) {
                                        e.SetLocked(false);
                                        if (xlights->GetEffectManager().GetEffect(efdata[0].ToStdString())->needToAdjustSettings(pasteDataVersion.ToStdString())) {
                                            xlights->GetEffectManager().GetEffect(efdata[0].ToStdString())->adjustSettings(pasteDataVersion.ToStdString(), &e, false);
                                        }
                                        PrepareEffectFiles(&e);
                                    });
                                    if (_pastingNewEffect && !(_keepNamedState && !std::as_const(*ef).GetSettings()["E_CHOICE_Faces_UseState"].empty())) {
                                        ApplyFaceStateOutline(ef);
                                    }
                                    if (!ef->GetPaletteMap().empty() && !ef->IsRenderDisabled()) {
                                        sendRenderEvent(el->GetParentElement()->GetModelName(),
                                                        start_time,
                                                        end_time, true);
                                    }
                                    RaiseSelectedEffectChanged(ef, true);
                                    mSelectedEffect = ef;
                                }
                            }
                        }
                    }
                }
            }
            if (!xlights->IsACActive()) {
                mCellRangeSelected = false;
            }
        }
    }

    Draw();
    return res;
}

int EffectsGrid::GetMSFromColumn(int col) const {
    if (col < 0)
        return 0;
    EffectLayer* tel = mSequenceElements->GetVisibleEffectLayer(mSequenceElements->GetSelectedTimingRow());
    if (tel != nullptr) {
        return tel->GetEffect(col)->GetStartTimeMS();
    }
    return 0;
}

namespace {
    // A Moving Head effect's paste target can be a different model than the one
    // it was authored for, in two distinct ways: (a) a single, non-group model
    // with a different fixture number -- re-key the one populated
    // E_TEXTCTRL_MHn_Settings slot to match (xLights#7080; not a version
    // migration, so paste can't rely on adjustSettings() -- see
    // MovingHeadEffect::RemapSingleFixtureSettings); or (b) a model group made
    // entirely of moving heads -- a source effect copied off a single-fixture
    // model only ever has one slot populated, so pasted verbatim every other
    // fixture in the group would render with no position/color data at all.
    // EffectDroppedOnGrid (tabSequencer.cpp) already forces the buffer style to
    // "Per Model Default" for a freshly dragged-and-dropped effect in this
    // situation; paste needs the same treatment plus cloning that one
    // populated slot's settings into every fixture's own slot (swapping in
    // each fixture's actual head number so MovingHeadEffect can still tell
    // them apart).
    //
    // Deliberately NOT handled: pasting/moving a group-sourced effect (already
    // multiple slots populated, e.g. copied off this same group or another one)
    // onto a group. Unlike the single-model case there is no principled target
    // fixture to re-key each slot to -- two groups can have completely
    // different physical fixture numbering with no discoverable
    // correspondence, and broadcasting the first populated slot to every
    // fixture would destroy per-fixture settings that already differ member to
    // member (xLightsSequencer/xLights - "MH Copy and Paste on Group" bug) --
    // so this leaves the effect's settings untouched whenever more than one
    // slot is already populated.
    void FixupMovingHeadEffectFixtureKeys(Effect* ef, Element* element) {
        if (ef == nullptr || element == nullptr || ef->GetEffectName() != "Moving Head")
            return;

        xLightsFrame* xlights = xLightsApp::GetFrame();
        Model* m = xlights->AllModels[element->GetModelName()];
        if (m == nullptr)
            return;
        if (m->GetDisplayAs() != DisplayAsType::ModelGroup) {
            MovingHeadEffect::RemapSingleFixtureSettings(ef->GetSettings(), m);
            return;
        }

        auto mg = dynamic_cast<ModelGroup*>(m);
        if (mg == nullptr)
            return;

        std::vector<int> fixtureNums;
        for (const auto& it : mg->GetFlatModels(true, false)) {
            if (it->GetDisplayAs() != DisplayAsType::DmxMovingHeadAdv && it->GetDisplayAs() != DisplayAsType::DmxMovingHead) {
                return; // mixed group -- leave the pasted effect alone
            }
            auto mh = dynamic_cast<const DmxMovingHeadComm*>(it);
            if (mh != nullptr) {
                fixtureNums.push_back(mh->GetFixtureVal());
            }
        }
        if (fixtureNums.empty())
            return;

        SettingsMap& settings = ef->GetSettings();

        std::string sourceHeadSettings;
        int populatedSlots = 0;
        for (int i = 1; i <= 8; ++i) {
            std::string val = settings.Get("E_TEXTCTRL_MH" + std::to_string(i) + "_Settings", "");
            if (!val.empty()) {
                ++populatedSlots;
                if (sourceHeadSettings.empty())
                    sourceHeadSettings = val;
            }
        }
        if (sourceHeadSettings.empty())
            return;
        // Already a group-sourced effect (e.g. copied off this same group) with
        // per-fixture settings in multiple slots -- broadcasting the first slot
        // to every fixture would destroy the existing per-fixture distinction.
        // Leave it alone; see the "Deliberately NOT handled" note above.
        if (populatedSlots > 1)
            return;

        settings["B_CHOICE_BufferStyle"] = "Per Model Default";

        for (int i = 1; i <= 8; ++i) {
            settings["E_TEXTCTRL_MH" + std::to_string(i) + "_Settings"] = "";
        }

        for (int fixture : fixtureNums) {
            if (fixture < 1 || fixture > 8)
                continue;
            wxArrayString cmds = wxSplit(sourceHeadSettings, ';');
            wxArrayString newCmds;
            for (auto& cmd : cmds) {
                if (cmd.IsEmpty())
                    continue;
                int pos = cmd.Find(':');
                wxString cmdType = (pos == wxNOT_FOUND) ? cmd : cmd.Left(pos);
                if (cmdType == "Heads") {
                    newCmds.Add(wxString::Format("Heads: %d", fixture));
                } else {
                    newCmds.Add(cmd);
                }
            }
            settings["E_TEXTCTRL_MH" + std::to_string(fixture) + "_Settings"] = wxJoin(newCmds, ';').ToStdString();
        }
    }
}

void EffectsGrid::ApplyFaceStateOutline(Effect* effect) {
    if (effect == nullptr || effect->GetEffectName() != "Faces") return;
    Element* element = effect->GetParentEffectLayer()->GetParentElement();
    // submodel and strand rows take the parent model's faces
    Model* model = xlights->AllModels[element->GetModelName()];
    FacesEffect::ApplyStateOutline(mSequenceElements->GetCommandExecutor(), effect, model);
}

std::string EffectsGrid::SettingsForMovedEffect(Effect* effect, EffectLayer* destination) const {
    std::string settings = effect->GetSettingsAsString();
    if (effect->GetEffectName() != "Faces") return settings;
    SettingsMap map;
    map.Parse(nullptr, settings, "Faces");
    const Model* from = xlights->AllModels[effect->GetParentEffectLayer()->GetParentElement()->GetModelName()];
    const Model* to = xlights->AllModels[destination->GetParentElement()->GetModelName()];
    if (!FacesEffect::ApplyModelChange(map, from, to, &mSequenceElements->GetSequenceFaces())) return settings;
    return map.AsString();
}

Effect* EffectsGrid::PasteNewEffect(const wxString& data, const wxString& pasteDataVersion, bool keepNamedState) {
    _pastingNewEffect = true;
    _keepNamedState = keepNamedState;
    Effect* effect = Paste(data, pasteDataVersion);
    _pastingNewEffect = false;
    _keepNamedState = false;
    return effect;
}

Effect* EffectsGrid::Paste(const wxString& data, const wxString& pasteDataVersion, bool row_paste, bool layerMode) {
    if (mSequenceElements != nullptr) {
        // Everything one paste does (layer clean-up, new layers, effects) is
        // one undo step and reaches observers as one batch.
        ScopedCommandBatch batch(mSequenceElements->GetCommandExecutor(), "Effect(s) Added");
        return PasteImpl(data, pasteDataVersion, row_paste, layerMode);
    }
    return nullptr;
}

Effect* EffectsGrid::PasteImpl(const wxString& data, const wxString& pasteDataVersion, bool row_paste, bool layerMode) {


    Effect* res = nullptr;

    auto isModelGroupElement = [this](Element* elem) -> bool {
        if (elem == nullptr)
            return false;
        Model* m = xlights->AllModels[elem->GetModelName()];
        return m != nullptr && m->GetDisplayAs() == DisplayAsType::ModelGroup;
    };

    if (mSequenceElements == nullptr)
        return res;

    spdlog::debug("Pasting data: {}", (const char*)data.c_str());

    wxArrayString all_efdata = wxSplit(data, '\n', wxT('\0'));
    if (all_efdata.size() == 0)
        return res;

    wxArrayString banner_data = wxSplit(all_efdata[0], '\t');
    if (banner_data.size() == 0)
        return res;

    if (banner_data[0] != "CopyFormat1" && banner_data[0] != "CopyFormatAC") {
        res = OldPaste(data, pasteDataVersion);
        return res;
    }

    if (banner_data[0] == "CopyFormatAC" && !xlights->IsACActive()) {
        DisplayWarning("Cannot paste AC data in non-AC mode");
        return res;
    }

    if (banner_data[0] != "CopyFormatAC" && xlights->IsACActive()) {
        DisplayWarning("Only AC data may be pasted in AC mode");
        return res;
    }

    if (banner_data.size() < 7)
        return res;
    bool contains_cell_info = (banner_data[6] != "NO_PASTE_BY_CELL");
    bool paste_by_cell = ((MainSequencer*)mParent)->PasteByCellActive();
    if (paste_by_cell && !row_paste) {
        if (!contains_cell_info) {
            DisplayWarning("Paste By Cell information missing.\nYou can only Paste By Time with this data.");
            return res;
        }
        if (mSequenceElements->GetSelectedTimingRow() < 0) {
            DisplayWarning("Paste By Cell requires an active timing track.");
            return res;
        }
    }

    int number_of_timings = wxAtoi(banner_data[1]);
    int number_of_effects = wxAtoi(banner_data[2]);
    int number_of_original_timing_rows = wxAtoi(banner_data[3]);
    int last_timing_row = wxAtoi(banner_data[4]);
    int start_column = wxAtoi(banner_data[5]);
    int selected_start_column = 0;
    int number_of_timing_rows = mSequenceElements->GetNumberOfTimingRows();
    // The data numbers the rows as if every timing row was shown (see GetSelectedEffectsData)
    const int all_timing_rows = mSequenceElements->GetTotalNumberOfTimingRows();
    int selectedrows = mRangeEndRow - mRangeStartRow + 1;
    int timestopaste = 1;

    if (number_of_timings > 0 && number_of_effects > 0) {
        if (number_of_original_timing_rows != (xlights->IsACActive() ? number_of_timing_rows : all_timing_rows)) {
            DisplayWarning("Number of timing rows does not match how many existed when copied.");
            return res;
        }
    }

    ((MainSequencer*)mParent)->PanelRowHeadings->SetCanPaste(false);

    spdlog::debug("mPartialCellSelected {},   OneCellSelected: {}    paste_by_cell:  {}", (int)mPartialCellSelected, (int)OneCellSelected(), paste_by_cell);

    const int range_top = std::min(mRangeStartRow, mRangeEndRow);
    const bool ac_range = xlights->IsACActive() && !row_paste && range_top >= 0;
    if (ac_range) {
        // The keys set this row, a drag with the mouse does not
        mDropRow = mSequenceElements->GetVisibleRow(mRangeCursorRow == mRangeEndRow ? mRangeEndRow : mRangeStartRow);
        // It can also end above its start, or left of it
        selectedrows = std::abs(mRangeEndRow - mRangeStartRow) + 1;
        if (mRangeEndCol >= 0 && mRangeEndCol < mRangeStartCol && mSequenceElements->GetSelectedTimingRow() >= 0) {
            mDropStartTimeMS = GetMSFromColumn(mRangeEndCol);
        }
    }

    if (mPartialCellSelected || OneCellSelected() || xlights->IsACActive() || row_paste) {
        // A row paste also works below the window
        if ((!row_paste || mDropRow < 0) && !ScrollToDropRow()) {
            return res;
        }
        if (((number_of_timings + number_of_effects) > 1) || xlights->IsACActive() || paste_by_cell) // multi-effect paste or row_paste or paste_by_cell one effect
        {
            std::set<std::string> modelsToRender;

            // we refer to all_efdata[1] below so make sure it is there
            if (all_efdata.size() < 2)
                return res;

            wxArrayString eff1data = wxSplit(all_efdata[1], '\t', wxT('\0'));
            if (eff1data.size() < 7)
                return res;

            int column_start_time = wxAtoi(eff1data[6]);
            if (xlights->IsACActive()) {
                if (banner_data.size() < 10)
                    return res;
                column_start_time = wxAtoi(banner_data[9]);
            }
            int drop_time_offset = wxAtoi(eff1data[3]);
            EffectLayer* tel = mSequenceElements->GetVisibleEffectLayer(mSequenceElements->GetSelectedTimingRow());
            if (row_paste) {
                mDropStartTimeMS = drop_time_offset;
            }
            if (column_start_time < 0 || tel == nullptr) {
                drop_time_offset = mDropStartTimeMS - drop_time_offset;
            } else {
                drop_time_offset = mDropStartTimeMS - column_start_time;
            }
            int drop_row = mDropRow;
            int start_row = wxAtoi(eff1data[5]);
            bool anchorRowUsed = false;
            if (xlights->IsACActive()) {
                start_row = wxAtoi(banner_data[7]);
                if (ac_range) {
                    drop_row = range_top - mSequenceElements->GetFirstVisibleModelRow();
                }
            } else {
                // Store anchor row so empty rows above the first effect are correctly preserved when pasting.
                for (size_t fi = 6; fi < banner_data.size(); ++fi) {
                    if (banner_data[fi].StartsWith("ANCHOR_ROW:")) {
                        int ar = wxAtoi(banner_data[fi].Mid(11));
                        if (ar >= 0) {
                            start_row = ar;
                            anchorRowUsed = true;
                        }
                        break;
                    }
                }
            }
            int drop_row_offset = drop_row - start_row;

            if (anchorRowUsed && !layerMode && wxAtoi(eff1data[5]) > start_row) {
                int anchorAbsRow = mDropRow + mSequenceElements->GetFirstVisibleModelRow();
                Row_Information_Struct* ri = mSequenceElements->GetRowInformationFromRow(anchorAbsRow);
                if (ri != nullptr && ri->element != nullptr && ri->element->GetCollapsed()) {
                    ri->element->SetCollapsed(false);
                    mSequenceElements->PopulateRowInformation();
                }
            }
            if (number_of_timings > 0 && number_of_effects > 0) // only allow timing and model effects to be pasted on same rows
            {
                drop_row = 0;
                drop_row_offset = 0;
            } else if (number_of_timings > 0 && number_of_effects == 0) // if only timing effects make sure enough rows remain to receive effects
            {
                const int full_drop_row = mSequenceElements->GetFullTimingRow(mDropRow);
                if (full_drop_row < 0 || last_timing_row + full_drop_row >= all_timing_rows) {
                    DisplayWarning("Not enough timing rows to paste timing effects starting on this row.");
                    return res;
                }
                if (!xlights->IsACActive()) {
                    drop_row_offset += full_drop_row - mDropRow;
                }
            } else if (number_of_timings == 0 && number_of_effects > 0) // if only model effects make sure target row isn't in timing tracks
            {
                if (mDropRow < number_of_timing_rows || (ac_range && range_top < number_of_timing_rows)) {
                    DisplayWarning("Cannot paste model effects into timing tracks.");
                    return res;
                }
            }
            if (paste_by_cell && !row_paste) {
                if (tel == nullptr) {
                    spdlog::critical("EffectsGrid::Paste tel is nullptr ... this is going to crash.");
                }

                bool found_selected_start_column = tel->HitTestEffectByTime(mDropStartTimeMS + 1, selected_start_column);
                if (!found_selected_start_column) {
                    DisplayWarning("Unable to find a selected timing start location for Paste By Cell.");
                    return res;
                }
            }

            // clear the region if AC mode
            if (xlights->IsACActive()) {
                if (banner_data.size() < 11)
                    return res;
                int drop_end_time = mDropStartTimeMS + wxAtoi(banner_data[10]) - wxAtoi(banner_data[9]);
                int rowstopaste = wxAtoi(banner_data[8]) - wxAtoi(banner_data[7]) + 1;
                if (rowstopaste == 1) {
                    timestopaste = selectedrows;
                    mDropRow = mSequenceElements->GetVisibleRow(std::min(mRangeStartRow, mRangeEndRow));
                    res = ACDraw(ACTYPE::OFF, ACSTYLE::NILSTYLEOVERRIDE, ACMODE::MODENIL, 0, 0, 0, mDropStartTimeMS, drop_end_time, range_top, range_top + timestopaste - 1);
                } else {
                    // force paste to top left of selection
                    const int drop_start_row = std::min(mRangeStartRow, mRangeEndRow);
                    const int drop_end_row = drop_start_row + rowstopaste - 1;
                    mDropRow = mSequenceElements->GetVisibleRow(drop_start_row);
                    res = ACDraw(ACTYPE::OFF, ACSTYLE::NILSTYLEOVERRIDE, ACMODE::MODENIL, 0, 0, 0, mDropStartTimeMS, drop_end_time, drop_start_row, drop_end_row);
                }
            }

            mSequenceElements->get_undo_mgr().CreateUndoStep();

            struct LayerTarget {
                Element* element = nullptr;
                int layerIdx = 0;
            };
            std::map<int, LayerTarget> layerTargetMap; // keyed by eff_row value
            bool hasLayerTokens = false;

            if (layerMode && number_of_effects > 0 && !xlights->IsACActive()) {
                bool singleElementPaste = true; // stays true for old-format; computed below for new-format
                for (size_t si = 1; si < all_efdata.size() - 1 && !hasLayerTokens; si++) {
                    wxArrayString ef = wxSplit(all_efdata[si], '\t', wxT('\0'));
                    if (ef.size() < 8 || ef[7] == "TIMING_EFFECT")
                        continue;
                    for (int fi = (int)ef.size() - 1; fi >= 8; --fi) {
                        if (ef[fi].StartsWith("LAYER:")) {
                            hasLayerTokens = true;
                            break;
                        }
                    }
                }

                if (hasLayerTokens) {
                    std::vector<std::pair<int, int>> erLayerVec;
                    for (size_t si = 1; si < all_efdata.size() - 1; si++) {
                        wxArrayString ef = wxSplit(all_efdata[si], '\t', wxT('\0'));
                        if (ef.size() < 8 || ef[7] == "TIMING_EFFECT")
                            continue;
                        int er = wxAtoi(ef[5]);
                        int layerIdx = 0;
                        for (int fi = (int)ef.size() - 1; fi >= 8; --fi) {
                            if (ef[fi].StartsWith("LAYER:")) {
                                layerIdx = wxAtoi(ef[fi].Mid(6));
                                break;
                            }
                        }
                        erLayerVec.push_back({ er, layerIdx });
                    }
                    std::stable_sort(erLayerVec.begin(), erLayerVec.end(),
                                     [](const auto& a, const auto& b) { return a.first < b.first; });

                    struct ElemGroup {
                        int numRows = 0;
                        int targetRank = 0;
                    };
                    std::vector<ElemGroup> groups;
                    std::map<int, int> erToRank;
                    int prevLayer2 = INT_MAX;
                    int startRow0 = -1;
                    int sumExtraRows = 0;

                    for (auto& [er, layerIdx] : erLayerVec) {
                        if (erToRank.count(er))
                            continue;
                        if (layerIdx <= prevLayer2) {
                            // New element group
                            if (!groups.empty())
                                sumExtraRows += groups.back().numRows - 1;
                            int targetRank = groups.empty() ? 0 : (er - startRow0 - sumExtraRows);
                            groups.push_back({ 1, targetRank });
                            if (startRow0 < 0)
                                startRow0 = er;
                        } else {
                            groups.back().numRows++;
                        }
                        prevLayer2 = layerIdx;
                        erToRank[er] = groups.back().targetRank;
                    }

                    {
                        int maxRank = 0;
                        for (auto& [er2, rank2] : erToRank)
                            maxRank = std::max(maxRank, rank2);
                        singleElementPaste = (maxRank == 0);
                    }

                    int anchorOffset = 0;
                    if (startRow0 >= 0) {
                        for (size_t fi = 6; fi < banner_data.size(); ++fi) {
                            if (banner_data[fi].StartsWith("ANCHOR_ROW:")) {
                                int ar = wxAtoi(banner_data[fi].Mid(11));
                                if (ar >= 0 && startRow0 > ar)
                                    anchorOffset = startRow0 - ar;
                                break;
                            }
                        }
                    }
                    // Before expanding and mapping ranks, delete unused layers on the model
                    {
                        int absModelRow = mDropRow + mSequenceElements->GetFirstVisibleModelRow();
                        Row_Information_Struct* ri = mSequenceElements->GetRowInformationFromRow(absModelRow);
                        ModelElement* me = (ri != nullptr) ? dynamic_cast<ModelElement*>(ri->element) : nullptr;
                        if (me != nullptr) {
                            auto& undo_mgr = mSequenceElements->get_undo_mgr();
                            auto& exec = mSequenceElements->GetCommandExecutor();
                            auto deleteUnused = [&](Element* elem) {
                                for (int i = 0; i < (int)elem->GetEffectLayerCount(); ++i) {
                                    if (elem->GetEffectLayer(i)->GetEffectCount() == 0 && elem->GetEffectLayerCount() > 1) {
                                        if (exec.RemoveLayer(elem, i))
                                            --i;
                                    }
                                }
                            };
                            xLightsApp::GetFrame()->AbortRender();
                            deleteUnused(me);
                            for (int si = 0; si < me->GetSubModelCount(); ++si)
                                deleteUnused(me->GetSubModel(si));
                            undo_mgr.CreateUndoStep(); // needed for redo
                            if (!singleElementPaste && !isModelGroupElement(me)) {
                                me->ShowSubModels(true);
                                me->ShowStrands(true);
                                mSequenceElements->PopulateRowInformation();
                            }
                        }
                    }

                    // Map target rank → element by walking rows from the anchor.
                    std::map<int, Element*> rankToElem;
                    if (singleElementPaste) {
                        int row = mDropRow + mSequenceElements->GetFirstVisibleModelRow();
                        Row_Information_Struct* ri2 = mSequenceElements->GetRowInformationFromRow(row);
                        if (ri2 != nullptr && ri2->element != nullptr)
                            rankToElem[0] = ri2->element;
                    } else {
                        std::set<int> ranksNeeded;
                        int maxRank = -1;
                        for (auto& [er, rank] : erToRank) {
                            ranksNeeded.insert(rank);
                            maxRank = std::max(maxRank, rank);
                        }

                        int row = mDropRow + anchorOffset + mSequenceElements->GetFirstVisibleModelRow();
                        Element* prevElem = nullptr;
                        int elemIdx = -1;
                        while (elemIdx < maxRank && !ranksNeeded.empty()) {
                            Row_Information_Struct* ri = mSequenceElements->GetRowInformationFromRow(row);
                            if (ri == nullptr || ri->element == nullptr)
                                break;
                            if (ri->element != prevElem) {
                                ++elemIdx;
                                if (ranksNeeded.count(elemIdx)) {
                                    rankToElem[elemIdx] = ri->element;
                                    ranksNeeded.erase(elemIdx);
                                }
                                prevElem = ri->element;
                            }
                            ++row;
                        }
                    }

                    for (auto& [er, rank] : erToRank) {
                        LayerTarget lt;
                        lt.element = rankToElem.count(rank) ? rankToElem[rank] : nullptr;
                        lt.layerIdx = 0;
                        layerTargetMap[er] = lt;
                    }

                } else {
                    int trow = mDropRow + mSequenceElements->GetFirstVisibleModelRow();
                    Row_Information_Struct* ri = mSequenceElements->GetRowInformationFromRow(trow);
                    if (ri != nullptr && ri->element != nullptr) {
                        Element* targetElem = ri->element;
                        std::set<int> uniqueRows;
                        for (size_t si = 1; si < all_efdata.size() - 1; si++) {
                            wxArrayString ef = wxSplit(all_efdata[si], '\t', wxT('\0'));
                            if (ef.size() < 8 || ef[7] == "TIMING_EFFECT")
                                continue;
                            uniqueRows.insert(wxAtoi(ef[5]));
                        }
                        int layerIdx = 0;
                        for (int er : uniqueRows) {
                            LayerTarget lt;
                            lt.element = targetElem;
                            lt.layerIdx = layerIdx++;
                            layerTargetMap[er] = lt;
                        }
                    }
                }

                // Pre-create layers for both new-format and old-format layer-mode paste.
                if (!layerTargetMap.empty()) {
                    std::map<Element*, int> elemMaxLayer;
                    for (auto& [row, lt] : layerTargetMap)
                        if (lt.element)
                            elemMaxLayer[lt.element] = std::max(elemMaxLayer[lt.element], lt.layerIdx);
                    for (size_t si = 1; si < all_efdata.size() - 1; si++) {
                        wxArrayString ef = wxSplit(all_efdata[si], '\t', wxT('\0'));
                        if (ef.size() < 8 || ef[7] == "TIMING_EFFECT")
                            continue;
                        int er = wxAtoi(ef[5]);
                        auto it = layerTargetMap.find(er);
                        if (it == layerTargetMap.end() || it->second.element == nullptr)
                            continue;
                        for (int fi = (int)ef.size() - 1; fi >= 8; --fi) {
                            if (ef[fi].StartsWith("LAYER:")) {
                                int li2 = wxAtoi(ef[fi].Mid(6));
                                elemMaxLayer[it->second.element] = std::max(elemMaxLayer[it->second.element], li2);
                                break;
                            }
                        }
                    }
                    bool precreateNeedsPopulate = false;
                    for (auto& [elem, maxLayer] : elemMaxLayer) {
                        while ((int)elem->GetEffectLayerCount() <= maxLayer) {
                            if (mSequenceElements->GetCommandExecutor().InsertLayer(elem, (int)elem->GetEffectLayerCount()) == nullptr)
                                break;
                            precreateNeedsPopulate = true;
                        }
                    }
                    if (precreateNeedsPopulate) {
                        if (!singleElementPaste) {
                            for (auto& [elem, maxLayer] : elemMaxLayer) {
                                ModelElement* me2 = dynamic_cast<ModelElement*>(elem);
                                if (me2 != nullptr && !isModelGroupElement(me2)) {
                                    me2->ShowSubModels(true);
                                    me2->ShowStrands(true);
                                }
                            }
                        }
                        mSequenceElements->PopulateRowInformation();
                    }
                }
            }

            for (int rpts = 0; rpts < timestopaste; ++rpts) {
                for (size_t i = 1; i < all_efdata.size() - 1; i++) {
                    wxArrayString efdata = wxSplit(all_efdata[i], '\t', wxT('\0'));
                    if (efdata.size() < 8)
                        break;
                    bool is_timing_effect = (efdata[7] == "TIMING_EFFECT");
                    int new_start_time = wxAtoi(efdata[3]);
                    int new_end_time = wxAtoi(efdata[4]);
                    if (paste_by_cell && !is_timing_effect && !row_paste) {
                        if (efdata.size() < 11)
                            break;
                        int eff_start_column = wxAtoi(efdata[7]);
                        int eff_end_column = wxAtoi(efdata[8]);
                        int eff_start_pct = wxAtoi(efdata[9]);
                        int eff_end_pct = wxAtoi(efdata[10]);
                        int column_offset = selected_start_column - start_column;
                        eff_start_column += column_offset;
                        eff_end_column += column_offset;
                        Effect* te_start = tel->GetEffect(eff_start_column);
                        Effect* te_end = tel->GetEffect(eff_end_column);
                        if (te_start == nullptr || te_end == nullptr) {
                            break;
                        }
                        new_start_time = te_start->GetStartTimeMS() + (((te_start->GetEndTimeMS() - te_start->GetStartTimeMS()) * eff_start_pct) / 100);
                        new_end_time = te_end->GetStartTimeMS() + (((te_end->GetEndTimeMS() - te_end->GetStartTimeMS()) * eff_end_pct) / 100);
                    } else {
                        new_start_time += drop_time_offset;
                        new_end_time += drop_time_offset;
                    }
                    int eff_row = wxAtoi(efdata[5]);
                    drop_row = eff_row + drop_row_offset + rpts;
                    Row_Information_Struct* row_info = nullptr;
                    if (is_timing_effect && !xlights->IsACActive()) {
                        if (drop_row >= 0 && drop_row < all_timing_rows) {
                            row_info = mSequenceElements->GetAllRowInformation(drop_row);
                        }
                    } else {
                        if (!is_timing_effect) {
                            drop_row += mSequenceElements->GetFirstVisibleModelRow();
                            if (number_of_timings > 0 && !xlights->IsACActive()) {
                                drop_row -= all_timing_rows - number_of_timing_rows;
                            }
                        }
                        row_info = mSequenceElements->GetRowInformationFromRow(drop_row);
                    }
                    EffectLayer* el = nullptr;
                    if (layerMode && !is_timing_effect && !layerTargetMap.empty()) {
                        int er = wxAtoi(efdata[5]);
                        auto it = layerTargetMap.find(er);
                        if (it != layerTargetMap.end() && it->second.element != nullptr) {
                            int layerIdx = it->second.layerIdx;
                            if (hasLayerTokens) {
                                for (int fi = (int)efdata.size() - 1; fi >= 8; --fi) {
                                    if (efdata[fi].StartsWith("LAYER:")) {
                                        layerIdx = wxAtoi(efdata[fi].Mid(6));
                                        break;
                                    }
                                }
                            }
                            if (layerIdx >= 0 && layerIdx < (int)it->second.element->GetEffectLayerCount())
                                el = it->second.element->GetEffectLayer(layerIdx);
                        }
                        if (el == nullptr)
                            continue;
                    } else {
                        if (row_info == nullptr)
                            break;
                        Element* elem = row_info->element;
                        if (elem == nullptr)
                            break;
                        el = mSequenceElements->GetEffectLayer(row_info);
                        if (el == nullptr)
                            break;
                    }
                    if (el->GetRangeIsClearMS(new_start_time, new_end_time)) {
                        int effectIndex = xlights->GetEffectManager().GetEffectIndex(efdata[0].ToStdString());
                        if (effectIndex >= 0 || is_timing_effect) {
                            auto& exec = mSequenceElements->GetCommandExecutor();
                            Effect* ef = exec.AddEffect(el,
                                                        efdata[0].ToStdString(),
                                                        efdata[1].ToStdString(),
                                                        efdata[2].ToStdString(),
                                                        new_start_time,
                                                        new_end_time,
                                                        EFFECT_NOT_SELECTED,
                                                        false);

                            if (res == nullptr)
                                res = ef;

                            if (ef != nullptr) {
                                exec.EditEffect(ef, [&](Effect& e) {
                                    e.SetLocked(false);
                                    spdlog::debug("(1) Created effect {}  {}  {}  {} {} -->  {}",
                                                     (const char*)efdata[0].c_str(),
                                                     (const char*)efdata[1].Left(128).c_str(),
                                                     (const char*)efdata[2].c_str(),
                                                     new_start_time,
                                                 new_end_time, fmt::ptr(&e));
                                    if (!is_timing_effect && xlights->GetEffectManager().GetEffect(efdata[0].ToStdString()) != nullptr && xlights->GetEffectManager().GetEffect(efdata[0].ToStdString())->needToAdjustSettings(pasteDataVersion.ToStdString())) {
                                        xlights->GetEffectManager().GetEffect(efdata[0].ToStdString())->adjustSettings(pasteDataVersion.ToStdString(), &e, false);
                                    }
                                    if (!is_timing_effect) PrepareEffectFiles(&e);
                                    e.HandlePastedSymbolLink();
                                    FixupMovingHeadEffectFixtureKeys(&e, el->GetParentElement());
                                });
                            }
                        }
                    }
                }
            }
            sendRenderDirtyEvent();
            if (layerMode && !layerTargetMap.empty()) {
                xlights->DoForceSequencerRefresh();
                wxCommandEvent eventRowHeaderChanged(EVT_ROW_HEADINGS_CHANGED);
                wxPostEvent(GetParent(), eventRowHeaderChanged);
            }
            mPartialCellSelected = false;
        } else {
            // we refer to all_efdata[1] below so make sure it is there
            if (all_efdata.size() < 2)
                return res;

            wxArrayString efdata = wxSplit(all_efdata[1], '\t', wxT('\0'));
            if (efdata.size() < 3) {
                return res;
            }
            if (efdata[0] == "Random") {
                Effect* ef = FillRandomEffects();
                if (res == nullptr)
                    res = ef;
            } else {
                if (efdata.size() < 7) {
                    return res;
                }
                bool is_timing_effect = (efdata[7] == "TIMING_EFFECT");
                spdlog::debug("mCellRangeSelected: {}   mPartialCellSelected: {}", mCellRangeSelected, mPartialCellSelected);

                if (mCellRangeSelected && !mPartialCellSelected) {
                    EffectLayer* tel = mSequenceElements->GetVisibleEffectLayer(mSequenceElements->GetSelectedTimingRow());
                    // the range columns index marks on the selected timing row, which may have been hidden or edited since
                    Effect* startMark = tel != nullptr ? tel->GetEffect(mRangeStartCol) : nullptr;
                    Effect* endMark = tel != nullptr ? tel->GetEffect(mRangeEndCol) : nullptr;
                    if (startMark != nullptr && endMark != nullptr) {
                        mDropStartTimeMS = startMark->GetStartTimeMS();
                        mDropEndTimeMS = endMark->GetEndTimeMS();
                        mDropRow = mSequenceElements->GetVisibleRow(mRangeStartRow);
                    }
                }
                if (number_of_timings == 0 && mDropRow < number_of_timing_rows) {
                    DisplayWarning("Cannot paste model effect into timing track.");
                    return res;
                }
                int effectIndex = xlights->GetEffectManager().GetEffectIndex(efdata[0].ToStdString());
                spdlog::debug("mDropRow: {}   effectIndex: {}", mDropRow, effectIndex);
                if (effectIndex >= 0 || is_timing_effect) {
                    int end_time = mDropEndTimeMS;
                    if (((efdata.size() >= 7) && GetActiveTimingElement() == nullptr) || !paste_by_cell) // use original effect length if no timing track is active
                    {
                        int drop_time_offset = wxAtoi(efdata[3]);
                        drop_time_offset = mDropStartTimeMS - drop_time_offset;
                        end_time = wxAtoi(efdata[4]);
                        end_time += drop_time_offset;
                    }
                    EffectLayer* el = mSequenceElements->GetVisibleEffectLayer(mDropRow);
                    if (el != nullptr && el->GetRangeIsClearMS(mDropStartTimeMS, end_time)) {
                        auto& exec = mSequenceElements->GetCommandExecutor();
                        mSequenceElements->get_undo_mgr().CreateUndoStep();
                        Effect* ef = exec.AddEffect(el,
                                                    efdata[0].ToStdString(),
                                                    efdata[1].ToStdString(),
                                                    efdata[2].ToStdString(),
                                                    mDropStartTimeMS,
                                                    end_time,
                                                    EFFECT_SELECTED,
                                                    false);

                        if (res == nullptr)
                            res = ef;

                        if (ef != nullptr) {
                            exec.EditEffect(ef, [&](Effect& e) {
                                e.SetLocked(false);
                                spdlog::debug("(2) Created effect {}  {}  {}  {} {} -->  {}",
                                                 (const char*)efdata[0].c_str(),
                                                 (const char*)efdata[1].Left(128).c_str(),
                                                 (const char*)efdata[2].c_str(),
                                                 mDropStartTimeMS,
                                                 end_time, fmt::ptr(&e));
                                if (!is_timing_effect && xlights->GetEffectManager().GetEffect(efdata[0].ToStdString()) != nullptr && xlights->GetEffectManager().GetEffect(efdata[0].ToStdString())->needToAdjustSettings(pasteDataVersion.ToStdString())) {
                                    xlights->GetEffectManager().GetEffect(efdata[0].ToStdString())->adjustSettings(pasteDataVersion.ToStdString(), &e, false);
                                }
                                if (!is_timing_effect) PrepareEffectFiles(&e);
                                e.HandlePastedSymbolLink();
                                FixupMovingHeadEffectFixtureKeys(&e, el->GetParentElement());
                            });
                            if (!is_timing_effect) {
                                RaiseSelectedEffectChanged(ef, true);
                                mSelectedEffect = ef;
                                mPartialCellSelected = false;
                                mSelectedRow = GetEffectRow(ef);
                            }
                        }
                    }
                }
                sendRenderDirtyEvent();
            }
        }
    } else if (mCellRangeSelected) {
        if (number_of_timings == 0 && number_of_effects == 1) { // only single effect paste allowed for range
            // we refer to all_efdata[1] below so make sure it is there
            if (all_efdata.size() < 2)
                return res;

            wxArrayString efdata = wxSplit(all_efdata[1], '\t', wxT('\0'));
            if (efdata.size() < 3)
                return res;
            if (efdata[0] == "Random") {
                Effect* ef = FillRandomEffects();
                if (res == nullptr)
                    res = ef;
            } else {
                mSequenceElements->get_undo_mgr().CreateUndoStep();
                int row1 = mRangeStartRow;
                int row2 = mRangeEndRow;
                if (row1 > row2) {
                    std::swap(row1, row2);
                }
                int col1 = mRangeStartCol;
                int col2 = mRangeEndCol;
                if (col1 > col2) {
                    std::swap(col1, col2);
                }
                spdlog::debug("row1: {}   row2: {}   col1: {}   col2: {}", row1, row2, col1, col2);

                for (int row = row1; row <= row2; row++) {
                    EffectLayer* tel = mSequenceElements->GetVisibleEffectLayer(mSequenceElements->GetSelectedTimingRow());
                    if (tel->GetEffect(col1) == nullptr) {
                        spdlog::debug("No start time");
                        break;
                    }
                    int start_time = tel->GetEffect(col1)->GetStartTimeMS();
                    if (tel->GetEffect(col2) == nullptr) {
                        spdlog::debug("No end time");
                        break;
                    }
                    int end_time = tel->GetEffect(col2)->GetEndTimeMS();
                    if (!paste_by_cell) { // use original effect length if paste by time
                        if (efdata.size() < 5)
                            return res;
                        int drop_time_offset = wxAtoi(efdata[3]);
                        drop_time_offset = mDropStartTimeMS - drop_time_offset;
                        end_time = wxAtoi(efdata[4]);
                        end_time += drop_time_offset;
                    }
                    EffectLayer* el = mSequenceElements->GetEffectLayer(row);
                    if (el != nullptr && el->GetRangeIsClearMS(start_time, end_time)) {
                        int effectIndex = xlights->GetEffectManager().GetEffectIndex(efdata[0].ToStdString());
                        if (effectIndex >= 0) {
                            auto& exec = mSequenceElements->GetCommandExecutor();
                            Effect* ef = exec.AddEffect(el,
                                                        efdata[0].ToStdString(),
                                                        efdata[1].ToStdString(),
                                                        efdata[2].ToStdString(),
                                                        start_time,
                                                        end_time,
                                                        EFFECT_SELECTED,
                                                        false);

                            if (res == nullptr)
                                res = ef;

                            if (ef != nullptr) {
                                exec.EditEffect(ef, [&](Effect& e) {
                                    e.SetLocked(false);
                                    spdlog::debug("(3) Created effect {}  {}  {}  {} {} -->  {}",
                                                     (const char*)efdata[0].c_str(),
                                                     (const char*)efdata[1].Left(128).c_str(),
                                                     (const char*)efdata[2].c_str(),
                                                     mDropStartTimeMS,
                                                     end_time, fmt::ptr(&e));
                                    if (xlights->GetEffectManager().GetEffect(efdata[0].ToStdString()) != nullptr && xlights->GetEffectManager().GetEffect(efdata[0].ToStdString())->needToAdjustSettings(pasteDataVersion.ToStdString())) {
                                        xlights->GetEffectManager().GetEffect(efdata[0].ToStdString())->adjustSettings(pasteDataVersion.ToStdString(), &e, false);
                                    }
                                    PrepareEffectFiles(&e);
                                    e.HandlePastedSymbolLink();
                                    FixupMovingHeadEffectFixtureKeys(&e, el->GetParentElement());
                                });
                                RaiseSelectedEffectChanged(ef, true);
                                mSelectedEffect = ef;
                            }
                        }
                    }
                }
            }
            sendRenderDirtyEvent();
            mCellRangeSelected = false;
        }
    }

    Draw();
    return res;
}

void EffectsGrid::SelectEffect(Effect* ef) {
    if (ef == nullptr)
        return;

    DropMarquee();
    ForgetFilteredSelection();
    mSelectedEffect = ef;
    ef->SetSelected(EFFECT_SELECTED);
    RaiseSelectedEffectChanged(ef, false);

    int row = GetEffectRow(ef);
    if (row >= 0) {
        mSelectedRow = row;
        RaiseSelectedEffectChanged(mSelectedEffect, false);
        RaiseSelectedRowChanged(ef->GetParentEffectLayer()->GetParentElement());
    }
}

void EffectsGrid::ResizeMoveMultipleEffects(int position, bool offset) {
    int time = mTimeline->GetAbsoluteTimeMSfromPosition(position);
    ResizeMoveMultipleEffectsMS(time, offset);
}

void EffectsGrid::ResizeMoveMultipleEffectsMS(int time, bool offset) {
    int deltaTime = 0;
    int toLeft, toRight;
    GetRangeOfMovementForSelectedEffects(toLeft, toRight);
    if (mResizingMode == EFFECT_RESIZE_LEFT || mResizingMode == EFFECT_RESIZE_LEFT_EDGE) {
        Effect* eff = mEffectLayer ? mEffectLayer->GetEffect(mResizeEffectIndex) : nullptr;
        if (eff == nullptr) return;
        deltaTime = time - eff->GetStartTimeMS();
    } else if (mResizingMode == EFFECT_RESIZE_RIGHT || mResizingMode == EFFECT_RESIZE_RIGHT_EDGE) {
        Effect* eff = mEffectLayer ? mEffectLayer->GetEffect(mResizeEffectIndex) : nullptr;
        if (eff == nullptr) return;
        deltaTime = time - eff->GetEndTimeMS();
    } else if (mResizingMode == EFFECT_RESIZE_MOVE) {
        EFFECT_SCREEN_MODE mode;
        int x1, x2, x3, x4;
        Effect* eff = mEffectLayer ? mEffectLayer->GetEffect(mResizeEffectIndex) : nullptr;
        if (eff == nullptr) return;
        mTimeline->GetPositionsFromTimeRange(eff->GetStartTimeMS(),
                                             eff->GetEndTimeMS(), mode, x1, x2, x3, x4);
        int midpoint = mTimeline->GetTimeMSfromPosition((x1 + x2) / 2) + mTimeline->GetStartTimeMS();
        deltaTime = time - midpoint;
        if (!MultipleEffectsSelected()) {
            SetEffectStatusText(eff);
        }
    }
    deltaTime = mTimeline->RoundToMultipleOfPeriod(deltaTime, mSequenceElements->GetFrequency());
    if (deltaTime < 0.0) {
        deltaTime = std::max(deltaTime, -toLeft);
        if (deltaTime < 0.0) {
            MoveAllSelectedEffects(deltaTime, offset);
        }
    } else {
        deltaTime = std::min(deltaTime, toRight);
        if (deltaTime > 0.0) {
            MoveAllSelectedEffects(deltaTime, offset);
        }
    }
    mCellRangeSelected = false;
    mRangeStartCol = mRangeEndCol = mRangeStartRow = mRangeEndRow = -1;
    SetRCToolTip();
}

void EffectsGrid::ResizeMoveMultipleEffectsByTime(int delta, bool force) {
    

    spdlog::debug("EffectsGrid::ResizeMoveMultipleEffectsByTime.");

    int deltaTime = mTimeline->RoundToMultipleOfPeriod(std::abs(delta), mSequenceElements->GetFrequency());
    if (delta < 0) {
        deltaTime *= -1;
    }
    int toLeft, toRight;
    if (force) {
        toLeft = -delta;
        toRight = delta;
    } else {
        GetRangeOfMovementForSelectedEffects(toLeft, toRight);
    }
    if (deltaTime < 0.0) {
        deltaTime = std::max(deltaTime, -toLeft);
        if (deltaTime < 0.0) {
            MoveAllSelectedEffects(deltaTime, false);
        }
    } else {
        deltaTime = std::min(deltaTime, toRight);
        if (deltaTime > 0.0) {
            MoveAllSelectedEffects(deltaTime, false);
        }
    }
    mCellRangeSelected = false;
    mRangeStartCol = mRangeEndCol = mRangeStartRow = mRangeEndRow = -1;
    SetRCToolTip();
}

void EffectsGrid::ButtUpResizeMoveMultipleEffects(bool right) {
    

    spdlog::debug("EffectsGrid::ButtUpResizeMoveMultipleEffects.");

    // Slide the selection as a block until its first effect butts up against a
    // neighbour, so the spacing between the selected effects is preserved.
    int toLeft, toRight;
    GetRangeOfMovementForSelectedEffects(toLeft, toRight);

    int delta = 0;
    int selStart, selEnd;
    if (right) {
        if (GetSelectedEffectsTimeRange(selStart, selEnd)) {
            delta = std::min(toRight, mTimeline->GetTimeLength() - selEnd);
        }
    } else if (toLeft != NO_MAX) {
        delta = -toLeft;
    }

    if (delta != 0) {
        MoveAllSelectedEffects(delta, false);
    }

    mCellRangeSelected = false;
    mRangeStartCol = mRangeEndCol = mRangeStartRow = mRangeEndRow = -1;
    SetRCToolTip();
}

void EffectsGrid::StretchMultipleEffectsByTime(int delta) {
    

    spdlog::debug("EffectsGrid::StretchMultipleEffectsByTime.");

    int deltaTime = mTimeline->RoundToMultipleOfPeriod(std::abs(delta), mSequenceElements->GetFrequency());
    if (delta < 0) {
        deltaTime *= -1;
    }
    int toLeft, toRight;
    GetRangeOfMovementForSelectedEffects(toLeft, toRight);
    if (deltaTime < 0.0) {
        deltaTime = std::max(deltaTime, -toLeft);
        if (deltaTime < 0.0) {
            StretchAllSelectedEffects(deltaTime, false);
        }
    } else {
        deltaTime = std::min(deltaTime, toRight);
        if (deltaTime > 0.0) {
            StretchAllSelectedEffects(deltaTime, false);
        }
    }
    mCellRangeSelected = false;
    mRangeStartCol = mRangeEndCol = mRangeStartRow = mRangeEndRow = -1;
    SetRCToolTip();
}

void EffectsGrid::ButtUpStretchMultipleEffects(bool right) {
    

    spdlog::debug("EffectsGrid::ButtUpStretchMultipleEffects.");

    ((MainSequencer*)mParent)->TagAllSelectedEffects();

    for (int row = 0; row < mSequenceElements->GetAllRowInformationSize(); row++) {
        EffectLayer* el = mSequenceElements->GetEffectLayer(mSequenceElements->GetAllRowInformation(row));
        el->ButtUpStretchAllSelectedEffects(right, mTimeline->GetTimeLength(), mSequenceElements->get_undo_mgr());
    }
    mCellRangeSelected = false;
    mRangeStartCol = mRangeEndCol = mRangeStartRow = mRangeEndRow = -1;
    SetRCToolTip();
}

void EffectsGrid::ResizeSingleEffect(int position) {
    int time = mTimeline->GetAbsoluteTimeMSfromPosition(position);
    ResizeSingleEffectMS(time);
}

void EffectsGrid::ResizeSingleEffectMS(int timems) {
    if (mEffectLayer == nullptr) {
        return;
    }
    Effect* effect = mEffectLayer->GetEffect(mResizeEffectIndex);
    if (!effect)
        return;
    if (effect->IsLocked() || mEffectLayer->IsFixedTimingLayer())
        return;

    int time = mTimeline->RoundToMultipleOfPeriod(timems, mSequenceElements->GetFrequency());

    // These run inside the grid's live preview (BeginLivePreview), which
    // records the net change as one step when the drag ends.
    CommandExecutor& exec = mSequenceElements->GetCommandExecutor();

    if (wxGetKeyState(WXK_SHIFT) || mResizingMode == EFFECT_RESIZE_FADE_IN || mResizingMode == EFFECT_RESIZE_FADE_OUT) {
        int durationMS = effect->GetEndTimeMS() - effect->GetStartTimeMS();
        if (mResizingMode == EFFECT_RESIZE_LEFT || mResizingMode == EFFECT_RESIZE_LEFT_EDGE || mResizingMode == EFFECT_RESIZE_FADE_IN) {
            double deltaSec = (double)(time - mStartResizeTimeMS) / 1000.0;
            double newFadeInSec = std::max(0.0, std::min((double)durationMS / 1000.0, mStartFadeInSec + deltaSec));
            exec.SetEffectSetting(effect, "T_TEXTCTRL_Fadein", wxString::Format("%.2f", newFadeInSec).ToStdString());
        } else if (mResizingMode == EFFECT_RESIZE_RIGHT || mResizingMode == EFFECT_RESIZE_RIGHT_EDGE || mResizingMode == EFFECT_RESIZE_FADE_OUT) {
            double deltaSec = (double)(mStartResizeTimeMS - time) / 1000.0;
            double newFadeOutSec = std::max(0.0, std::min((double)durationMS / 1000.0, mStartFadeOutSec + deltaSec));
            exec.SetEffectSetting(effect, "T_TEXTCTRL_Fadeout", wxString::Format("%.2f", newFadeOutSec).ToStdString());
        }
        SetEffectStatusText(effect);
        Draw();
        return;
    }

    if (mResizingMode == EFFECT_RESIZE_LEFT || mResizingMode == EFFECT_RESIZE_LEFT_EDGE) {
        Effect* priorEffect = mEffectLayer->GetPriorEffect(mResizeEffectIndex);
        bool prevLocked = priorEffect != nullptr && priorEffect->IsLocked();
        int minimumTime = mEffectLayer->GetMinimumStartTimeMS(mResizeEffectIndex, mResizingMode == EFFECT_RESIZE_LEFT && !prevLocked, mSequenceElements->GetMinPeriod());
        // User has dragged left side to the right side exit
        if (time >= mEffectLayer->GetEffect(mResizeEffectIndex)->GetEndTimeMS()) {
            return;
        } else if (time >= minimumTime || minimumTime == NO_MIN_MAX_TIME) {
            if (time < 0) {
                // cannot have a starting time less than 0 or we cannot preview the effect or update the effect
                time = 0;
            }
            if (mEffectLayer->IsStartTimeLinked(mResizeEffectIndex) && mResizingMode == EFFECT_RESIZE_LEFT && !prevLocked) {
                exec.MoveEffect(priorEffect, priorEffect->GetStartTimeMS(), time);
            }
            Effect* eff = mEffectLayer->GetEffect(mResizeEffectIndex);
            exec.MoveEffect(eff, time, eff->GetEndTimeMS());
        } else {
            if (priorEffect != nullptr) {
                Effect* eff = mEffectLayer->GetEffect(mResizeEffectIndex);
                exec.MoveEffect(eff, priorEffect->GetEndTimeMS(), eff->GetEndTimeMS());
            }
        }
    } else if (mResizingMode == EFFECT_RESIZE_RIGHT || mResizingMode == EFFECT_RESIZE_RIGHT_EDGE) {
        Effect* nextEffect = mEffectLayer->GetNextEffect(mResizeEffectIndex);
        bool nextLocked = nextEffect != nullptr && nextEffect->IsLocked();
        int maximumTime = mEffectLayer->GetMaximumEndTimeMS(mResizeEffectIndex, mResizingMode == EFFECT_RESIZE_RIGHT && !nextLocked, mSequenceElements->GetMinPeriod());
        // User has dragged right side to the left side exit
        if (time <= mEffectLayer->GetEffect(mResizeEffectIndex)->GetStartTimeMS()) {
            return;
        } else if (time <= maximumTime || maximumTime == NO_MIN_MAX_TIME) {
            if (mEffectLayer->IsEndTimeLinked(mResizeEffectIndex) && mResizingMode == EFFECT_RESIZE_RIGHT && !nextLocked) {
                exec.MoveEffect(nextEffect, time, nextEffect->GetEndTimeMS());
            }
            Effect* eff = mEffectLayer->GetEffect(mResizeEffectIndex);
            exec.MoveEffect(eff, eff->GetStartTimeMS(), time);
        } else {
            if (nextEffect != nullptr) {
                Effect* eff = mEffectLayer->GetEffect(mResizeEffectIndex);
                exec.MoveEffect(eff, eff->GetStartTimeMS(), nextEffect->GetStartTimeMS());
            }
        }
    }

    Effect* eff = mEffectLayer->GetEffect(mResizeEffectIndex);
    if (eff != nullptr) {
        SetEffectStatusText(eff);
    }

    Draw();
    // Move time line and waveform to new position
    UpdateZoomPosition(time);
}

void EffectsGrid::RunMouseOverHitTests(int rowIndex, int x, int y) {
    // Cached stock cursors — constructing wxCursor(wxCURSOR_*) per
    // mouse-move event allocates a 16 KiB CGImage on macOS.
    static const wxCursor s_default(wxCURSOR_DEFAULT);
    static const wxCursor s_sizeWE(wxCURSOR_SIZEWE);
    static const wxCursor s_pointLeft(wxCURSOR_POINT_LEFT);
    static const wxCursor s_pointRight(wxCURSOR_POINT_RIGHT);
    static const wxCursor s_hand(wxCURSOR_HAND);

    int effectIndex;

    int time = mTimeline->GetRawTimeMSfromPosition(x);
    HitLocation selectionType = HitLocation::NONE;
    Effect* eff = GetEffectAtRowAndTime(rowIndex, time, effectIndex, selectionType, y);
    if (eff != nullptr) {
        mResizeEffectIndex = effectIndex;
        switch (selectionType) {
        case HitLocation::NONE:
            SetCursor(s_default);
            mResizingMode = EFFECT_RESIZE_NO;
            break;
        case HitLocation::FADE_IN_HANDLE:
            SetCursor(s_sizeWE);
            mResizingMode = EFFECT_RESIZE_FADE_IN;
            break;
        case HitLocation::FADE_OUT_HANDLE:
            SetCursor(s_sizeWE);
            mResizingMode = EFFECT_RESIZE_FADE_OUT;
            break;
        case HitLocation::LEFT_EDGE_DISCONNECT:
            SetCursor(s_pointLeft);
            mResizingMode = EFFECT_RESIZE_LEFT_EDGE;
            break;
        case HitLocation::LEFT_EDGE:
            SetCursor(s_sizeWE);
            mResizingMode = EFFECT_RESIZE_LEFT;
            break;
        case HitLocation::RIGHT_EDGE_DISCONNECT:
            SetCursor(s_pointRight);
            mResizingMode = EFFECT_RESIZE_RIGHT_EDGE;
            break;
        case HitLocation::RIGHT_EDGE:
            SetCursor(s_sizeWE);
            mResizingMode = EFFECT_RESIZE_RIGHT;
            break;
        case HitLocation::LEFT:
        case HitLocation::RIGHT:
            SetCursor(s_default);
            mResizingMode = EFFECT_RESIZE_NO;
            break;
        case HitLocation::CENTER:
            SetCursor(s_hand);
            mResizingMode = EFFECT_RESIZE_MOVE;
            break;
            // update effect details
        }
        SetEffectStatusText(eff);
    } else {
        if (xlights->GetFilename() != "") {
            xlights->SetStatusText(xlights->GetFilename(), true);
        } else {
            xlights->SetStatusText(xlights->CurrentDir, true);
        }
        SetCursor(s_default);
        mResizingMode = EFFECT_RESIZE_NO;
    }
}

void EffectsGrid::SetEffectStatusText(Effect* eff) const {
    if (eff != nullptr) {
        wxString columnInfo = "";
        int selectedTimingRow = mSequenceElements->GetSelectedTimingRow();
        if (selectedTimingRow >= 0) {
            EffectLayer* tel = mSequenceElements->GetVisibleEffectLayer(selectedTimingRow);
            if (tel != nullptr) {
                int startColumn = -1, endColumn = -1;
                int effectCount = tel->GetEffectCount();

                for (int i = 0; i < effectCount; i++) {
                    Effect* timingEffect = tel->GetEffect(i);

                    if (timingEffect->GetStartTimeMS() <= eff->GetStartTimeMS() &&
                        timingEffect->GetEndTimeMS() > eff->GetStartTimeMS()) {
                        startColumn = i;
                    }

                    if (timingEffect->GetStartTimeMS() < eff->GetEndTimeMS() &&
                        timingEffect->GetEndTimeMS() >= eff->GetEndTimeMS()) {
                        endColumn = i;

                        if (startColumn != -1)
                            break;
                    }
                }

                if (startColumn != -1 && endColumn != -1) {
                    int columnCount = endColumn - startColumn + 1;
                    bool isExactMatch = false;
                    if (startColumn >= 0 && startColumn < effectCount &&
                        endColumn >= 0 && endColumn < effectCount) {
                        isExactMatch =
                            (eff->GetStartTimeMS() == tel->GetEffect(startColumn)->GetStartTimeMS()) &&
                            (eff->GetEndTimeMS() == tel->GetEffect(endColumn)->GetEndTimeMS());
                    }

                    if (isExactMatch) {
                        columnInfo = wxString::Format(" spans: %d timing marks (exact)", columnCount);
                    } else {
                        columnInfo = wxString::Format(" spans: %d timing marks (partial)", columnCount);
                    }
                }
            }
        }

        wxString disabledStr = eff->IsEffectRenderDisabled() ? "DISABLED" : "";

        wxString fadeInfo = "";
        double fadeInTime = eff->GetSettings().GetDouble("T_TEXTCTRL_Fadein");
        double fadeOutTime = eff->GetSettings().GetDouble("T_TEXTCTRL_Fadeout");
        if (fadeInTime > 0) {
            fadeInfo += wxString::Format(" fadein: %.2fs", fadeInTime);
        }
        if (fadeOutTime > 0) {
            fadeInfo += wxString::Format(" fadeout: %.2fs", fadeOutTime);
        }

        wxString e = wxString::Format("start: %s end: %s duration: %s%s%s %s %s %s",
                                      FORMATTIME(eff->GetStartTimeMS()),
                                      FORMATTIME(eff->GetEndTimeMS()),
                                      FORMATTIME(eff->GetEndTimeMS() - eff->GetStartTimeMS()),
                                      columnInfo,
                                      fadeInfo,
                                      eff->GetEffectName(),
                                      eff->GetDescription(),
                                      disabledStr);
        xlights->SetStatusText(e, true);
    } else {
        if (xlights->GetFilename() != "") {
            xlights->SetStatusText(xlights->GetFilename(), true);
        } else {
            xlights->SetStatusText(xlights->CurrentDir, true);
        }
    }
}

void EffectsGrid::InsertEffectLayerAbove() {
    int row = mSelectedRow;
    if (row == -1 && mRangeStartRow == mRangeEndRow)
        row = mRangeStartRow; // +mSequenceElements->GetNumberOfTimingRows();
    if (row == -1)
        return;

    EffectLayer* el = mSequenceElements->GetEffectLayer(row);
    if (el == nullptr)
        return;
    Element* element = el->GetParentElement();
    if (element == nullptr)
        return;
    mSequenceElements->GetCommandExecutor().InsertLayer(element, el->GetLayerNumber() - 1, false);
    wxCommandEvent eventRowHeaderChanged(EVT_ROW_HEADINGS_CHANGED);
    wxPostEvent(this, eventRowHeaderChanged);
}

void EffectsGrid::InsertEffectLayerBelow() {
    int row = mSelectedRow;
    if (row == -1 && mRangeStartRow == mRangeEndRow)
        row = mRangeStartRow; // +mSequenceElements->GetNumberOfTimingRows();
    if (row == -1)
        return;

    EffectLayer* el = mSequenceElements->GetEffectLayer(row);
    if (el == nullptr)
        return;

    Element* element = el->GetParentElement();
    if (element == nullptr)
        return;

    // an index past the last layer appends
    mSequenceElements->GetCommandExecutor().InsertLayer(element, el->GetLayerNumber(), false);

    wxCommandEvent eventRowHeaderChanged(EVT_ROW_HEADINGS_CHANGED);
    wxPostEvent(this, eventRowHeaderChanged);
}

void EffectsGrid::ToggleExpandElement(RowHeading* rowHeading) {
    int row = mSelectedRow;
    if (row == -1 && mRangeStartRow == mRangeEndRow)
        row = mRangeStartRow; // +mSequenceElements->GetNumberOfTimingRows();
    if (row == -1)
        return;

    EffectLayer* el = mSequenceElements->GetEffectLayer(row);
    if (el == nullptr)
        return;

    Element* element = el->GetParentElement();
    if (element == nullptr)
        return;

    rowHeading->ToggleExpand(element);
}

void EffectsGrid::UpdateTimePosition(int time) const {
    // Update time selection
    wxCommandEvent eventTimeSelected(EVT_TIME_SELECTED);
    eventTimeSelected.SetInt(time);
    wxPostEvent(mParent, eventTimeSelected);
}

void EffectsGrid::UpdateMousePosition(int time) const {
    // Update time selection
    wxCommandEvent eventMousePos(EVT_MOUSE_POSITION);
    eventMousePos.SetInt(time);
    wxPostEvent(mParent, eventMousePos);
}
void EffectsGrid::CancelMouseOperations() {
    if (HasCapture()) {
        ReleaseMouse();
    }
    EndLivePreview();
    mDragging = false;
    mResizing = false;
    mDragDropping = false;
    mResizingMode = EFFECT_RESIZE_NO;
    mDragThresholdExceeded = false;
    mEffectLayer = nullptr;
    mResizeEffectIndex = -1;
    ((MainSequencer*)mParent)->PanelWaveForm->ClearEffectDragOverride();
    ResetEffectMoveDragState();
    static const wxCursor s_default(wxCURSOR_DEFAULT);
    SetCursor(s_default);
    mMouseOperationsCancelled = true;
}
bool EffectsGrid::CanDropEffect() const {
    return (mSequenceElements != nullptr && mDropStartTimeMS >= 0 && mDropRow >= mSequenceElements->GetNumberOfTimingRows());
}

void EffectsGrid::UpdateZoomPosition(int time) const {
    mTimeline->SetZoomMarkerMS(time);
}

void EffectsGrid::RestoreAdditiveDragBaseSelection() {
    if (!mDragging || !mDragAddToSelection) {
        return;
    }
    // Undo (Ctrl is already down) or a collaboration edit can delete effects mid-drag.
    const unsigned int changeCount = mSequenceElements->GetChangeCount() + mSequenceElements->GetMasterViewChangeCount();
    if (changeCount != mAdditiveDragBaseChangeCount) {
        mAdditiveDragBaseChangeCount = changeCount;
        std::erase_if(mAdditiveDragBaseSelection, [this](const auto& entry) { return !mSequenceElements->IsValidEffect(entry.first); });
    }
    // The selection values are bit flags (LT | RT == SELECTED), so OR-ing keeps whatever
    // the marquee selected and merges a saved edge into it.
    for (const auto& [effect, selection] : mAdditiveDragBaseSelection) {
        effect->SetSelected(effect->GetSelected() | selection);
    }
}

void EffectsGrid::EstablishSelectionRectangle() {
    mSequenceElements->UnSelectAllEffects();
    int first_row = mSequenceElements->GetFirstVisibleModelRow();
    int row1 = GetRow(mDragStartY);
    if (row1 >= mSequenceElements->GetNumberOfTimingRows()) {
        row1 += first_row;
    }
    int row2 = GetRow(mDragEndY);
    if (row2 >= mSequenceElements->GetNumberOfTimingRows()) {
        row2 += first_row;
    }
    if (row1 > row2) {
        std::swap(row1, row2);
    }
    mRangeStartRow = row1;
    mRangeCursorRow = row2;
    mRangeEndRow = row2;

    int startTime = GetDragStartTimeMS();
    int endTime = mTimeline->GetAbsoluteTimeMSfromPosition(mDragEndX);
    if (startTime > endTime) {
        std::swap(startTime, endTime);
    }

    if (mSequenceElements->GetSelectedTimingRow() >= 0) {
        EffectLayer* tel = mSequenceElements->GetVisibleEffectLayer(mSequenceElements->GetSelectedTimingRow());

        if (tel != nullptr) {
            if (tel->GetEffectCount() > 0) {
                int timingIndex1 = 0;
                int timingIndex2 = 0;
                if (tel->HitTestEffectByTime(startTime, timingIndex1) &&
                    tel->HitTestEffectByTime(endTime, timingIndex2)) {
                    mCellRangeSelected = true;
                    mRangeStartCol = timingIndex1;
                    mRangeCursorCol = timingIndex2;
                    mRangeEndCol = timingIndex2;
                    mDropStartTimeMS = tel->GetEffect(mRangeStartCol)->GetStartTimeMS(); // set for paste
                }
            }
        }
    }

    if (mRangeStartCol >= 0 && mRangeStartRow >= 0) {
        UpdateSelectedEffects();
    } else {
        mSequenceElements->SelectEffectsInRowAndTimeRange(row1, row2, startTime, endTime);
        RestoreAdditiveDragBaseSelection();
    }
    SetRCToolTip();
}

void EffectsGrid::UpdateSelectionRectangle() {
    if (mSequenceElements == nullptr || mTimeline == nullptr) {
        return;
    }
    // mSelectedEffect stays null until FinishMarquee, so nothing sees an effect the panels do not show.
    UnselectEffect();
    mMarqueePrimary = nullptr;
    bool clearPanels = false;
    mSequenceElements->UnSelectAllEffects();

    if (GetRow(mDragEndY) < mSequenceElements->GetNumberOfTimingRows()) {
        mRangeEndRow = GetRow(mDragEndY);
    } else {
        mRangeEndRow = GetRow(mDragEndY) + mSequenceElements->GetFirstVisibleModelRow();
    }

    if (mRangeEndRow >= mSequenceElements->GetRowInformationSize()) {
        mRangeEndRow = mSequenceElements->GetRowInformationSize() - 1;
    }

    // A drag that started outside the marks has no start cell, so it selects by time
    if (mSequenceElements->GetNumberOfActiveTimingEffects() > 0 && mRangeStartCol >= 0) {
        EffectLayer* tel = mSequenceElements->GetVisibleEffectLayer(mSequenceElements->GetSelectedTimingRow());
        if (tel != nullptr) {
            int time = mTimeline->GetAbsoluteTimeMSfromPosition(mDragEndX);
            int timingIndex = 0;
            if (tel->HitTestEffectByTime(time, timingIndex)) {
                mRangeEndCol = timingIndex;
            }
            int num_selected = SelectEffectsInCellRange();
            if (num_selected == 1) { // we don't know what to preview unless only 1 effect is selected
                mMarqueePrimary = FindFirstSelectedEffect();
            }
            clearPanels = num_selected >= 0;
        }
        RestoreAdditiveDragBaseSelection();
    } else {
        int row1 = mRangeStartRow;
        int row2 = mRangeEndRow;
        if (row1 > row2) {
            std::swap(row1, row2);
        }

        int startTime = GetDragStartTimeMS();
        int endTime = mTimeline->GetAbsoluteTimeMSfromPosition(mDragEndX);
        if (startTime > endTime) {
            std::swap(startTime, endTime);
        }
        // Choose the panel's effect before the saved selection is restored, so it is one the marquee picked.
        if (mSequenceElements->SelectEffectsInRowAndTimeRange(row1, row2, startTime, endTime)) {
            mMarqueePrimary = FindFirstSelectedEffect();
            clearPanels = mMarqueePrimary != nullptr;
        }
        RestoreAdditiveDragBaseSelection();
    }
    // Forced, as the frame can still have an effect that the grid no longer has. Once per drag is enough.
    if (clearPanels && !std::exchange(mMarqueeActive, true)) {
        UnselectEffect(true);
    }
    SetRCToolTip();
}

void EffectsGrid::FinishMarquee() {
    // Reset first: loading the panels can open a dialog, which gets back here if it takes the mouse capture.
    const bool active = std::exchange(mMarqueeActive, false);
    Effect* effect = std::exchange(mMarqueePrimary, nullptr);
    if (!active || effect == nullptr || mSequenceElements == nullptr || xlights == nullptr || xlights->IsExiting()) {
        return;
    }
    // An edit since the last step of the drag may have deleted the effect, so check the pointer before using it.
    if (!mSequenceElements->IsValidEffect(effect) || effect->GetSelected() == EFFECT_NOT_SELECTED) {
        return;
    }
    ShowSelectedEffect(effect);
    ((MainSequencer*)mParent)->PanelWaveForm->Refresh(); // it marks the selected effect's start and end
}

void EffectsGrid::DropMarquee() {
    mMarqueeActive = false;
    mMarqueePrimary = nullptr;
}

void EffectsGrid::SetRCToolTip() {
    // Bail while the app is exiting: the parent window hierarchy / native peer may be
    // mid-teardown, making IsShownOnScreen() (parent walk) and SetToolTip() unsafe.
    if (mSequenceElements == nullptr || (xlights != nullptr && xlights->IsExiting()) || !IsShownOnScreen()) {
        return;
    }

    int selectedRow = mSequenceElements->GetSelectedTimingRow();

    const int x = std::abs(mRangeEndCol - mRangeStartCol) + 1;
    const int y = std::abs(mRangeEndRow - mRangeStartRow) + 1;

    if (!mCellRangeSelected ||
        mPartialCellSelected ||
        mRangeStartCol < 0 ||
        (x == 1 && y == 1) ||
        selectedRow < 0) {
        UnsetToolTip();
    } else {
        SetToolTip(wxString::Format("%dC x %dR", x, y));
    }
}

// Returns the number of effects selected, or -1 if the range has no model rows.
int EffectsGrid::SelectEffectsInCellRange() {
    mSequenceElements->UnSelectAllEffects();
    if (mRangeStartCol < 0 || mRangeStartRow < 0) {
        return -1;
    }
    int start_row = mRangeStartRow;
    int end_row = mRangeEndRow;
    int start_col = mRangeStartCol;
    int end_col = mRangeEndCol;
    if (start_row > end_row) {
        std::swap(start_row, end_row);
    }
    if (start_col > end_col) {
        std::swap(start_col, end_col);
    }
    int adjusted_start_row = std::max(start_row, mSequenceElements->GetNumberOfTimingRows());
    if (end_row < adjusted_start_row) {
        return -1;
    }
    return mSequenceElements->SelectEffectsInRowAndColumnRange(adjusted_start_row, end_row, start_col, end_col);
}

void EffectsGrid::UpdateSelectedEffects() {
    mSelectedEffect = nullptr;
    DropMarquee();
    int num_selected = SelectEffectsInCellRange();
    if (num_selected == 1) {
        ShowSelectedEffect(FindFirstSelectedEffect());
    } else if (num_selected >= 0) { // we don't know what to preview unless only 1 effect is selected
        UnselectEffect(true);
    }
    RestoreAdditiveDragBaseSelection();
}

int EffectsGrid::GetLayerRow(const EffectLayer* layer) const {
    for (int row = 0; row < mSequenceElements->GetRowInformationSize(); row++) {
        if (mSequenceElements->GetEffectLayer(row) == layer) {
            return row;
        }
    }
    return -1;
}

void EffectsGrid::TimingRowsChanged(const SequenceElements::TimingRowsChange& change) {
    if (change.modelRows != 0 && HasCapture()) {
        // The rows moved away under a drag
        CancelMouseOperations();
    }
    mSelectedRow = change.Row(mSelectedRow);

    const bool hadRange = mRangeStartRow >= 0;
    mRangeStartRow = change.Row(mRangeStartRow);
    mRangeEndRow = change.Row(mRangeEndRow);
    mRangeCursorRow = change.Row(mRangeCursorRow);
    if (hadRange && (mRangeStartRow < 0 || mRangeEndRow < 0)) {
        mCellRangeSelected = false;
        mRangeStartCol = mRangeEndCol = mRangeStartRow = mRangeEndRow = -1;
        mDragStartX = -1; // shift-click starts a new range
    }

    const bool hadDropRow = mDropRow >= 0;
    mDropRow = change.VisibleRow(mDropRow);
    if (hadDropRow && mDropRow < 0) {
        mPartialCellSelected = false;
    }
}

int EffectsGrid::GetEffectRow(Effect* ef) {
    for (int row = mSequenceElements->GetNumberOfTimingRows(); row < mSequenceElements->GetRowInformationSize(); row++) {
        EffectLayer* el = mSequenceElements->GetEffectLayer(row);
        for (int i = 0; i < el->GetEffectCount(); ++i) {
            if (el->GetEffect(i) == ef) {
                return row;
            }
        }
    }
    return -1;
}

Effect* EffectsGrid::FindFirstSelectedEffect() const {
    for (int row = mSequenceElements->GetNumberOfTimingRows(); row < mSequenceElements->GetRowInformationSize(); row++) {
        EffectLayer* el = mSequenceElements->GetEffectLayer(row);
        for (int i = 0; i < el->GetEffectCount(); ++i) {
            Effect* eff = el->GetEffect(i);
            if (eff->GetSelected() != EFFECT_NOT_SELECTED) {
                return eff;
            }
        }
    }
    return nullptr;
}

void EffectsGrid::ShowSelectedEffect(Effect* effect) {
    int row = effect == nullptr ? -1 : GetEffectRow(effect);
    if (row < 0) {
        return;
    }
    Element* element = effect->GetParentEffectLayer()->GetParentElement();
    mSelectedRow = row;
    mSelectedEffect = effect;
    RaiseSelectedEffectChanged(effect, false);
    RaisePlayModelEffect(element, effect, false);
    RaiseSelectedRowChanged(element);
}

void EffectsGrid::RaiseSelectedRowChanged(Element* element) {
    wxCommandEvent eventRowChanged(EVT_SELECTED_ROW_CHANGED);
    eventRowChanged.SetInt(mSelectedRow);
    eventRowChanged.SetString(element->GetModelName());
    wxPostEvent(GetParent(), eventRowChanged);
}

void EffectsGrid::ForceRefresh() {
    if (xlights->GetPlayStatus() != PLAY_TYPE_EFFECT && xlights->GetPlayStatus() != PLAY_TYPE_MODEL) {
        if (mDragging) {
            UpdateSelectionRectangle();
        }
    }
    Draw();
}

void EffectsGrid::SetTimeline(TimeLine* timeline) {
    mTimeline = timeline;
}

void EffectsGrid::SetSequenceElements(SequenceElements* elements) {
    mSequenceElements = elements;
}

void EffectsGrid::SetStartPixelOffset(int offset) {
    mStartPixelOffset = offset;
}

void EffectsGrid::DrawLines(xlGraphicsContext* ctx) const {
    // Draw Horizontal lines
    int x1 = 0;
    int x2 = mWindowWidth - 1;
    int y;
    bool shaded = true;

    backgrounds->PreAlloc(mSequenceElements->GetVisibleRowInformationSize() * 6);

    // Every element and every strand or node row starts a new band; an element's other layers share its band.
    auto startsBand = [](const Row_Information_Struct* ri) {
        return ri->strandIndex != -1 || ri->layerIndex == 0;
    };
    // Count the bands scrolled off the top too, so each row keeps its shade while scrolling
    const int timingRows = mSequenceElements->GetNumberOfTimingRows();
    const int firstModelRow = mSequenceElements->GetFirstVisibleModelRow();

    xlColor color(33, 33, 33);
    for (int row = 0; row < (int)mSequenceElements->GetVisibleRowInformationSize(); row++) {
        Row_Information_Struct* ri = mSequenceElements->GetVisibleRowInformation(row);
        y = row * DEFAULT_ROW_HEADING_HEIGHT;

        if (row < timingRows) {
            // By its place among all tracks, so that it keeps its shade while the timing rows scroll
            shaded = ri->colorIndex % 2 != 0;
        } else if (row == timingRows) {
            const int allTimingRows = mSequenceElements->GetTotalNumberOfTimingRows();
            if (allTimingRows > 0) {
                shaded = mSequenceElements->GetAllRowInformation(allTimingRows - 1)->colorIndex % 2 != 0;
            }
            for (int hidden = timingRows; hidden < timingRows + firstModelRow; hidden++) {
                const Row_Information_Struct* hri = mSequenceElements->GetRowInformation(hidden);
                if (hri != nullptr && startsBand(hri)) {
                    shaded = !shaded;
                }
            }
        }
        if (row >= timingRows && startsBand(ri)) {
            shaded = !shaded;
        }
        if (shaded) {
            backgrounds->AddRectAsTriangles(x1, y, x2, y + DEFAULT_ROW_HEADING_HEIGHT, color);
        }
    }
    float gridSize = 0.5f / translateToBacking(1.0);
    color = xlights->color_mgr.GetColor(ColorManager::COLOR_GRIDLINES);
    for (int row = 0; row < (int)mSequenceElements->GetVisibleRowInformationSize(); row++) {
        y = (row + 1) * DEFAULT_ROW_HEADING_HEIGHT;
        backgrounds->AddRectAsTriangles(x1, y - gridSize, x2, y + gridSize, color);
    }

    // Draw vertical lines
    int y1 = 0;
    int y2 = mWindowHeight - 1;
    for (size_t x3 = 0; x3 < mWindowWidth; x3++) {
        // Draw hash marks
        if ((x3 + mStartPixelOffset) % (PIXELS_PER_MAJOR_HASH) == 0) {
            backgrounds->AddRectAsTriangles(x3 - gridSize, y1, x3 + gridSize, y2, color);
        }
    }
}

void EffectsGrid::DrawPlayMarker(xlGraphicsContext* ctx) const {
    xlColor play_line = xlRED;
    int play_pos = mTimeline->GetPlayMarker();
    if (play_pos > 0) {
        xlVertexAccumulator* va = ctx->createVertexAccumulator();
        va->AddVertex(play_pos, 0);
        va->AddVertex(play_pos, mWindowHeight);
        ctx->drawLines(va, play_line);
        delete va;
    }
}

int EffectsGrid::DrawEffectBackground(const Row_Information_Struct* ri, const Model* m, const Effect* e,
                                      int x1, int y1, int x2, int y2,
                                      xlVertexColorAccumulator* backgrounds) const {
    RenderableEffect* ef = xlights->GetEffectManager()[e->GetEffectIndex()];
    if (e->GetPaletteSize() == 0 && (ef == nullptr || ef->BackgroundNeedsPalette())) {
        // if there are no colors selected, none of the "backgrounds" make sense.  Don't draw
        // the background and instead make sure the icon is displayed to the user knows they
        // need to make some decisions about the colors to be used.
        return 1;
    }

    xlColor colorMask = xlColor::NilColor();
    if (m != nullptr) {
        if (m->GetDisplayAs() == DisplayAsType::ChannelBlock) {
            StrandElement* se = dynamic_cast<StrandElement*>(ri->element);
            if (se != nullptr) {
                colorMask = m->GetNodeMaskColor(se->GetStrand());
            } else {
                colorMask = xlWHITE;
            }
        } else {
            if (wxString(m->GetStringType()).StartsWith("Single Color") || m->GetStringType() == "Node Single Color") {
                colorMask = m->GetNodeMaskColor(0);
            }
        }
    }
    int result = ef == nullptr ? 1 : ef->DrawEffectBackground(e, x1, y1, x2, y2, *backgrounds, (colorMask.IsNilColor() ? nullptr : &colorMask), xlights->IsDrawRamps());

    return result;
}

static float ComputeFontSize(int& toffset, const float factor, const double scaling) {
    double fontSize = DEFAULT_ROW_HEADING_HEIGHT - 10 * scaling;
    toffset = 0;
    if (fontSize < 10 * scaling) {
        if (factor > 1.5) {
            fontSize = 9 * scaling;
            toffset = 1;
        } else {
            fontSize = 10 * scaling;
            toffset = 2;
        }
    }
    return fontSize;
}

void EffectsGrid::DrawEffects(xlGraphicsContext* ctx) {
    int width = getWidth();
    DrawHiddenTimingLines();
    for (int row = 0; row < (int)mSequenceElements->GetVisibleRowInformationSize(); row++) {
        Row_Information_Struct* ri = mSequenceElements->GetVisibleRowInformation(row);
        if (ri->element->GetType() == ElementType::ELEMENT_TYPE_TIMING) {
            DrawTimingEffects(row);
        } else {
            EffectLayer* effectLayer = mSequenceElements->GetEffectLayer(ri);
            if (effectLayer == nullptr) {
                continue;
            }
            lines->PreAlloc(effectLayer->GetEffectCount() * 16);
            selectedLinesFixed->PreAlloc(effectLayer->GetEffectCount() * 16);
            selectedLinesLocked->PreAlloc(effectLayer->GetEffectCount() * 16);
            linesLocked->PreAlloc(effectLayer->GetEffectCount() * 16);
            selectedLinesDisabled->PreAlloc(effectLayer->GetEffectCount() * 16);
            linesDisabled->PreAlloc(effectLayer->GetEffectCount() * 16);
            selectedLines->PreAlloc(effectLayer->GetEffectCount() * 16);
            selectFocusLines->PreAlloc(16);
            selectFocusLinesLocked->PreAlloc(16);
            selectFocusLinesDisabled->PreAlloc(16);

            xlVertexAccumulator* linesRight;
            xlVertexAccumulator* linesLeft;
            xlVertexAccumulator* linesCenter;
            int y1 = (row * DEFAULT_ROW_HEADING_HEIGHT) + 2;
            int y2 = ((row + 1) * DEFAULT_ROW_HEADING_HEIGHT) - 2;
            int y = (row * DEFAULT_ROW_HEADING_HEIGHT) + (DEFAULT_ROW_HEADING_HEIGHT / 2);

            if (mGridNodeValues && ri->nodeIndex != -1) {
                std::vector<xlColor> colors;
                std::vector<double> xs;
                StrandElement* se = dynamic_cast<StrandElement*>(ri->element);
                Model* m = xlights->GetModel(ri->element->GetModelName());
                SingleLineModel ssModel(m->GetModelManager());
                ssModel.Reset(1, *m, se->GetStrand(), ri->nodeIndex);
                xlColor maskColor = m->GetNodeMaskColor(se->GetStrand());
                xlColor lastColor;
                for (size_t f = 0; f < seqData->NumFrames(); f++) {
                    ssModel.SetNodeColorsFromFrame((*seqData)[f][0], seqData->NumChannels());
                    xlColor c = ssModel.GetNodeColor(0);
                    c.ApplyMask(&maskColor);
                    if (f == 0) {
                        colors.push_back(c);
                        lastColor = c;
                    } else if (c != lastColor) {
                        colors.push_back(c);
                        lastColor = c;
                        int timems = f * seqData->FrameTime();
                        xs.push_back(mTimeline->GetPositionFromTimeMS(timems));
                    }
                }
                int timems = seqData->NumFrames() * seqData->FrameTime();
                xs.push_back(mTimeline->GetPositionFromTimeMS(timems));

                backgrounds->PreAlloc(xs.size() * 6);
                float y1a = (row * DEFAULT_ROW_HEADING_HEIGHT) + 3;
                float y2a = ((row + 1) * DEFAULT_ROW_HEADING_HEIGHT) - 3;
                float x = mTimeline->GetPositionFromTimeMS(0);
                for (size_t n = 0; n < xs.size(); n++) {
                    int x2 = xs[n];
                    if (x2 >= 0) {
                        if (colors.size() < n) {
                            // that wont work
                        } else {
                            backgrounds->AddRectAsTriangles(x, y1a, x2, y2a, colors[n]);
                        }
                    }
                    x = x2;
                    if (x > width) {
                        break;
                    }
                }
            }

            const Model* rowModel = mGridIconBackgrounds ? xlights->GetModel(ri->element->GetModelName()) : nullptr;
            for (int effectIndex = 0; effectIndex < effectLayer->GetEffectCount(); effectIndex++) {
                Effect* e = effectLayer->GetEffect(effectIndex);
                EFFECT_SCREEN_MODE mode;

                int x1, x2, x3, x4;
                mTimeline->GetPositionsFromTimeRange(effectLayer->GetEffect(effectIndex)->GetStartTimeMS(),
                                                     effectLayer->GetEffect(effectIndex)->GetEndTimeMS(), mode, x1, x2, x3, x4);
                int x = x2 - x1;

                // the effects are not always in time order, so one past the view does not end the row
                if (mode == EFFECT_SCREEN_MODE::SCREEN_L_R_OFF) {
                    continue;
                }
                // Draw Left line
                if (e == mSelectedEffect || e == mMarqueePrimary) {
                    if (effectLayer->GetEffect(effectIndex)->IsRenderDisabled()) {
                        linesLeft = effectLayer->GetEffect(effectIndex)->GetSelected() == EFFECT_NOT_SELECTED ||
                                            effectLayer->GetEffect(effectIndex)->GetSelected() == EFFECT_RT_SELECTED
                                        ? linesDisabled
                                        : selectFocusLinesDisabled;
                        linesRight = effectLayer->GetEffect(effectIndex)->GetSelected() == EFFECT_NOT_SELECTED ||
                                             effectLayer->GetEffect(effectIndex)->GetSelected() == EFFECT_LT_SELECTED
                                         ? linesDisabled
                                         : selectFocusLinesDisabled;
                        linesCenter = effectLayer->GetEffect(effectIndex)->GetSelected() == EFFECT_SELECTED ? selectFocusLinesDisabled : linesDisabled;
                    } else if (effectLayer->GetEffect(effectIndex)->IsLocked()) {
                        linesLeft = effectLayer->GetEffect(effectIndex)->GetSelected() == EFFECT_NOT_SELECTED ||
                                            effectLayer->GetEffect(effectIndex)->GetSelected() == EFFECT_RT_SELECTED
                                        ? linesLocked
                                        : selectFocusLinesLocked;
                        linesRight = effectLayer->GetEffect(effectIndex)->GetSelected() == EFFECT_NOT_SELECTED ||
                                             effectLayer->GetEffect(effectIndex)->GetSelected() == EFFECT_LT_SELECTED
                                         ? linesLocked
                                         : selectFocusLinesLocked;
                        linesCenter = effectLayer->GetEffect(effectIndex)->GetSelected() == EFFECT_SELECTED ? selectFocusLinesLocked : linesLocked;
                    } else {
                        linesLeft = effectLayer->GetEffect(effectIndex)->GetSelected() == EFFECT_NOT_SELECTED ||
                                            effectLayer->GetEffect(effectIndex)->GetSelected() == EFFECT_RT_SELECTED
                                        ? lines
                                        : selectFocusLines;
                        linesRight = effectLayer->GetEffect(effectIndex)->GetSelected() == EFFECT_NOT_SELECTED ||
                                             effectLayer->GetEffect(effectIndex)->GetSelected() == EFFECT_LT_SELECTED
                                         ? lines
                                         : selectFocusLines;
                        linesCenter = effectLayer->GetEffect(effectIndex)->GetSelected() == EFFECT_SELECTED ? selectFocusLines : lines;
                    }
                } else {
                    if (effectLayer->GetEffect(effectIndex)->IsRenderDisabled()) {
                        linesLeft = effectLayer->GetEffect(effectIndex)->GetSelected() == EFFECT_NOT_SELECTED ||
                                            effectLayer->GetEffect(effectIndex)->GetSelected() == EFFECT_RT_SELECTED
                                        ? linesDisabled
                                        : selectedLinesDisabled;
                        linesRight = effectLayer->GetEffect(effectIndex)->GetSelected() == EFFECT_NOT_SELECTED ||
                                             effectLayer->GetEffect(effectIndex)->GetSelected() == EFFECT_LT_SELECTED
                                         ? linesDisabled
                                         : selectedLinesDisabled;
                        linesCenter = effectLayer->GetEffect(effectIndex)->GetSelected() == EFFECT_SELECTED ? selectedLinesDisabled : linesDisabled;
                    } else if (effectLayer->GetEffect(effectIndex)->IsLocked()) {
                        linesLeft = effectLayer->GetEffect(effectIndex)->GetSelected() == EFFECT_NOT_SELECTED ||
                                            effectLayer->GetEffect(effectIndex)->GetSelected() == EFFECT_RT_SELECTED
                                        ? linesLocked
                                        : selectedLinesLocked;
                        linesRight = effectLayer->GetEffect(effectIndex)->GetSelected() == EFFECT_NOT_SELECTED ||
                                             effectLayer->GetEffect(effectIndex)->GetSelected() == EFFECT_LT_SELECTED
                                         ? linesLocked
                                         : selectedLinesLocked;
                        linesCenter = effectLayer->GetEffect(effectIndex)->GetSelected() == EFFECT_SELECTED ? selectedLinesLocked : linesLocked;
                    } else {
                        linesLeft = effectLayer->GetEffect(effectIndex)->GetSelected() == EFFECT_NOT_SELECTED ||
                                            effectLayer->GetEffect(effectIndex)->GetSelected() == EFFECT_RT_SELECTED
                                        ? lines
                                        : selectedLines;
                        linesRight = effectLayer->GetEffect(effectIndex)->GetSelected() == EFFECT_NOT_SELECTED ||
                                             effectLayer->GetEffect(effectIndex)->GetSelected() == EFFECT_LT_SELECTED
                                         ? lines
                                         : selectedLines;
                        linesCenter = effectLayer->GetEffect(effectIndex)->GetSelected() == EFFECT_SELECTED ? selectedLines : lines;
                    }
                }

                int drawIcon = 1;
                if (mGridIconBackgrounds && (ri->nodeIndex == -1 || !mGridNodeValues)) {
                    drawIcon = DrawEffectBackground(ri, rowModel, e, x3, y1, x4, y2, backgrounds);
                }
                if (mGridNodeValues && ri->nodeIndex != -1) {
                    drawIcon = 2;
                }

                if (drawIcon == 2 && xlights->IsACActive()) {
                    drawIcon = 0;
                }

                if (mode != EFFECT_SCREEN_MODE::SCREEN_L_R_OFF) {
                    if (mode == EFFECT_SCREEN_MODE::SCREEN_L_R_ON || mode == EFFECT_SCREEN_MODE::SCREEN_L_ON) {
                        if (effectIndex > 0) {
                            // Draw left line if effect has different start time then previous effect or
                            // previous effect was not selected, or only left was selected
                            if (effectLayer->GetEffect(effectIndex)->GetStartTimeMS() != effectLayer->GetEffect(effectIndex - 1)->GetEndTimeMS() ||
                                effectLayer->GetEffect(effectIndex - 1)->GetSelected() == EFFECT_NOT_SELECTED ||
                                effectLayer->GetEffect(effectIndex - 1)->GetSelected() == EFFECT_LT_SELECTED) {
                                linesLeft->AddVertex(x1, y1);
                                linesLeft->AddVertex(x1, y2);
                            }
                        } else {
                            linesLeft->AddVertex(x1, y1);
                            linesLeft->AddVertex(x1, y2);
                        }
                    }

                    // Draw Right line
                    if (mode == EFFECT_SCREEN_MODE::SCREEN_L_R_ON || mode == EFFECT_SCREEN_MODE::SCREEN_R_ON) {
                        linesRight->AddVertex(x2, y1);
                        linesRight->AddVertex(x2, y2);
                    }

                    // Draw horizontal
                    if (mode != EFFECT_SCREEN_MODE::SCREEN_L_R_OFF) {
                        if (drawIcon) {
                            if (x > (DEFAULT_ROW_HEADING_HEIGHT + 4)) {
                                double sz = (DEFAULT_ROW_HEADING_HEIGHT - 6.0) / (2.0 * drawIcon) + 1.0;

                                double xl = (x1 + x2) / 2.0 - sz;
                                double xr = (x1 + x2) / 2.0 + sz;

                                effectIcons->AddTexture(xl, y - sz, xr, y + sz,
                                                        effectIconLocations[e->GetEffectIndex()][0],
                                                        effectIconLocations[e->GetEffectIndex()][1],
                                                        effectIconLocations[e->GetEffectIndex()][0] + 64.0f / 512.0f,
                                                        effectIconLocations[e->GetEffectIndex()][1] + 64.0f / 512.0f);

                                linesLeft->AddVertex(x1, y);
                                linesLeft->AddVertex((x1 + x2) / 2.0 - sz, y);

                                linesRight->AddVertex((x1 + x2) / 2.0 + sz, y);
                                linesRight->AddVertex(x2, y);

                                lines->AddRectAsLines(xl - 0.4, y - sz - 0.4, xr + 0.4, y + sz + 0.4);
                            } else if (x > MINIMUM_EFFECT_WIDTH_FOR_SMALL_RECT) {
                                linesLeft->AddVertex(x1, y);
                                linesLeft->AddVertex(x1 + (x / 2) - 1, y);

                                linesRight->AddVertex(x1 + (x / 2) + 1, y);
                                linesRight->AddVertex(x2, y);
                                float sz = 1;
                                float xl = x1 + (x / 2) - 1;
                                float xr = x1 + (x / 2) + 1;

                                effectIcons->AddTexture(xl, y - sz, xr, y + sz,
                                                        effectIconLocations[e->GetEffectIndex()][0],
                                                        effectIconLocations[e->GetEffectIndex()][1],
                                                        effectIconLocations[e->GetEffectIndex()][0] + 64.0f / 512.0f,
                                                        effectIconLocations[e->GetEffectIndex()][1] + 64.0f / 512.0f);
                                lines->AddRectAsLines(xl - 0.4, y - sz - 0.4, xr + 0.4, y + sz + 0.4);
                            } else {
                                linesCenter->AddVertex(x1, y);
                                linesCenter->AddVertex(x2, y);
                            }
                        }
                    }
                }
                if (e->IsLinkedToSymbol() && x > MINIMUM_EFFECT_WIDTH_FOR_SMALL_RECT) {
                    float indicatorSize = 6.0f;
                    xlColor symbolColor(0, 200, 255);
                    backgrounds->AddVertex(x2 - indicatorSize, y2, symbolColor);
                    backgrounds->AddVertex(x2, y2, symbolColor);
                    backgrounds->AddVertex(x2, y2 - indicatorSize, symbolColor);
                }

                DrawFadeHints(e, x3, y1, x4, y2, backgrounds);
            }
            if ((mDragDropping || mPartialCellSelected) && mDropRow == row) {
                int y3 = row * DEFAULT_ROW_HEADING_HEIGHT;
                xlColor highlight_color;
                int selected_timing_row = mSequenceElements->GetSelectedTimingRow();
                if (selected_timing_row >= 0) {
                    highlight_color = xlights->color_mgr.GetTimingColor(mSequenceElements->GetVisibleRowInformation(selected_timing_row)->colorIndex);
                } else {
                    highlight_color = xlights->color_mgr.GetTimingColor(0);
                }
                highlight_color.alpha = TIMING_ALPHA;
                int dropStartX = mDropStartX;
                int dropEndX = mDropEndX;
                if (!mDragDropping) {
                    // a selected empty cell must follow the timeline when it scrolls
                    dropStartX = mTimeline->GetPositionFromTimeMS(mDropStartTimeMS);
                    dropEndX = mTimeline->GetPositionFromTimeMS(mDropEndTimeMS);
                }
                selectedBoxes->AddRectAsTriangles(dropStartX, y3, dropEndX, y3 + DEFAULT_ROW_HEADING_HEIGHT, highlight_color);
            }
        }
    }
    // The headings mark the drop row and the rows that have effects
    RowHeading* headings = xLightsApp::GetFrame()->GetMainSequencer()->PanelRowHeadings;
    if (GetDropRow() != mHeadingDropRow) {
        mHeadingDropRow = GetDropRow();
        headings->Refresh(false);
    }
    if (mSequenceElements->GetChangeCount() != mHeadingChangeCount) {
        mHeadingChangeCount = mSequenceElements->GetChangeCount();
        if (!headings->AreRowMarksDrawn()) {
            headings->Refresh(false);
        }
    }
    ctx->enableBlending();
    ctx->drawTriangles(backgrounds->Flush());
    ctx->disableBlending();
    ctx->drawTexture(effectIcons->Flush(), effectIconTexture);
    ctx->drawLines(lines->Flush(), xlights->color_mgr.GetColor(ColorManager::COLOR_EFFECT_DEFAULT));
    ctx->drawLines(linesDisabled->Flush(), xlights->color_mgr.GetColor(ColorManager::COLOR_DISABLED_EFFECT));
    ctx->drawLines(linesLocked->Flush(), xlights->color_mgr.GetColor(ColorManager::COLOR_LOCKED_EFFECT));

    ctx->drawLines(selectFocusLines->Flush(), xlights->color_mgr.GetColor(ColorManager::COLOR_REFERENCE_EFFECT));
    ctx->drawLines(selectFocusLinesLocked->Flush(), xlights->color_mgr.GetColor(ColorManager::COLOR_REFERENCE_EFFECT_LOCKED));
    ctx->drawLines(selectFocusLinesDisabled->Flush(), xlights->color_mgr.GetColor(ColorManager::COLOR_REFERENCE_EFFECT_DISABLED));

    ctx->drawLines(selectedLines->Flush(), xlights->color_mgr.GetColor(ColorManager::COLOR_EFFECT_SELECTED));
    ctx->drawLines(selectedLinesLocked->Flush(), xlights->color_mgr.GetColor(ColorManager::COLOR_EFFECT_SELECTED_LOCKED));
    ctx->drawLines(selectedLinesFixed->Flush(), xlights->color_mgr.GetColor(ColorManager::COLOR_EFFECT_SELECTED_FIXED));
    ctx->drawLines(selectedLinesDisabled->Flush(), xlights->color_mgr.GetColor(ColorManager::COLOR_EFFECT_SELECTED_DISABLED));

    ctx->drawLines(timingEffLines->Flush(), xlights->color_mgr.GetColor(ColorManager::COLOR_TIMING_DEFAULT));
    ctx->enableBlending();
    ctx->drawLines(timingLines->Flush());

    ctx->drawTexture(texts->Flush(), fontTexture);
    ctx->drawTriangles(selectedBoxes->Flush());
    ctx->disableBlending();
}

void EffectsGrid::DrawFadeHints(Effect* e, int x1, int y1, int x2, int y2, xlVertexColorAccumulator* backgrounds) const {
    if (xlights->IsSuppressFadeHints())
        return;
    const SettingsMap& sm(e->GetSettings());
    int inTransitionEnd = 0, outTransitionStart = 0;
    double fadeInTime = sm.GetDouble("T_TEXTCTRL_Fadein");
    if (fadeInTime != 0.) {
        double fadeInTimeMS = fadeInTime * 1000;
        int durationMS = e->GetEndTimeMS() - e->GetStartTimeMS();
        if (durationMS > 0) {
            double pct = std::min(fadeInTimeMS / durationMS, 1.);
            int width = int(pct * (x2 - x1));
            inTransitionEnd = x1 + width;
            backgrounds->AddRectAsTriangles(x1, y1, inTransitionEnd, y1 + 2, xlGREEN);
            backgrounds->AddRectAsTriangles(x1, y1 + 2, inTransitionEnd, y1 + 3, xlBLACK);
        }
    }
    double fadeOutTime = sm.GetDouble("T_TEXTCTRL_Fadeout");
    if (fadeOutTime != 0.) {
        double fadeOutTimeMS = fadeOutTime * 1000;
        int durationMS = e->GetEndTimeMS() - e->GetStartTimeMS();
        if (durationMS > 0) {
            double pct = std::min(fadeOutTimeMS / durationMS, 1.);
            int width = int(pct * (x2 - x1));
            outTransitionStart = x2 - width;
            backgrounds->AddRectAsTriangles(outTransitionStart, y1, x2, y1 + 2, xlRED);
            backgrounds->AddRectAsTriangles(outTransitionStart, y1 + 2, x2, y1 + 3, xlBLACK);
        }
    }

    if (fadeInTime != 0. && fadeOutTime != 0. && inTransitionEnd > outTransitionStart) {
        backgrounds->AddRectAsTriangles(outTransitionStart, y1, inTransitionEnd, y1 + 2, xlYELLOW);
        backgrounds->AddRectAsTriangles(outTransitionStart, y1 + 2, inTransitionEnd, y1 + 3, xlBLACK);
    }

    int centerY = y1 - 2 + FADE_HANDLE_CENTER_Y_OFFSET;
    auto drawDiamond = [&](int cx, int cy, int size, const xlColor& color) {
        int szBorder = size + 1;
        backgrounds->AddVertex(cx, cy - szBorder, xlBLACK);
        backgrounds->AddVertex(cx + szBorder, cy, xlBLACK);
        backgrounds->AddVertex(cx - szBorder, cy, xlBLACK);
        backgrounds->AddVertex(cx, cy + szBorder, xlBLACK);
        backgrounds->AddVertex(cx + szBorder, cy, xlBLACK);
        backgrounds->AddVertex(cx - szBorder, cy, xlBLACK);

        backgrounds->AddVertex(cx, cy - size, color);
        backgrounds->AddVertex(cx + size, cy, color);
        backgrounds->AddVertex(cx - size, cy, color);
        backgrounds->AddVertex(cx, cy + size, color);
        backgrounds->AddVertex(cx + size, cy, color);
        backgrounds->AddVertex(cx - size, cy, color);
    };

    if (inTransitionEnd > 0) {
        drawDiamond(inTransitionEnd, centerY, FADE_HANDLE_SIZE, xlGREEN);
    }
    if (outTransitionStart > 0) {
        drawDiamond(outTransitionStart, centerY, FADE_HANDLE_SIZE, xlRED);
    }
}

void EffectsGrid::DrawHiddenTimingLines() {
    // The marks of every active track run down through the models, also when it is scrolled or folded away
    const int top = mSequenceElements->GetNumberOfTimingRows() * DEFAULT_ROW_HEADING_HEIGHT;
    for (int row = 0; row < mSequenceElements->GetTotalNumberOfTimingRows(); row++) {
        const Row_Information_Struct* ri = mSequenceElements->GetAllRowInformation(row);
        auto* element = dynamic_cast<TimingElement*>(ri->element);
        if (element == nullptr || !element->GetActive() || ri->layerIndex != 0 || GetLayerRow(element->GetEffectLayer(0)) >= 0) {
            continue;
        }
        xlColor c(xlights->color_mgr.GetTimingColor(ri->colorIndex));
        c.alpha = TIMING_ALPHA;
        for (const auto* eff : element->GetEffectLayer(0)->GetEffects()) {
            EFFECT_SCREEN_MODE mode = EFFECT_SCREEN_MODE::SCREEN_L_R_OFF;
            int x1, x2, x3, x4;
            mTimeline->GetPositionsFromTimeRange(eff->GetStartTimeMS(), eff->GetEndTimeMS(), mode, x1, x2, x3, x4);
            if (mode == EFFECT_SCREEN_MODE::SCREEN_L_R_ON || mode == EFFECT_SCREEN_MODE::SCREEN_L_ON) {
                timingLines->AddVertex(x1, top, c);
                timingLines->AddVertex(x1, GetSize().y, c);
            }
            if (mode == EFFECT_SCREEN_MODE::SCREEN_L_R_ON || mode == EFFECT_SCREEN_MODE::SCREEN_R_ON) {
                timingLines->AddVertex(x2, top, c);
                timingLines->AddVertex(x2, GetSize().y, c);
            }
        }
    }
}

void EffectsGrid::DrawTimingDivider(xlGraphicsContext* ctx) const {
    const int rows = mSequenceElements->GetNumberOfTimingRows();
    if (rows == 0) return;
    const int y = rows * DEFAULT_ROW_HEADING_HEIGHT;
    const int half = std::max(1, FromDIP(2) / 2);
    std::unique_ptr<xlVertexAccumulator> va(ctx->createVertexAccumulator());
    va->AddRectAsTriangles(0, y - half, mWindowWidth, y + half);
    ctx->drawTriangles(va.get(), RowHeading::TimingDividerColor());
}

void EffectsGrid::DrawTimingEffects(int row) {
    

    Row_Information_Struct* ri = mSequenceElements->GetVisibleRowInformation(row);
    TimingElement* element = dynamic_cast<TimingElement*>(ri->element);
    EffectLayer* effectLayer = mSequenceElements->GetVisibleEffectLayer(row);

    if (effectLayer == nullptr || element == nullptr) {
        spdlog::debug("EffectsGrid::DrawTimingEffects null effectLayer.");
        return;
    }

    bool fixed = element->IsFixedTiming();

    if (element->GetActive() && ri->layerIndex == 0) {
        AddTimingLines(effectLayer, ri->colorIndex, (row + 1) * DEFAULT_ROW_HEADING_HEIGHT);
    }

    float factor = translateToBacking(1.0);
    const xlFontInfo& font = xlFontInfo::FindFont(curFontSize);
    // Not every size has a font. The labels are centered with the next smaller one, in whole pixels to stay sharp.
    const float fontGap = ((curFontSize - font.getSize()) / 2) / factor;

    for (int effectIndex = 0; effectIndex < effectLayer->GetEffectCount(); effectIndex++) {
        Effect* eff = effectLayer->GetEffect(effectIndex);

        EFFECT_SCREEN_MODE mode = EFFECT_SCREEN_MODE::SCREEN_L_R_OFF;

        int y1 = (row * DEFAULT_ROW_HEADING_HEIGHT) + FromDIP(4);
        int y2 = ((row + 1) * DEFAULT_ROW_HEADING_HEIGHT) - FromDIP(4);
        int y = (row * DEFAULT_ROW_HEADING_HEIGHT) + (DEFAULT_ROW_HEADING_HEIGHT / 2.0);
        int x1, x2, x3, x4;

        mTimeline->GetPositionsFromTimeRange(eff->GetStartTimeMS(),
                                             eff->GetEndTimeMS(), mode, x1, x2, x3, x4);

        xlVertexAccumulator* linesLeft;
        xlVertexAccumulator* linesRight;
        if (fixed) {
            linesLeft = selectedLinesFixed;
            linesRight = selectedLinesFixed;
        } else if (eff->IsLocked()) {
            linesLeft = eff->GetSelected() == EFFECT_NOT_SELECTED ||
                                eff->GetSelected() == EFFECT_RT_SELECTED
                            ? timingEffLines
                            : selectedLinesLocked;
            linesRight = eff->GetSelected() == EFFECT_NOT_SELECTED ||
                                 eff->GetSelected() == EFFECT_LT_SELECTED
                             ? timingEffLines
                             : selectedLinesLocked;
        } else {
            linesLeft = eff->GetSelected() == EFFECT_NOT_SELECTED ||
                                eff->GetSelected() == EFFECT_RT_SELECTED
                            ? timingEffLines
                            : selectedLines;
            linesRight = eff->GetSelected() == EFFECT_NOT_SELECTED ||
                                 eff->GetSelected() == EFFECT_LT_SELECTED
                             ? timingEffLines
                             : selectedLines;
        }

        if (mode != EFFECT_SCREEN_MODE::SCREEN_L_R_OFF) {
            // Draw Left line
            if (mode == EFFECT_SCREEN_MODE::SCREEN_L_R_ON || mode == EFFECT_SCREEN_MODE::SCREEN_L_ON) {
                if (effectIndex > 0) {
                    // Draw left line if effect has different start time then previous effect or
                    // previous effect was not selected, or only left was selected
                    if (eff->GetStartTimeMS() != effectLayer->GetEffect(effectIndex - 1)->GetEndTimeMS() ||
                        effectLayer->GetEffect(effectIndex - 1)->GetSelected() == EFFECT_NOT_SELECTED ||
                        effectLayer->GetEffect(effectIndex - 1)->GetSelected() == EFFECT_LT_SELECTED) {
                        linesLeft->AddVertex(x1, y1);
                        linesLeft->AddVertex(x1, y2);
                    }
                } else {
                    linesLeft->AddVertex(x1, y1);
                    linesLeft->AddVertex(x1, y2);
                }
            }
            // Draw Right line
            if (mode == EFFECT_SCREEN_MODE::SCREEN_L_R_ON || mode == EFFECT_SCREEN_MODE::SCREEN_R_ON) {
                linesRight->AddVertex(x2, y1);
                linesRight->AddVertex(x2, y2);
            }
            // Draw horizontal
            if (mode != EFFECT_SCREEN_MODE::SCREEN_L_R_OFF) {
                int half_width = (x2 - x1) / 2;
                if (eff->GetEffectName() != "" && (x2 - x1) > 20) {
                    int max_width = x2 - x1 - 18;
                    // populate() moves every letter a little further to the right
                    const auto drawnWidth = [&font, factor](const std::string& text) {
                        return font.widthOf(text, factor) + 0.25f / factor * text.size();
                    };
                    int text_width = std::ceil(drawnWidth(eff->GetEffectName())) + 8;
                    int width = std::min(text_width, max_width);
                    int center = x1 + (x2 - x1) / 2;
                    int label_start = center - width / 2;
                    xlColor label_color = xlights->color_mgr.GetColor(ColorManager::COLOR_LABELS);
                    if (ri->layerIndex == 0 && element->GetEffectLayerCount() > 1) {
                        label_color = xlights->color_mgr.GetColor(ColorManager::COLOR_PHRASES);
                    } else if (ri->layerIndex == 1) {
                        label_color = xlights->color_mgr.GetColor(ColorManager::COLOR_WORDS);
                    } else if (ri->layerIndex == 2) {
                        label_color = xlights->color_mgr.GetColor(ColorManager::COLOR_PHONEMES);
                    }
                    linesLeft->AddVertex(x1, y);
                    linesLeft->AddVertex(label_start, y);
                    linesRight->AddVertex(label_start + width, y);
                    linesRight->AddVertex(x2, y);
                    backgrounds->AddRectAsTriangles(label_start, y1 - FromDIP(2), label_start + width, y2 + FromDIP(2), label_color);
                    timingLines->AddRectAsLines(label_start - 0.4, y1 - FromDIP(2) - 0.4, label_start + width + 0.4, y2 + FromDIP(2) + 0.4, xlights->color_mgr.GetColor(ColorManager::COLOR_LABEL_OUTLINE));
                    // trim the text to fit
                    std::string name = eff->GetEffectName();
                    while (name != "" && drawnWidth(name) > width - 2) {
                        name = name.substr(0, name.size() - 1);
                    }
                    float inset = std::clamp((width - drawnWidth(name)) / 2.0f, 1.0f, 4.0f); // small in a narrow box
                    font.populate(*texts, label_start + inset, y2 + curTextOffset - fontGap, name, factor);
                } else {
                    linesLeft->AddVertex(x1, y);
                    linesLeft->AddVertex(x1 + half_width, y);
                    linesRight->AddVertex(x1 + half_width, y);
                    linesRight->AddVertex(x2, y);
                }
            }
        }
    }
}

void EffectsGrid::AddTimingLines(const EffectLayer* layer, int colorIndex, int top) {
    xlColor c(xlights->color_mgr.GetTimingColor(colorIndex).ReadableOnBlack());

    std::vector<int> times;
    times.reserve(layer->GetEffectCount() * 2);
    for (const auto* eff : layer->GetEffects()) {
        times.push_back(eff->GetStartTimeMS());
        times.push_back(eff->GetEndTimeMS());
    }
    std::sort(times.begin(), times.end());
    const double minGapMS = (double)MINIMUM_TIMING_LINE_GAP * mTimeline->TimePerMajorTickInMS() / PIXELS_PER_MAJOR_HASH;
    for (int ms : TimingLinesToDraw(times, minGapMS)) {
        EFFECT_SCREEN_MODE mode = EFFECT_SCREEN_MODE::SCREEN_L_R_OFF;
        int x1, x2, x3, x4;
        mTimeline->GetPositionsFromTimeRange(ms, ms, mode, x1, x2, x3, x4);
        if (mode == EFFECT_SCREEN_MODE::SCREEN_L_R_ON) {
            // the end of one mark is often the start of the next
            const auto [first, last] = std::equal_range(times.begin(), times.end(), ms);
            c.alpha = last - first > 1 ? SHARED_TIMING_ALPHA : TIMING_ALPHA;
            timingLines->AddVertex(x1, top, c);
            timingLines->AddVertex(x1, GetSize().y, c);
        }
    }
}

void EffectsGrid::render(wxPaintEvent& evt) {
    wxPaintDC dc(this);
    Draw();
}

void EffectsGrid::Draw() {
    if (!IsShownOnScreen())
        return;

    xlGraphicsContext* ctx = nullptr;
    if (!mIsInitialized) {
        PrepareCanvas();
        if (!mIsInitialized) {
            return;
        }
        ctx = PrepareContextForDrawing();
        if (ctx == nullptr) {
            mIsInitialized = false;
            return;
        }
        CreateEffectIconTextures(ctx);

        // create all the accumulators
        lines = ctx->createVertexAccumulator()->SetName("Lines");
        selectedLinesFixed = ctx->createVertexAccumulator();
        selectedLinesLocked = ctx->createVertexAccumulator();
        timingEffLines = ctx->createVertexAccumulator();
        selectedLines = ctx->createVertexAccumulator();
        selectFocusLines = ctx->createVertexAccumulator();
        selectFocusLinesLocked = ctx->createVertexAccumulator();
        selectFocusLinesDisabled = ctx->createVertexAccumulator();
        selectedLinesDisabled = ctx->createVertexAccumulator();
        linesDisabled = ctx->createVertexAccumulator()->SetName("DisabledLines");
        linesLocked = ctx->createVertexAccumulator()->SetName("LockedLined");
        timingLines = ctx->createVertexColorAccumulator()->SetName("TimingLines");
        backgrounds = ctx->createVertexColorAccumulator()->SetName("EffectBackgrounds");
        selectedBoxes = ctx->createVertexColorAccumulator()->SetName("SelectedBoxes");
        texts = ctx->createVertexTextureAccumulator()->SetName("TextLabels");
        effectIcons = ctx->createVertexTextureAccumulator()->SetName("EffectIcons");
    } else {
        timingLines->Reset();
        timingEffLines->Reset();
        selectedLinesFixed->Reset();
        selectedLinesLocked->Reset();
        texts->Reset();
        backgrounds->Reset();
        selectedBoxes->Reset();
        selectedLines->Reset();
        selectFocusLines->Reset();
        selectFocusLinesLocked->Reset();
        selectFocusLinesDisabled->Reset();
        selectedLinesDisabled->Reset();
        linesDisabled->Reset();
        linesLocked->Reset();
        lines->Reset();
        effectIcons->Reset();
    }

    if (ctx == nullptr) {
        ctx = PrepareContextForDrawing();
        if (ctx == nullptr) {
            return;
        }
    }
    ctx->SetViewport(0, 0, mWindowWidth, mWindowHeight);

    if (mWindowResized && mTimeline != nullptr) {
        mTimeline->RecalcEndTime(); // force a recalc of the Timeline end time so that timing effect positions will calculate correct during redraw
    }

    if (mSequenceElements) {
        float factor = translateToBacking(1.0);
        int toffset;
        const int fontSize = (int)(ComputeFontSize(toffset, factor, FromDIP(100) / 100.0) * factor); // whole, to match curFontSize
        curTextOffset = FromDIP(toffset);
        if (curFontSize != fontSize) {
            if (fontTexture) {
                delete fontTexture;
            }
            curFontSize = fontSize;
            const xlFontInfo& font = xlFontInfo::FindFont(curFontSize);
            fontTexture = ctx->createTextureForFont(font);
        }

        DrawLines(ctx);
        DrawEffects(ctx);
        DrawSongStructureOverlays(ctx);
        DrawCollabOverlay(ctx);
        DrawAgentPresence(ctx);
        DrawEffectMoveDragOverlay(ctx);
        DrawTimingDivider(ctx);
        DrawPlayMarker(ctx);

        bool has_timing_effects = (mSequenceElements->GetNumberOfActiveTimingEffects() > 0);
        if ((mDragging || mCellRangeSelected) && !mPartialCellSelected) {
            if (has_timing_effects && mRangeStartCol >= 0) {
                DrawSelectedCells(ctx);
            }
        }
        if (mDragging && (!has_timing_effects || mRangeStartCol < 0)) {
            int offset = (mDragStartRow - mSequenceElements->GetFirstVisibleModelRow()) * DEFAULT_ROW_HEADING_HEIGHT;
            xlVertexAccumulator* va = ctx->createVertexAccumulator();
            va->AddRectAsDashedLines(mTimeline->GetPositionFromTimeMS(mDragStartTimeMS), mDragStartY + offset, mDragEndX, mDragEndY, translateToBacking(8));
            ctx->drawLines(va, xlights->color_mgr.GetColor(ColorManager::COLOR_GRID_DASHES));
            delete va;
        }

        Waveform* waveform = ((MainSequencer*)mParent)->PanelWaveForm;
        if (!waveform->IsSelectedEffectDrawn()) {
            waveform->Refresh(false);
        }
    }
    FinishDrawing(ctx);
}

void EffectsGrid::DrawSelectedCells(xlGraphicsContext* ctx) {
    EffectLayer* tel = mSequenceElements->GetVisibleEffectLayer(mSequenceElements->GetSelectedTimingRow());
    int start_row = mRangeStartRow;
    int end_row = mRangeEndRow;
    int start_col = mRangeStartCol;
    int end_col = mRangeEndCol;
    if (start_row > end_row) {
        std::swap(start_row, end_row);
    }
    if (start_col > end_col) {
        std::swap(start_col, end_col);
    }
    if (tel->GetEffectCount() > 0 && end_col < tel->GetEffectCount()) {
        int first_row = mSequenceElements->GetFirstVisibleModelRow();
        int adjusted_start_row = start_row - first_row;
        adjusted_start_row = std::max(adjusted_start_row, mSequenceElements->GetNumberOfTimingRows());
        int last_row = end_row - first_row;
        if (last_row >= adjusted_start_row) {
            int start_x = mTimeline->GetPositionFromTimeMS(tel->GetEffect(start_col)->GetStartTimeMS()) + 1;
            int end_x = mTimeline->GetPositionFromTimeMS(tel->GetEffect(end_col)->GetEndTimeMS()) - 1;
            int start_y = adjusted_start_row * DEFAULT_ROW_HEADING_HEIGHT;
            int end_y = last_row * DEFAULT_ROW_HEADING_HEIGHT;

            xlVertexAccumulator* va = ctx->createVertexAccumulator();
            if (!xlights->IsACActive()) {
                xlColor highlight_color = xlights->color_mgr.GetTimingColor(mSequenceElements->GetVisibleRowInformation(mSequenceElements->GetSelectedTimingRow())->colorIndex);
                highlight_color.alpha = TIMING_ALPHA;
                va->AddRectAsTriangles(start_x, start_y, end_x, end_y + DEFAULT_ROW_HEADING_HEIGHT);
                ctx->enableBlending();
                xlColor c(highlight_color);
                c.alpha = 80;
                ctx->drawTriangles(va, c);
                ctx->disableBlending();
            } else {
                xlVertexAccumulator* va = ctx->createVertexAccumulator();
                va->AddRectAsLines(start_x, start_y, end_x, end_y + DEFAULT_ROW_HEADING_HEIGHT);
                va->AddRectAsLines(start_x + 1, start_y + 1, end_x - 1, end_y - 1 + DEFAULT_ROW_HEADING_HEIGHT);
                ctx->drawLines(va, xlWHITE);
            }
            delete va;
        }
    }
}

void EffectsGrid::CreateEffectIconTextures(xlGraphicsContext* ctx) {
    std::vector<wxImage> images;
    images.emplace_back(512, 512);
    images.emplace_back(256, 256);
    images.emplace_back(128, 128);
    images[0].InitAlpha();
    images[1].InitAlpha();
    images[2].InitAlpha();
    for (int x = 0; x < (int)xlights->GetEffectManager().size(); x++) {
        RenderableEffect* eff = xlights->GetEffectManager()[x];
        int xLoc = (x % 8) * 64;
        int yLoc = x / 8 * 64;

        wxImage img = EffectIconCache::GetEffectIcon(eff, 64).GetBitmap(wxSize(64, 64)).ConvertToImage();
        if (img.GetWidth() != 64 || img.GetHeight() != 64) {
            img = img.Rescale(64, 64, wxIMAGE_QUALITY_HIGH);
        }
        images[0].Paste(img, xLoc, yLoc);
        img = EffectIconCache::GetEffectIcon(eff, 32).GetBitmap(wxSize(32, 32)).ConvertToImage();
        if (img.GetWidth() != 32 || img.GetHeight() != 32) {
            img = img.Rescale(32, 32, wxIMAGE_QUALITY_HIGH);
        }
        images[1].Paste(img, xLoc / 2, yLoc / 2);
        img = EffectIconCache::GetEffectIcon(eff, 16).GetBitmap(wxSize(16, 16)).ConvertToImage();
        if (img.GetWidth() != 16 || img.GetHeight() != 16) {
            img = img.Rescale(16, 16, wxIMAGE_QUALITY_HIGH);
        }
        images[2].Paste(img, xLoc / 4, yLoc / 4);

        effectIconLocations[eff->GetId()][0] = ((float)xLoc) / 512.0f;
        effectIconLocations[eff->GetId()][1] = ((float)yLoc) / 512.0f;
    }
    effectIconTexture = ctx->createTextureMipMaps(wxImagesToXlImages(images), "EffectIcons");
}

void EffectsGrid::magnify(wxMouseEvent& event) {
    magSinceLast += event.GetMagnification();
    if (magSinceLast > 0.05f) {
        wxCommandEvent eventZoom(EVT_ZOOM);
        eventZoom.SetInt(ZOOM_IN);
        wxPostEvent(mParent, eventZoom);
        magSinceLast = 0;
    } else if (magSinceLast < -0.05f) {
        wxCommandEvent eventZoom(EVT_ZOOM);
        eventZoom.SetInt(ZOOM_OUT);
        wxPostEvent(mParent, eventZoom);
        magSinceLast = 0;
    }
}

void EffectsGrid::mouseWheelMoved(wxMouseEvent& event) {
    magSinceLast = 0;
    if (event.CmdDown()) {
        const auto zoom = SequencerMouse::CmdWheelZoom(event.GetWheelRotation());
        if (zoom != SequencerMouse::Zoom::None) {
            wxCommandEvent eventZoom(EVT_ZOOM);
            eventZoom.SetInt(zoom == SequencerMouse::Zoom::Out ? ZOOM_OUT : ZOOM_IN);
            wxPostEvent(mParent, eventZoom);
        }
    } else if (event.ShiftDown()) {
        const auto scroll = SequencerMouse::ShiftWheelScroll(event.GetWheelRotation(), event.GetWheelAxis() == wxMOUSE_WHEEL_HORIZONTAL);
        if (scroll != SequencerMouse::Scroll::None) {
            wxCommandEvent eventScroll(EVT_GSCROLL);
            eventScroll.SetInt(scroll == SequencerMouse::Scroll::Right ? SCROLL_RIGHT : SCROLL_LEFT);
            wxPostEvent(mParent, eventScroll);
        }
    } else {
        // cannot POST as we need the actual event to be processed inline
        // so we can tell the source of the event (trackpad vs mouse)
        GetParent()->GetEventHandler()->SafelyProcessEvent(event);
    }
}

int EffectsGrid::GetRow(int y) const {
    return y / DEFAULT_ROW_HEADING_HEIGHT;
}

int EffectsGrid::GetDragStartTimeMS() const {
    return TimeLine::RoundToMultipleOfPeriod(mDragStartTimeMS, mTimeline->GetTimeFrequency());
}

void EffectsGrid::HorizontalScrolled() {
    // Keep an in-progress lasso / shift-click range anchored to its start time
    // instead of dropping it when the view scrolls under it.
    if (mDragging && mDragThresholdExceeded) {
        UpdateSelectionRectangle();
        Draw();
    }
}

void EffectsGrid::RaiseSelectedEffectChanged(Effect* effect, bool isNew, bool updateUI, bool async) const {
    if (effect == nullptr)
        return;

    // Place effect pointer in client data
    SelectedEffectChangedEvent eventEffectChanged(effect, isNew, updateUI);
    if (async) {
        wxPostEvent(GetParent(), eventEffectChanged);
    } else {
        // Pass it this way to prevent risk of effect being deleted before pointer is used
        GetParent()->GetEventHandler()->ProcessEvent(eventEffectChanged);
    }
}

void EffectsGrid::RaisePlayModelEffect(Element* element, Effect* effect, bool renderEffect) const {
    // Place effect pointer in client data
    wxCommandEvent eventPlayModelEffect(EVT_PLAY_MODEL_EFFECT);
    playArgs->element = element;
    playArgs->effect = effect;
    playArgs->renderEffect = renderEffect;
    eventPlayModelEffect.SetClientData(playArgs);
    // Pass it this way to prevent risk of effect being deleted before pointer is used
    GetParent()->GetEventHandler()->ProcessEvent(eventPlayModelEffect);
    // wxPostEvent(GetParent(), eventPlayModelEffect);
}

void EffectsGrid::RaiseEffectDropped(int x, int y) const {
    // Store Effect Layer to add effect to
    int row = GetRow(y);
    if (row >= (int)mSequenceElements->GetVisibleRowInformationSize()) {
        return;
    }
    EffectLayer* effectLayer = mSequenceElements->GetVisibleEffectLayer(row);

    mSequenceElements->ClearSelectedRanges();
    EffectRange effectRange;
    effectRange.Layer = effectLayer;
    // Store start and end time. The effect text will be supplied by parent class
    effectRange.StartTime = mDropStartTimeMS;
    effectRange.EndTime = mDropEndTimeMS;
    mSequenceElements->AddSelectedRange(&effectRange);
    // Raise event
    wxCommandEvent eventDropped(EVT_EFFECT_DROPPED);
    wxPostEvent(GetParent(), eventDropped);
}

Element* EffectsGrid::GetActiveTimingElement() const {
    Element* returnValue = nullptr;

    for (int row = 0; row < (int)mSequenceElements->GetVisibleRowInformationSize(); row++) {
        Element* e = mSequenceElements->GetVisibleRowInformation(row)->element;
        if (e->GetType() == ElementType::ELEMENT_TYPE_TIMING && dynamic_cast<TimingElement*>(e)->GetActive()) {
            returnValue = e;
            break;
        }
    }

    return returnValue;
}

void EffectsGrid::GetRangeOfMovementForSelectedEffects(int& toLeft, int& toRight) const {
    int left;
    int right;
    toLeft = NO_MAX;
    toRight = NO_MAX;

    for (int row = 0; row < (int)mSequenceElements->GetVisibleRowInformationSize(); row++) {
        EffectLayer* el = mSequenceElements->GetVisibleEffectLayer(row);
        el->GetMaximumRangeOfMovementForSelectedEffects(left, right);
        toLeft = toLeft < left ? toLeft : left;
        toRight = toRight < right ? toRight : right;
    }
    // Marks in timing rows that are not shown move along
    for (int row = 0; row < mSequenceElements->GetTotalNumberOfTimingRows(); row++) {
        EffectLayer* el = mSequenceElements->GetEffectLayer(mSequenceElements->GetAllRowInformation(row));
        el->GetMaximumRangeOfMovementForSelectedEffects(left, right);
        toLeft = std::min(toLeft, left);
        toRight = std::min(toRight, right);
    }
}

void EffectsGrid::MoveAllSelectedEffects(int deltaMS, bool offset) const {
    

    // Tag all selected effects so we don't move them twice
    ((MainSequencer*)mParent)->TagAllSelectedEffects();

    if (!offset) {
        for (int row = 0; row < mSequenceElements->GetAllRowInformationSize(); row++) {
            EffectLayer* el = mSequenceElements->GetEffectLayer(mSequenceElements->GetAllRowInformation(row));
            if (el == nullptr)
                spdlog::critical("MoveAllSelectedEffect EffectLayer A was NULL ... this is going to crash.");
            el->MoveAllSelectedEffects(deltaMS, mSequenceElements->get_undo_mgr());
        }
    } else {
        int start_row = -1;
        int end_row = -1;
        for (int row = 0; row < mSequenceElements->GetAllRowInformationSize(); row++) {
            EffectLayer* el = mSequenceElements->GetEffectLayer(mSequenceElements->GetAllRowInformation(row));
            if (el == nullptr)
                spdlog::critical("MoveAllSelectedEffect EffectLayer B was NULL ... this is going to crash.");
            if (el->GetSelectedEffectCount() > 0) {
                if (start_row == -1) {
                    start_row = row;
                } else {
                    end_row = row;
                }
            }
        }
        int delta_step = 1000 / mSequenceElements->GetFrequency();
        if (start_row != end_row) {
            delta_step = deltaMS / (end_row - start_row);
        }
        delta_step = mTimeline->RoundToMultipleOfPeriod(delta_step, mSequenceElements->GetFrequency());
        for (int row = start_row; row <= end_row; row++) {
            EffectLayer* el = mSequenceElements->GetEffectLayer(mSequenceElements->GetAllRowInformation(row));
            if (el != nullptr) {
                if (mResizingMode == EFFECT_RESIZE_RIGHT || mResizingMode == EFFECT_RESIZE_MOVE) {
                    el->MoveAllSelectedEffects(delta_step * (row - start_row), mSequenceElements->get_undo_mgr());
                } else {
                    el->MoveAllSelectedEffects(delta_step * (end_row - row), mSequenceElements->get_undo_mgr());
                }
            }
        }
    }
}

void EffectsGrid::BeginLivePreview() {
    EndLivePreview();
    mSequenceElements->GetCommandExecutor().BeginPreview();
    mLivePreview = true;
}

void EffectsGrid::EndLivePreview() {
    if (mLivePreview && mSequenceElements != nullptr) {
        mLivePreview = false;
        mSequenceElements->GetCommandExecutor().CommitPreview("");
    }
}

void EffectsGrid::ResetEffectMoveDragState() {
    mScrollTimer.Stop();
    mScrollDir = 0;
    mHScrollDir = 0;
    mEffectMoveDragging = false;
    mEffectMoveDragThresholdExceeded = false;
    mEffectMoveDragGroup = false;
    mEffectMoveHasCollision = false;
    mEffectMoveCopyMode = false;
    mEffectMoveLockTime = false;
    mEffectMoveSnapshots.clear();
    mEffectMoveAnchorEffect = nullptr;
}

void EffectsGrid::OnScrollTimer(wxTimerEvent&)
{
    MainSequencer* ms = static_cast<MainSequencer*>(mParent);
    bool rowsScrolled = false;
    bool timeScrolled = false;

    if (mScrollDir != 0) {
        int cur = mSequenceElements->GetFirstVisibleModelRow();
        int maxRow = mSequenceElements->GetTotalNumberOfModelRows() - mSequenceElements->GetMaxModelsDisplayed();
        int next = std::clamp(cur + mScrollDir, 0, std::max(0, maxRow));
        if (next != cur) {
            int scroll = mSequenceElements->SetFirstVisibleModelRow(next);
            ScrollBy(scroll);
            ms->UpdateEffectGridVerticalScrollBar();
            rowsScrolled = scroll != 0;
        }
    }

    if (mHScrollDir != 0) {
        wxScrollBar* hsb = ms->ScrollBarEffectsHorizontal;
        int thumbSize = hsb->GetThumbSize();
        int maxPos = std::max(0, hsb->GetRange() - thumbSize);
        if (maxPos > 0) {
            int position = hsb->GetThumbPosition();
            int step = std::max(1, thumbSize / 10);
            int next = std::clamp(position + mHScrollDir * step, 0, maxPos);
            if (next != position) {
                hsb->SetThumbPosition(next);
                wxCommandEvent eventScroll(EVT_HORIZ_SCROLL);
                ms->HorizontalScrollChanged(eventScroll);
                timeScrolled = true;
            }
        }
    }

    if (!rowsScrolled || timeScrolled) { // ScrollBy did this for the rows
        UpdateEffectMoveDragState(mLastDragX, mLastDragY, mLastDragSnap, mLastDragAlt, mLastDragShift);
    }
    if (rowsScrolled || timeScrolled) Draw();
}

int EffectsGrid::SnapCursorToTimingMark(int timeMS, int x) const {
    if (mSequenceElements->GetSelectedTimingRow() < 0) return timeMS;
    EffectLayer* tel = mSequenceElements->GetVisibleEffectLayer(mSequenceElements->GetSelectedTimingRow());
    if (tel == nullptr || tel->GetEffectCount() == 0) return timeMS;
    int rawTime = mTimeline->GetRawTimeMSfromPosition(x);
    int rawTimePlus = mTimeline->GetRawTimeMSfromPosition(x + 1);
    int steps = 2;
    while (rawTimePlus == rawTime && steps < 11) {
        rawTimePlus = mTimeline->GetAbsoluteTimeMSfromPosition(x + steps);
        ++steps;
    }
    int snapRange = (rawTimePlus - rawTime) * (10 / (steps - 1));
    if (snapRange == 0) snapRange = 25;
    int t1 = -1000, t2 = 100000000;
    Effect* te = tel->GetEffectAtTime(timeMS);
    if (te) { t1 = te->GetStartTimeMS(); t2 = te->GetEndTimeMS(); }
    else {
        te = tel->GetEffectBeforeTime(timeMS); if (te) t1 = te->GetEndTimeMS();
        te = tel->GetEffectAfterTime(timeMS);  if (te) t2 = te->GetStartTimeMS();
    }
    if ((timeMS - t1) <= snapRange) return t1;
    if ((t2 - timeMS) <= snapRange) return t2;
    return timeMS;
}

void EffectsGrid::UpdateEffectMoveDragState(int x, int y, bool snapToTiming, bool altDown, bool shiftDown) {
    static const wxCursor s_noEntry(wxCURSOR_NO_ENTRY);
    static const wxCursor s_sizing(wxCURSOR_SIZING);

    mEffectMoveCopyMode = altDown;
    mEffectMoveLockTime = shiftDown;

    if (mEffectMoveSnapshots.empty()) return;

    int numVisibleRows = (int)mSequenceElements->GetVisibleRowInformationSize();
    int numTimingRows = mSequenceElements->GetNumberOfTimingRows();

    // Compute time delta: the anchor effect's new start = cursorTime - clickOffset
    int cursorTimeMS = mTimeline->GetAbsoluteTimeMSfromPosition(x);

    // Snap cursor to nearest timing mark (Ctrl inverts the global snap setting, same as Resize())
    if ((xlights->GetSnapToTimingMarks() && !snapToTiming) || (!xlights->GetSnapToTimingMarks() && snapToTiming))
        cursorTimeMS = SnapCursorToTimingMark(cursorTimeMS, x);

    int anchorOrigStart = 0;
    int anchorOrigEnd = 0;
    for (auto& snap : mEffectMoveSnapshots) {
        if (snap.effect == mEffectMoveAnchorEffect) {
            anchorOrigStart = snap.origStartTimeMS;
            anchorOrigEnd = snap.origEndTimeMS;
            break;
        }
    }
    int rawDelta = mTimeline->RoundToMultipleOfPeriod(
        cursorTimeMS - mEffectMoveClickOffsetMS - anchorOrigStart,
        mSequenceElements->GetFrequency());

    // Clamp so no effect goes before t=0 or past the timeline end
    int minOrigStart = INT_MAX;
    int maxOrigEnd = 0;
    for (auto& snap : mEffectMoveSnapshots) {
        if (snap.origStartTimeMS < minOrigStart) minOrigStart = snap.origStartTimeMS;
        if (snap.origEndTimeMS > maxOrigEnd) maxOrigEnd = snap.origEndTimeMS;
    }
    int timelineLength = mTimeline->GetTimeLength();
    rawDelta = std::max(rawDelta, -minOrigStart);
    rawDelta = std::min(rawDelta, timelineLength - maxOrigEnd);
    if (mEffectMoveLockTime) rawDelta = 0;
    mEffectMoveTargetDeltaMS = rawDelta;

    // Compute target row, clamped to model rows
    int cursorRow = GetRow(y);
    cursorRow = std::max(cursorRow, numTimingRows);
    cursorRow = std::min(cursorRow, numVisibleRows - 1);
    int rowDelta = cursorRow - mEffectMoveAnchorRow;
    // Clamp rowDelta so every snapshot stays within model rows
    for (auto& snap : mEffectMoveSnapshots) {
        int snapTarget = snap.origVisibleRow + rowDelta;
        if (snapTarget < numTimingRows)
            rowDelta = numTimingRows - snap.origVisibleRow;
        if (snapTarget >= numVisibleRows)
            rowDelta = numVisibleRows - 1 - snap.origVisibleRow;
    }
    mEffectMoveTargetRow = mEffectMoveAnchorRow + rowDelta;

    // Only these leave their place. Other selected effects, such as those on rows out of view, are in the way.
    std::set<const Effect*> moving;
    if (!mEffectMoveCopyMode) {
        for (auto& snap : mEffectMoveSnapshots) moving.insert(snap.effect);
    }
    const auto isClear = [&moving](const EffectLayer* layer, int startMS, int endMS) {
        for (const Effect* e : layer->GetEffects()) {
            if (e->OverlapsWith(startMS, endMS) && moving.count(e) == 0) return false;
        }
        return true;
    };

    // Collision detection — track per-effect so only colliding ghosts turn red
    bool anyCollision = false;
    for (auto& snap : mEffectMoveSnapshots) {
        int snapTargetRow = snap.origVisibleRow + rowDelta;
        if (snapTargetRow < numTimingRows || snapTargetRow >= numVisibleRows) {
            snap.hasCollision = true;
            anyCollision = true;
            continue;
        }
        EffectLayer* tl = mSequenceElements->GetVisibleEffectLayer(snapTargetRow);
        if (tl == nullptr) {
            snap.hasCollision = true;
            anyCollision = true;
            continue;
        }
        int ts = snap.origStartTimeMS + rawDelta;
        int te = snap.origEndTimeMS + rawDelta;
        snap.hasCollision = !isClear(tl, ts, te);
        if (snap.hasCollision) anyCollision = true;
    }

    // A blocked drag slides flush against whatever is in the way instead of
    // passing through it. Every position that butts one dragged effect up
    // against one neighbour on its destination row is a candidate; the nearest
    // valid one to the cursor wins. The slack cap keeps that within a short
    // reach of the cursor, so a blocked drag stops against its neighbour rather
    // than jumping to a distant gap, and past the cap it reports the collision.
    if (anyCollision && !mEffectMoveLockTime) {
        bool canSlide = true;
        std::vector<int> candidates;
        candidates.push_back(0);

        for (auto& snap : mEffectMoveSnapshots) {
            int snapTargetRow = snap.origVisibleRow + rowDelta;
            if (snapTargetRow < numTimingRows || snapTargetRow >= numVisibleRows) {
                canSlide = false;
                break;
            }
            EffectLayer* tl = mSequenceElements->GetVisibleEffectLayer(snapTargetRow);
            if (tl == nullptr) {
                canSlide = false;
                break;
            }
            for (Effect* e : tl->GetEffects()) {
                if (moving.count(e) != 0) continue;
                candidates.push_back(e->GetStartTimeMS() - snap.origEndTimeMS);
                candidates.push_back(e->GetEndTimeMS() - snap.origStartTimeMS);
            }
        }

        if (canSlide) {
            int slackPx = FromDIP(DRAG_COLLISION_SLACK);
            int best = 0;
            bool haveBest = false;
            for (int candidate : candidates) {
                if (haveBest && std::abs(candidate - rawDelta) >= std::abs(best - rawDelta)) continue;

                int overdragMS = std::abs(rawDelta - candidate);
                int overdragPx = mTimeline->GetPositionFromTimeMS(overdragMS) - mTimeline->GetPositionFromTimeMS(0);
                if (overdragPx > slackPx) continue;

                bool clear = true;
                for (auto& snap : mEffectMoveSnapshots) {
                    if (snap.origStartTimeMS + candidate < 0) {
                        clear = false;
                        break;
                    }
                    EffectLayer* tl = mSequenceElements->GetVisibleEffectLayer(snap.origVisibleRow + rowDelta);
                    if (tl == nullptr) {
                        clear = false;
                        break;
                    }
                    if (!isClear(tl, snap.origStartTimeMS + candidate, snap.origEndTimeMS + candidate)) {
                        clear = false;
                        break;
                    }
                }
                if (!clear) continue;

                best = candidate;
                haveBest = true;
            }

            if (haveBest) {
                mEffectMoveTargetDeltaMS = best;
                anyCollision = false;
                for (auto& snap : mEffectMoveSnapshots) snap.hasCollision = false;
            }
        }
    }

    mEffectMoveHasCollision = anyCollision;
    SetCursor(anyCollision ? s_noEntry : s_sizing);

    // Update waveform markers and status bar with the projected range across all dragged effects
    {
        int minStart = INT_MAX, maxEnd = 0;
        for (auto& snap : mEffectMoveSnapshots) {
            minStart = std::min(minStart, snap.origStartTimeMS + mEffectMoveTargetDeltaMS);
            maxEnd   = std::max(maxEnd,   snap.origEndTimeMS   + mEffectMoveTargetDeltaMS);
        }
        if (minStart != INT_MAX) {
            ((MainSequencer*)mParent)->PanelWaveForm->SetEffectDragOverride(minStart, maxEnd);
            xlights->SetStatusText(
                wxString::Format("start: %s  end: %s  duration: %s%s",
                                 FORMATTIME(minStart), FORMATTIME(maxEnd),
                                 FORMATTIME(maxEnd - minStart),
                                 mEffectMoveLockTime ? "  [timing locked]" : ""), true);
        }
    }

    wxSize sz = GetSize();
    int zone = FromDIP(40);

    mScrollDir = (y < zone) ? -1 : (y > sz.GetHeight() - zone) ? 1 : 0;
    mHScrollDir = mEffectMoveLockTime ? 0 : ((x < zone) ? -1 : (x > sz.GetWidth() - zone) ? 1 : 0);

    if (mScrollDir != 0 || mHScrollDir != 0) {
        if (!mScrollTimer.IsRunning()) mScrollTimer.Start(150);
    } else {
        mScrollTimer.Stop();
    }
}

void EffectsGrid::ApplyEffectMoveDrag() {
    if (!xlights->AbortRender()) return;
    // The adds, deletes and moves of one drop are one undo step and reach
    // observers as one batch.
    ScopedCommandBatch batch(mSequenceElements->GetCommandExecutor(), mEffectMoveCopyMode ? "Effect(s) Added" : "Effect(s) Moved");

    int rowDelta = mEffectMoveTargetRow - mEffectMoveAnchorRow;
    int deltaMS = mEffectMoveTargetDeltaMS;

    if (rowDelta == 0 && !mEffectMoveCopyMode) {
        MoveAllSelectedEffects(deltaMS, false);
        sendRenderDirtyEvent();
        if (mEffectMoveAnchorEffect != nullptr) {
            RaiseSelectedEffectChanged(mEffectMoveAnchorEffect, false);
        }
        return;
    }

    // For cross-row move, same-row copy, and cross-row copy:
    // Add new effects at target positions (unselected so delete pass only removes originals).
    Effect* newAnchorEff = nullptr;
    std::vector<Effect*> newEffects;
    std::set<Effect*> placed;
    for (auto& snap : mEffectMoveSnapshots) {
        if (snap.effect->IsLocked()) continue;
        int targetVisibleRow = snap.origVisibleRow + rowDelta;
        if (targetVisibleRow < 0 || targetVisibleRow >= (int)mSequenceElements->GetVisibleRowInformationSize()) continue;
        Row_Information_Struct* targetRI = mSequenceElements->GetVisibleRowInformation(targetVisibleRow);
        if (targetRI == nullptr || targetRI->element->GetType() == ElementType::ELEMENT_TYPE_TIMING) continue;
        EffectLayer* targetLayer = mSequenceElements->GetVisibleEffectLayer(targetVisibleRow);
        if (targetLayer == nullptr) continue;

        int newStart = snap.origStartTimeMS + deltaMS;
        int newEnd = snap.origEndTimeMS + deltaMS;

        auto& exec = mSequenceElements->GetCommandExecutor();
        Effect* newEff = exec.AddEffect(targetLayer,
            snap.effect->GetEffectName(),
            snap.effect->GetSettingsAsString(),
            snap.effect->GetPaletteAsString(),
            newStart, newEnd,
            EFFECT_NOT_SELECTED, false);
        if (newEff) {
            if (rowDelta != 0 && newEff->GetEffectName() == "Moving Head") {
                // Dragging/copying a Moving Head effect to a different row can land
                // it on a different single-fixture model than the one it was
                // authored for, leaving its E_TEXTCTRL_MHn_Settings keyed to the
                // wrong fixture (xLights#7080). Unlike paste, this path never runs
                // adjustSettings(), so re-key it here directly.
                Model* m = xlights->AllModels[targetLayer->GetParentElement()->GetModelName()];
                exec.EditEffect(newEff, [&](Effect& e) {
                    MovingHeadEffect::RemapSingleFixtureSettings(e.GetSettings(), m);
                });
            }
            if (snap.effect == mEffectMoveAnchorEffect)
                newAnchorEff = newEff;
            newEffects.push_back(newEff);
            placed.insert(snap.effect);
        }
    }

    if (!mEffectMoveCopyMode) {
        // Selected effects without a new place, such as those on rows that were out of view, stay where they are
        for (int row = 0; row < mSequenceElements->GetRowInformationSize(); row++) {
            EffectLayer* el = mSequenceElements->GetEffectLayer(row);
            if (el == nullptr) continue;
            for (Effect* e : el->GetEffects()) {
                if (placed.count(e) == 0) e->SetSelected(EFFECT_NOT_SELECTED);
            }
        }
        // Move: delete originals from their source layers
        ((MainSequencer*)mParent)->TagAllSelectedEffects();
        for (int row = mSequenceElements->GetNumberOfTimingRows(); row < mSequenceElements->GetRowInformationSize(); row++) {
            EffectLayer* el = mSequenceElements->GetEffectLayer(row); // marks are not part of this drag
            if (el) el->DeleteSelectedEffects(mSequenceElements->get_undo_mgr());
        }
    } else {
        // Copy: deselect originals
        for (auto& snap : mEffectMoveSnapshots)
            snap.effect->SetSelected(EFFECT_NOT_SELECTED);
    }

    // Select all newly placed effects so the group stays selected after the drop
    for (Effect* e : newEffects)
        e->SetSelected(EFFECT_SELECTED);

    // Update selected effect pointer so it doesn't dangle
    if (newAnchorEff) {
        mSelectedEffect = newAnchorEff;
        mSelectedRow = mEffectMoveTargetRow + mSequenceElements->GetFirstVisibleModelRow();
    } else {
        mSelectedEffect = nullptr;
        mSelectedRow = -1;
    }
    sendRenderDirtyEvent();
    if (newAnchorEff != nullptr) {
        RaiseSelectedEffectChanged(newAnchorEff, false);
    }
}

void EffectsGrid::DrawEffectMoveDragOverlay(xlGraphicsContext* ctx) {
    if (!mEffectMoveDragging || !mEffectMoveDragThresholdExceeded || mEffectMoveSnapshots.empty()) return;

    int numVisibleRows = (int)mSequenceElements->GetVisibleRowInformationSize();
    int rowDelta = mEffectMoveTargetRow - mEffectMoveAnchorRow;

    xlColor dimColor(0, 0, 0, 80);
    xlColor fillCollide(200, 40,  40,  100), borderCollide(220, 0,   0,   230);
    xlColor fillCopy   (40,  180, 40,  100), borderCopy   (0,   200, 0,   230);
    xlColor fillNormal (220, 220, 220, 80),  borderNormal (160, 160, 255, 230);

    xlVertexColorAccumulator* fills = ctx->createVertexColorAccumulator();
    xlVertexColorAccumulator* borders = ctx->createVertexColorAccumulator();

    for (auto& snap : mEffectMoveSnapshots) {
        // Dim originals during move; leave them bright during copy (they stay)
        if (!mEffectMoveCopyMode && snap.origVisibleRow >= mSequenceElements->GetNumberOfTimingRows()) {
            int ox1 = mTimeline->GetPositionFromTimeMS(snap.origStartTimeMS);
            int ox2 = mTimeline->GetPositionFromTimeMS(snap.origEndTimeMS);
            float oy1 = snap.origVisibleRow * DEFAULT_ROW_HEADING_HEIGHT + 2;
            float oy2 = (snap.origVisibleRow + 1) * DEFAULT_ROW_HEADING_HEIGHT - 2;
            fills->AddRectAsTriangles(ox1, oy1, ox2, oy2, dimColor);
        }

        // Ghost at target position — color per effect based on its own collision state
        int snapTargetRow = snap.origVisibleRow + rowDelta;
        if (snapTargetRow >= 0 && snapTargetRow < numVisibleRows) {
            xlColor& gFill   = snap.hasCollision ? fillCollide   : (mEffectMoveCopyMode ? fillCopy   : fillNormal);
            xlColor& gBorder = snap.hasCollision ? borderCollide : (mEffectMoveCopyMode ? borderCopy : borderNormal);
            int gx1 = mTimeline->GetPositionFromTimeMS(snap.origStartTimeMS + mEffectMoveTargetDeltaMS);
            int gx2 = mTimeline->GetPositionFromTimeMS(snap.origEndTimeMS + mEffectMoveTargetDeltaMS);
            float gy1 = snapTargetRow * DEFAULT_ROW_HEADING_HEIGHT + 2;
            float gy2 = (snapTargetRow + 1) * DEFAULT_ROW_HEADING_HEIGHT - 2;
            fills->AddRectAsTriangles(gx1, gy1, gx2, gy2, gFill);
            borders->AddRectAsLines(gx1, gy1, gx2, gy2, gBorder);
        }
    }

    ctx->enableBlending();
    ctx->drawTriangles(fills->Flush());
    ctx->drawLines(borders->Flush());
    ctx->disableBlending();

    delete fills;
    delete borders;
}

void EffectsGrid::StretchAllSelectedEffects(int deltaMS, bool offset) const {


    spdlog::debug("EffectsGrid::StretchAllSelectedEffects.");

    // Tag all selected effects so we don't move them twice
    ((MainSequencer*)mParent)->TagAllSelectedEffects();

    if (!offset) {
        for (int row = 0; row < mSequenceElements->GetAllRowInformationSize(); row++) {
            EffectLayer* el = mSequenceElements->GetEffectLayer(mSequenceElements->GetAllRowInformation(row));
            el->StretchAllSelectedEffects(deltaMS, mSequenceElements->get_undo_mgr());
        }
    } else {
        int start_row = -1;
        int end_row = -1;
        for (int row = 0; row < mSequenceElements->GetAllRowInformationSize(); row++) {
            EffectLayer* el = mSequenceElements->GetEffectLayer(mSequenceElements->GetAllRowInformation(row));
            if (el->GetSelectedEffectCount() > 0) {
                if (start_row == -1) {
                    start_row = row;
                } else {
                    end_row = row;
                }
            }
        }
        int delta_step = deltaMS / (end_row - start_row);
        delta_step = mTimeline->RoundToMultipleOfPeriod(delta_step, mSequenceElements->GetFrequency());
        for (int row = start_row; row <= end_row; row++) {
            EffectLayer* el = mSequenceElements->GetEffectLayer(mSequenceElements->GetAllRowInformation(row));
            if (mResizingMode == EFFECT_RESIZE_RIGHT || mResizingMode == EFFECT_RESIZE_MOVE) {
                el->StretchAllSelectedEffects(delta_step * (row - start_row), mSequenceElements->get_undo_mgr());
            } else {
                el->StretchAllSelectedEffects(delta_step * (end_row - row), mSequenceElements->get_undo_mgr());
            }
        }
    }
}

void EffectsGrid::CutModelEffects(int row_number, bool allLayers) {
    CopyModelEffects(row_number, allLayers);

    mSequenceElements->get_undo_mgr().CreateUndoStep();
    if (!allLayers) {
        EffectLayer* effectLayer = mSequenceElements->GetVisibleEffectLayer(row_number);
        effectLayer->SelectAllEffects();
        effectLayer->DeleteSelectedEffects(mSequenceElements->get_undo_mgr());
    } else {
        Element* element = mSequenceElements->GetVisibleRowInformation(row_number)->element;
        for (int i = 0; i < (int)element->GetEffectLayerCount(); i++) {
            EffectLayer* effectLayer = element->GetEffectLayer(i);
            effectLayer->SelectAllEffects();
            effectLayer->DeleteSelectedEffects(mSequenceElements->get_undo_mgr());
        }
    }
}

void EffectsGrid::CopyModelEffects(int row_number, bool allLayers, bool incSubModels) {
    if (!allLayers) {
        mSequenceElements->UnSelectAllEffects();
        EffectLayer* effectLayer = mSequenceElements->GetVisibleEffectLayer(row_number);
        Effect* effect = effectLayer->GetEffect(0);
        if (effect != nullptr) {
            mDropStartTimeMS = effect->GetStartTimeMS();
            mRangeCursorRow = mRangeStartRow;
            mRangeCursorCol = mRangeStartCol;
            mRangeStartCol = -1;
            mRangeEndCol = -1;
            mRangeStartRow = -1;
            mRangeEndRow = -1;
            mSequenceElements->SelectVisibleEffectsInRowAndTimeRange(row_number, row_number, mDropStartTimeMS, mSequenceElements->GetSequenceEnd());
            ((MainSequencer*)mParent)->CopySelectedEffects();
            effectLayer->UnSelectAllEffects();
            mPartialCellSelected = true;
            mCellRangeSelected = false;
            SetRCToolTip();
        } else {
            ((MainSequencer*)mParent)->PanelRowHeadings->SetCanPaste(false);
        }
    } else {
        Element* e = mSequenceElements->GetVisibleRowInformation(row_number)->element;
        mSequenceElements->UnSelectAllEffects();
        if (incSubModels) {
            // Walk the element tree directly to build clipboard data.
            ModelElement* me = dynamic_cast<ModelElement*>(e);
            if (me == nullptr) {
                if (auto* se = dynamic_cast<SubModelElement*>(e)) me = se->GetModelElement();
            }
            if (me != nullptr) {
                int row = 0;
                int numEffects = 0;
                std::string effect_data;
                effect_data.reserve(64 * 1024);
                auto nonEmptyLayerIndices = [](Element* elem) -> std::vector<int> {
                    std::vector<int> layers;
                    for (int j = 0; j < (int)elem->GetEffectLayerCount(); ++j) {
                        if (elem->GetEffectLayer(j)->GetEffectCount() > 0)
                            layers.push_back(j);
                    }
                    return layers;
                };

                // Main model layers. An element with no effects anywhere still
                // reserves a single row so later elements keep the row number
                // that matches their actual structural position - the paste-side
                // rank math (targetRank = er - startRow0 - sumExtraRows) uses that
                // row number directly to detect the gap.
                std::vector<int> mainLayers = nonEmptyLayerIndices(me);
                if (mainLayers.empty()) {
                    row++;
                } else {
                    for (size_t layerRank = 0; layerRank < mainLayers.size(); layerRank++) {
                        EffectLayer* el = me->GetEffectLayer(mainLayers[layerRank]);
                        for (int x = 0; x < el->GetEffectCount(); x++) {
                            Effect* ef = el->GetEffect(x);
                            if (ef == nullptr) continue;
                            effect_data += ef->GetEffectName();
                            effect_data += '\t';
                            effect_data += ef->GetSettingsAsString();
                            effect_data += '\t';
                            effect_data += ef->GetPaletteAsString();
                            effect_data += '\t';
                            effect_data += std::to_string(ef->GetStartTimeMS());
                            effect_data += '\t';
                            effect_data += std::to_string(ef->GetEndTimeMS());
                            effect_data += '\t';
                            effect_data += std::to_string(row);
                            effect_data += "\t-1000\tNO_PASTE_BY_CELL\tLAYER:";
                            effect_data += std::to_string((int)layerRank);
                            effect_data += '\n';
                            numEffects++;
                        }
                        row++;
                    }
                }

                // Submodel layers
                for (int s = 0; s < me->GetSubModelCount(); s++) {
                    SubModelElement* se = me->GetSubModel(s);
                    if (se == nullptr) continue;
                    std::string smTag = "\tSUBMODEL:" + se->GetName();
                    std::vector<int> smLayers = nonEmptyLayerIndices(se);
                    if (smLayers.empty()) {
                        row++;
                        continue;
                    }
                    for (size_t layerRank = 0; layerRank < smLayers.size(); layerRank++) {
                        EffectLayer* el = se->GetEffectLayer(smLayers[layerRank]);
                        for (int x = 0; x < el->GetEffectCount(); x++) {
                            Effect* ef = el->GetEffect(x);
                            if (ef == nullptr) continue;
                            effect_data += ef->GetEffectName();
                            effect_data += '\t';
                            effect_data += ef->GetSettingsAsString();
                            effect_data += '\t';
                            effect_data += ef->GetPaletteAsString();
                            effect_data += '\t';
                            effect_data += std::to_string(ef->GetStartTimeMS());
                            effect_data += '\t';
                            effect_data += std::to_string(ef->GetEndTimeMS());
                            effect_data += '\t';
                            effect_data += std::to_string(row);
                            effect_data += "\t-1000\tNO_PASTE_BY_CELL";
                            effect_data += smTag;
                            effect_data += "\tLAYER:";
                            effect_data += std::to_string((int)layerRank);
                            effect_data += '\n';
                            numEffects++;
                        }
                        row++;
                    }
                }

                if (numEffects > 0) {
                    std::string copy_data = "CopyFormat1\t0\t";
                    copy_data += std::to_string(numEffects);
                    copy_data += "\t0\t0\t-1000\tNO_PASTE_BY_CELL\tANCHOR_ROW:0\n";
                    copy_data += effect_data;
                    copy_data += "END\n";
                    if (wxTheClipboard != nullptr && wxTheClipboard->Open()) {
                        wxTheClipboard->SetData(new wxTextDataObject(wxString(copy_data)));
                        wxTheClipboard->Close();
                    }
                }
            }
        } else {
            for (int i = 0; i < (int)e->GetEffectLayerCount(); i++) {
                e->GetEffectLayer(i)->SelectAllEffects();
            }
            ((MainSequencer*)mParent)->CopySelectedEffects();
        }
        mSequenceElements->UnSelectAllEffects();
        mPartialCellSelected = true;
        mCellRangeSelected = false;
        mRangeCursorRow = mRangeStartRow;
        mRangeCursorCol = mRangeStartCol;
        mRangeStartCol = -1;
        mRangeEndCol = -1;
        mRangeStartRow = -1;
        mRangeEndRow = -1;
        SetRCToolTip();
    }
}

void EffectsGrid::CopyModelEffectsToModels(int row_number) {
    Row_Information_Struct* ri = mSequenceElements->GetVisibleRowInformation(row_number);
    if (ri == nullptr || ri->element == nullptr)
        return;
    std::string source_name = ri->element->GetModelName();

    int base_source_row = row_number;
    for (size_t r = 0; r < mSequenceElements->GetVisibleRowInformationSize(); ++r) {
        Row_Information_Struct* tr = mSequenceElements->GetVisibleRowInformation(r);
        if (tr && tr->element &&
            tr->element->GetModelName() == source_name &&
            tr->layerIndex == 0 &&
            !tr->submodel &&
            tr->strandIndex < 0) {
            base_source_row = (int)r;
            break;
        }
    }

    CopyModelEffects(base_source_row, true, true);

    xLightsFrame* xlights = xLightsApp::GetFrame();
    wxArrayString choices;
    for (auto it = xlights->AllModels.begin(); it != xlights->AllModels.end(); ++it) {
        Model* m = it->second;
        if (m->Name() == source_name)
            continue;
        if (m->GetDisplayAs() == DisplayAsType::ModelGroup)
            continue;
        if (mSequenceElements->GetElement(m->Name()) == nullptr)
            continue;
        choices.Add(m->Name());
    }

    if (choices.IsEmpty()) {
        wxMessageBox("No other models found in this sequence.", "Copy Layers/SubModels to Models",
                     wxOK | wxICON_INFORMATION, (wxWindow*)mParent);
        return;
    }

    CheckboxSelectDialog dlg((wxWindow*)mParent, _("Copy Layers/SubModels to Models"), choices, wxArrayString(),
                             wxString::Format(_("Copy the layers and submodels of \"%s\" to these models:"), wxString(source_name)));
    if (dlg.ShowModal() != wxID_OK)
        return;

    wxArrayString selections = dlg.GetSelectedItems();
    if (selections.IsEmpty())
        return;

    for (const auto& sel : selections) {
        std::string target_name = sel.ToStdString();

        ModelElement* target_me = dynamic_cast<ModelElement*>(mSequenceElements->GetElement(target_name));
        if (target_me == nullptr)
            continue;

        PasteModelEffectsWithSubModelLayers(target_me);
    }

    // Collapse submodels on all target models now that all pastes are done.
    for (const auto& sel : selections) {
        ModelElement* target_me = dynamic_cast<ModelElement*>(mSequenceElements->GetElement(sel.ToStdString()));
        if (target_me != nullptr) {
            target_me->ShowSubModels(false);
            target_me->ShowStrands(false);
        }
    }
    mSequenceElements->PopulateRowInformation();
    wxCommandEvent eventRowHeaderChanged(EVT_ROW_HEADINGS_CHANGED);
    wxPostEvent(GetParent(), eventRowHeaderChanged);
}

void EffectsGrid::PasteModelEffects(int row_number, bool allLayers) {
    if (allLayers) {
        mDropRow = mSequenceElements->GetVisibleRow(mSequenceElements->GetRowFromVisibleRow(row_number) - mSequenceElements->GetVisibleRowInformation(row_number)->layerIndex);
    } else {
        mDropRow = row_number;
    }
    ((MainSequencer*)mParent)->Paste(true);
    mPartialCellSelected = true;
    ((MainSequencer*)mParent)->PanelRowHeadings->SetCanPaste(true);
}

static bool ReadClipboardEffectData(wxArrayString& all_efdata, wxString* raw_text = nullptr) {
    wxTextDataObject data;
    wxClipboard* cbd = wxClipboard::Get();
    if (!cbd || !cbd->Open())
        return false;
    bool got = (cbd->IsSupported(wxDF_TEXT) || cbd->IsSupported(wxDF_UNICODETEXT)) && cbd->GetData(data);
    cbd->Close();
    if (!got)
        return false;
    wxString text = data.GetText();
    if (raw_text)
        *raw_text = text;
    all_efdata = wxSplit(text, '\n', wxT('\0'));
    if (all_efdata.size() < 2)
        return false;
    wxArrayString banner = wxSplit(all_efdata[0], '\t');
    if (banner.size() < 3 || banner[0] != "CopyFormat1" || wxAtoi(banner[2]) == 0)
        return false;
    return true;
}

void EffectsGrid::PasteModelEffectsWithLayers(int row_number) {
    wxArrayString all_efdata;
    if (!ReadClipboardEffectData(all_efdata)) {
        PasteModelEffects(row_number, true);
        return;
    }

    int start_row = -1;
    int max_row = -1;
    for (size_t i = 1; i < all_efdata.size() - 1; i++) {
        wxArrayString efdata = wxSplit(all_efdata[i], '\t', wxT('\0'));
        if (efdata.size() < 8)
            break;
        if (efdata[7] != "TIMING_EFFECT") {
            int eff_row = wxAtoi(efdata[5]);
            if (start_row == -1)
                start_row = eff_row;
            if (eff_row > max_row)
                max_row = eff_row;
        }
    }

    if (start_row == -1) {
        PasteModelEffects(row_number, true);
        return;
    }

    int layers_needed = max_row - start_row + 1;

    Row_Information_Struct* row_info = mSequenceElements->GetVisibleRowInformation(row_number);
    if (row_info == nullptr)
        return;
    int base_row = row_number - row_info->layerIndex;

    Row_Information_Struct* base_row_info = mSequenceElements->GetVisibleRowInformation(base_row);
    if (base_row_info == nullptr)
        return;
    Element* element = base_row_info->element;
    if (element == nullptr)
        return;

    if (element->GetCollapsed())
        element->SetCollapsed(false);

    int current_layers = (int)element->GetEffectLayerCount();
    int layers_to_add = layers_needed - current_layers;
    if (layers_to_add > 0) {
        xLightsApp::GetFrame()->AbortRender();
        mSequenceElements->get_undo_mgr().CreateUndoStep();
    }

    for (int i = 0; i < layers_to_add; i++) {
        mSequenceElements->GetCommandExecutor().InsertLayer(element, (int)element->GetEffectLayerCount());
    }

    mSequenceElements->PopulateRowInformation();

    mDropRow = base_row;
    ((MainSequencer*)mParent)->Paste(true);
    mPartialCellSelected = true;
    ((MainSequencer*)mParent)->PanelRowHeadings->SetCanPaste(true);

    wxCommandEvent eventRowHeaderChanged(EVT_ROW_HEADINGS_CHANGED);
    wxPostEvent(GetParent(), eventRowHeaderChanged);
}

void EffectsGrid::PasteModelEffectsWithSubModelLayers(int row_number) {
    Row_Information_Struct* ri = mSequenceElements->GetVisibleRowInformation(row_number);
    if (ri == nullptr || ri->element == nullptr)
        return;
    Element* clicked = ri->element;
    ModelElement* me = dynamic_cast<ModelElement*>(clicked);
    if (me == nullptr) {
        auto* se = dynamic_cast<SubModelElement*>(clicked);
        if (se != nullptr) me = se->GetModelElement();
    }
    PasteModelEffectsWithSubModelLayers(me, clicked);
}

void EffectsGrid::PasteModelEffectsWithSubModelLayers(ModelElement* me, Element* clickedElement) {
    if (me == nullptr)
        return;

    wxString raw_clipboard_text;
    wxArrayString all_efdata;
    if (!ReadClipboardEffectData(all_efdata, &raw_clipboard_text))
        return;

    struct RowRange {
        int min_row = std::numeric_limits<int>::max();
        int max_row = std::numeric_limits<int>::min();
    };
    std::map<std::string, RowRange> element_ranges;

    for (size_t i = 1; i < all_efdata.size() - 1; i++) {
        wxArrayString efdata = wxSplit(all_efdata[i], '\t', wxT('\0'));
        if (efdata.size() < 8)
            break;
        if (efdata[7] == "TIMING_EFFECT")
            continue;

        int eff_row = wxAtoi(efdata[5]);
        std::string element_name;
        for (size_t f = 7; f < efdata.size(); f++) {
            if (efdata[f].StartsWith("SUBMODEL:")) {
                element_name = efdata[f].Mid(9).ToStdString();
                break;
            }
        }

        auto it = element_ranges.find(element_name);
        if (it == element_ranges.end()) {
            element_ranges[element_name] = {eff_row, eff_row};
        } else {
            it->second.min_row = std::min(it->second.min_row, eff_row);
            it->second.max_row = std::max(it->second.max_row, eff_row);
        }
    }

    if (element_ranges.empty())
        return;

    // A plain "Copy Effects" (as opposed to "Copy Effects incl SubModels") produces
    // exactly one untagged entry with no SUBMODEL: tag at all. If the user right-clicked
    // a specific submodel/strand row to paste that onto (rather than the model's own
    // row), honor that row as the destination instead of always redirecting flat,
    // untagged content up onto the main model. A real "incl SubModels" copy (multiple
    // entries, or a tagged one) still anchors on the model so its row layout lines up
    // with the submodel names embedded in the clipboard.
    bool singleUntaggedEntry = element_ranges.size() == 1 && element_ranges.begin()->first.empty();
    Element* untaggedTarget = static_cast<Element*>(me);
    if (singleUntaggedEntry && clickedElement != nullptr && clickedElement != static_cast<Element*>(me)) {
        untaggedTarget = clickedElement;
    }

    me->SetCollapsed(false);
    Model* destModel = xlights->AllModels[me->GetModelName()];
    // A plain copy (singleUntaggedEntry) targets the model's own row (or whichever row was
    // clicked), never a submodel/strand, so there's nothing underneath that needs revealing.
    if (!singleUntaggedEntry && (destModel == nullptr || destModel->GetDisplayAs() != DisplayAsType::ModelGroup)) {
        me->ShowSubModels(true);
        me->ShowStrands(true);
    }

    xLightsApp::GetFrame()->AbortRender();

    auto& undo_mgr = mSequenceElements->get_undo_mgr();
    undo_mgr.CreateUndoStep();

    auto& exec = mSequenceElements->GetCommandExecutor();
    auto deleteUnusedLayers = [&exec](Element* elem) {
        for (int i = 0; i < (int)elem->GetEffectLayerCount(); ++i) {
            if (elem->GetEffectLayer(i)->GetEffectCount() == 0 && elem->GetEffectLayerCount() > 1) {
                if (exec.RemoveLayer(elem, i))
                    --i;
            }
        }
    };
    deleteUnusedLayers(me);
    for (int s = 0; s < me->GetSubModelCount(); ++s) {
        deleteUnusedLayers(me->GetSubModel(s));
    }

    // Only the elements the clipboard actually targets (the main model itself for an
    // untagged/"ename empty" entry, plus any submodel named by a SUBMODEL: tag) should be
    // considered for the "already has effects" prompt and erase - not every submodel of
    // me. A group-level "Copy Effects" carries no submodel tags at all, so pasting it here
    // used to wipe every submodel's effects even though none of them were being replaced.
    std::vector<Element*> pasteTargets;
    for (const auto& [ename, range] : element_ranges) {
        if (range.min_row > range.max_row)
            continue;
        Element* target_elem = ename.empty() ? untaggedTarget : static_cast<Element*>(me->GetSubModel(ename, false));
        if (target_elem != nullptr)
            pasteTargets.push_back(target_elem);
    }

    auto elementHasEffects = [](Element* elem) {
        for (size_t i = 0; i < elem->GetEffectLayerCount(); ++i) {
            if (elem->GetEffectLayer(i)->GetEffectCount() > 0)
                return true;
        }
        return false;
    };
    bool hasRemainingEffects = false;
    for (Element* elem : pasteTargets) {
        if (elementHasEffects(elem)) {
            hasRemainingEffects = true;
            break;
        }
    }
    if (hasRemainingEffects) {
        std::string promptName = (pasteTargets.size() == 1) ? pasteTargets.front()->GetName() : me->GetModelName();
        int answer = wxMessageBox(wxString::Format("'%s' already has effects.\nErase existing effects before pasting?", promptName.c_str()),
                                  "Erase Existing Effects", wxYES_NO | wxICON_QUESTION, (wxWindow*)mParent);
        if (answer == wxYES) {
            auto eraseAllEffects = [&undo_mgr](Element* elem) {
                for (size_t i = 0; i < elem->GetEffectLayerCount(); ++i) {
                    elem->GetEffectLayer(i)->RemoveAllEffects(&undo_mgr);
                }
            };
            for (Element* elem : pasteTargets) {
                eraseAllEffects(elem);
                deleteUnusedLayers(elem);
            }
        }
    }

    for (const auto& [ename, range] : element_ranges) {
        if (range.min_row > range.max_row)
            continue;
        int layers_needed = range.max_row - range.min_row + 1;
        Element* target_elem = ename.empty() ? untaggedTarget : static_cast<Element*>(me->GetSubModel(ename, false));
        if (target_elem == nullptr)
            continue;

        int current_layers = (int)target_elem->GetEffectLayerCount();
        for (int i = current_layers; i < layers_needed; i++) {
            exec.InsertLayer(target_elem, (int)target_elem->GetEffectLayerCount());
        }
    }

    mSequenceElements->PopulateRowInformation();

    // Find the paste destination's absolute row - the model's own row for a real "incl
    // SubModels" copy, or the specific submodel/strand row the user right-clicked when
    // pasting a plain, untagged copy directly onto it (see untaggedTarget above).
    int base_abs_index = -1;
    for (size_t r = 0; r < (size_t)mSequenceElements->GetRowInformationSize(); ++r) {
        Row_Information_Struct* tr = mSequenceElements->GetRowInformation(r);
        if (tr && tr->element == untaggedTarget &&
            tr->layerIndex == 0 && tr->strandIndex < 0) {
            base_abs_index = tr->Index;
            break;
        }
    }
    if (base_abs_index < 0)
        return;

    mDropRow = mSequenceElements->GetVisibleRow(base_abs_index);

    // The single-effect Paste path uses mDropStartTimeMS, so seed it here so effects land at their original times.
    if (all_efdata.size() > 1) {
        wxArrayString firstEff = wxSplit(all_efdata[1], '\t', wxT('\0'));
        if (firstEff.size() >= 4)
            mDropStartTimeMS = wxAtoi(firstEff[3]);
    }

    Paste(raw_clipboard_text, xlights_version_string, true, true);
    mPartialCellSelected = true;
    ((MainSequencer*)mParent)->PanelRowHeadings->SetCanPaste(true);
}

void EffectsGrid::DuplicateSelectedEffects() {
    DuplicateDialog dialog(mParent, ((MainSequencer*)mParent)->PasteByCellActive());

    if (dialog.ShowModal() == wxID_OK) {
        if (mSelectedEffect != nullptr) {
            bool paste_by_cell = ((MainSequencer*)mParent)->PasteByCellActive();

            EffectLayer* tel{ nullptr };
            if (paste_by_cell) {
                tel = mSequenceElements->GetVisibleEffectLayer(mSequenceElements->GetSelectedTimingRow());
                if (tel == nullptr) {
                    return;
                }
                long start = mSelectedEffect->GetStartTimeMS();
                long end = mSelectedEffect->GetEndTimeMS();
                long length = end - start;

                // No timing mark covers the selected effect's start (it begins in a
                // gap), so there is no cell column to duplicate from.
                Effect* startTiming = tel->GetEffectByTime(mSelectedEffect->GetStartTimeMS());
                if (startTiming == nullptr) {
                    return;
                }
                long startCol = startTiming->GetID() + 2;
                if (mSelectedEffect->GetStartTimeMS() == 0) { // first timing mark in the zero column, and second timing mark has start column of 0 too
                    startCol--;
                }
                auto el = mSelectedEffect->GetParentEffectLayer();
                mSelectedEffect->GetEffectIndex();
                for (int i = 0; i < dialog.GetCount(); ++i) {
                    startCol += dialog.GetGap();
                    Effect* eff = tel->GetEffect(startCol);
                    if (nullptr != eff) {
                        long newstart = mTimeline->RoundToMultipleOfPeriod(eff->GetStartTimeMS(), mSequenceElements->GetFrequency());
                        long newEnd;
                        if (dialog.GetRetainDuration()) {
                            newEnd = mTimeline->RoundToMultipleOfPeriod(newstart + length, mSequenceElements->GetFrequency());
                        } else {
                            newEnd = mTimeline->RoundToMultipleOfPeriod(eff->GetEndTimeMS(), mSequenceElements->GetFrequency());
                        }
                        if (!el->HasEffectsInTimeRange(newstart, newEnd)) {
                            auto& exec = mSequenceElements->GetCommandExecutor();
                            Effect* newef = exec.AddEffect(el, xlights->GetEffectManager().GetEffectName(mSelectedEffect->GetEffectIndex()), mSelectedEffect->GetSettingsAsString(), mSelectedEffect->GetPaletteAsString(), newstart, newEnd, EFFECT_SELECTED, false);
                            if (newef != nullptr) {
                                exec.EditEffect(newef, [](Effect& e) { e.HandlePastedSymbolLink(); });
                            }
                        }
                    }
                    ++startCol;
                }
            } else {
                long start = mSelectedEffect->GetStartTimeMS();
                long end = mSelectedEffect->GetEndTimeMS();
                long length = end - start;

                auto el = mSelectedEffect->GetParentEffectLayer();
                long newstart = end;
                for (int i = 0; i < dialog.GetCount(); ++i) {
                    newstart += (dialog.GetGap() * length);
                    newstart = mTimeline->RoundToMultipleOfPeriod(newstart, mSequenceElements->GetFrequency());
                    long newEnd = mTimeline->RoundToMultipleOfPeriod(newstart + length, mSequenceElements->GetFrequency());
                    if (!el->HasEffectsInTimeRange(newstart, newEnd)) {
                        auto& exec = mSequenceElements->GetCommandExecutor();
                        Effect* newef = exec.AddEffect(el, xlights->GetEffectManager().GetEffectName(mSelectedEffect->GetEffectIndex()), mSelectedEffect->GetSettingsAsString(), mSelectedEffect->GetPaletteAsString(), newstart, newEnd, EFFECT_SELECTED, false);
                        if (newef != nullptr) {
                            exec.EditEffect(newef, [](Effect& e) { e.HandlePastedSymbolLink(); });
                        }
                    }
                    newstart = newEnd;
                }
            }
        }
    }
}

void EffectsGrid::DuplicateSelectedTimingToTrack() {
    if (mSelectedEffect == nullptr) {
        return;
    }

    TimingElement* sourceElement = dynamic_cast<TimingElement*>(mSelectedEffect->GetParentEffectLayer()->GetParentElement());
    if (sourceElement == nullptr) {
        return;
    }

    // Gather the highlighted marks from every layer (Phrase/Word/Phoneme) of the
    // source track, not just the row that was right-clicked - a selection can span
    // multiple layers (e.g. a phrase and its words highlighted together).
    std::map<int, std::vector<Effect*>> selectedEffectsByLayer;
    for (size_t li = 0; li < sourceElement->GetEffectLayerCount(); ++li) {
        EffectLayer* layer = sourceElement->GetEffectLayer((int)li);
        for (int i = 0; i < layer->GetEffectCount(); ++i) {
            Effect* e = layer->GetEffect(i);
            if (e->GetSelected() != EFFECT_NOT_SELECTED) {
                selectedEffectsByLayer[(int)li].push_back(e);
            }
        }
    }
    if (selectedEffectsByLayer.empty()) {
        int layerIndex = -1;
        EffectLayer* sourceLayer = mSelectedEffect->GetParentEffectLayer();
        for (size_t i = 0; i < sourceElement->GetEffectLayerCount(); ++i) {
            if (sourceElement->GetEffectLayer((int)i) == sourceLayer) {
                layerIndex = (int)i;
                break;
            }
        }
        if (layerIndex < 0) {
            return;
        }
        selectedEffectsByLayer[layerIndex].push_back(mSelectedEffect);
    }

    wxArrayString choices;
    std::vector<TimingElement*> candidates;
    int numTiming = mSequenceElements->GetNumberOfTimingElements();
    for (int i = 0; i < numTiming; ++i) {
        TimingElement* te = mSequenceElements->GetTimingElement(i);
        if (te == nullptr || te == sourceElement) {
            continue;
        }
        choices.Add(te->GetName());
        candidates.push_back(te);
    }

    if (choices.IsEmpty()) {
        wxMessageBox("No other timing tracks found in this sequence.", "Duplicate Selection to Timing Track",
                     wxOK | wxICON_INFORMATION, (wxWindow*)mParent);
        return;
    }

    wxSingleChoiceDialog dlg((wxWindow*)mParent, "Duplicate the selected timing marks to which timing track?",
                             "Duplicate Selection to Timing Track", choices);
    if (dlg.ShowModal() != wxID_OK) {
        return;
    }

    TimingElement* destElement = candidates[dlg.GetSelection()];

    mSequenceElements->get_undo_mgr().CreateUndoStep();
    int skipped = 0;
    for (auto& [layerIndex, selectedEffects] : selectedEffectsByLayer) {
        while ((int)destElement->GetEffectLayerCount() <= layerIndex) {
            if (mSequenceElements->GetCommandExecutor().InsertLayer(destElement, (int)destElement->GetEffectLayerCount(), false) == nullptr)
                break;
        }
        EffectLayer* destLayer = destElement->GetEffectLayer(layerIndex);
        destLayer->UnSelectAllEffects();
        for (Effect* e : selectedEffects) {
            long start = e->GetStartTimeMS();
            long end = e->GetEndTimeMS();
            if (destLayer->HasEffectsInTimeRange(start, end)) {
                skipped++;
                continue;
            }
            mSequenceElements->GetCommandExecutor().AddEffect(destLayer, e->GetEffectName(), e->GetSettingsAsString(), e->GetPaletteAsString(), start, end, EFFECT_SELECTED, false);
        }
    }
    destElement->SetCollapsed(false);

    if (skipped > 0) {
        wxMessageBox(wxString::Format("%d timing mark(s) were skipped because they overlap existing marks on the destination track.", skipped),
                     "Duplicate Selection to Timing Track", wxOK | wxICON_WARNING, (wxWindow*)mParent);
    }

    mSequenceElements->PopulateRowInformation();
    ((MainSequencer*)mParent)->ShowTimingTrack(destElement);
    wxCommandEvent eventRowHeaderChanged(EVT_ROW_HEADINGS_CHANGED);
    wxPostEvent(mParent, eventRowHeaderChanged);
}

void EffectsGrid::DrawSongStructureOverlays(xlGraphicsContext* ctx) {
    if (mSequenceElements == nullptr || mTimeline == nullptr) return;
    const SongStructureManager& ssm = mSequenceElements->GetSongStructureManager();
    if (!ssm.HasRegions()) return;

    int width = getWidth();

    ctx->enableBlending();

    for (size_t i = 0; i < ssm.GetRegionCount(); i++) {
        const SongStructureRegion& region = ssm.GetRegion(i);

        int x1 = mTimeline->GetPositionFromTimeMS(region.startTimeMS);
        int x2 = mTimeline->GetPositionFromTimeMS(region.endTimeMS);

        if (x2 < 0 || x1 > width) continue;
        x1 = std::max(0, x1);
        x2 = std::min(width, x2);
        if (x2 <= x1) continue;

        uint8_t r = (region.colorARGB >> 16) & 0xFF;
        uint8_t g = (region.colorARGB >> 8) & 0xFF;
        uint8_t b = region.colorARGB & 0xFF;

        xlColor overlayColor(r, g, b, 18);

        xlVertexAccumulator* va = ctx->createVertexAccumulator();
        va->AddRectAsTriangles(x1, 0, x2, mWindowHeight);
        ctx->drawTriangles(va, overlayColor);
        delete va;
    }

    if (ssm.GetRegionCount() >= 2) {
        // White boundary lines vanish against the light-mode grid background.
        xlColor lineColor = IsDarkMode() ? xlColor(255, 255, 255, 40) : xlColor(0, 0, 0, 60);
        for (size_t i = 1; i < ssm.GetRegionCount(); i++) {
            int boundaryTimeMS = ssm.GetRegion(i).startTimeMS;
            int xPos = mTimeline->GetPositionFromTimeMS(boundaryTimeMS);
            if (xPos >= 0 && xPos <= width) {
                xlVertexAccumulator* va = ctx->createVertexAccumulator();
                va->AddVertex(xPos, 0);
                va->AddVertex(xPos, mWindowHeight);
                ctx->drawLines(va, lineColor);
                delete va;
            }
        }
    }

    ctx->disableBlending();
}

void EffectsGrid::DrawCollabOverlay(xlGraphicsContext* ctx) {
    // Live collaboration: rows assigned to someone (a tint and a band in
    // their colour), other participants' selections (an outline in
    // their colour each) and soft locks (their initials), this user's edits
    // still waiting for the host (dashed), and remote edits (a brief flash).
    CollabOverlay* o = CollabOverlay::Current();
    if (o == nullptr || mSequenceElements == nullptr || mTimeline == nullptr) return;
    int width = getWidth();
    float factor = translateToBacking(1.0);
    const xlFontInfo& font = xlFontInfo::FindFont(curFontSize);
    xlVertexColorAccumulator* fills = ctx->createVertexColorAccumulator();
    xlVertexColorAccumulator* outlineLines = ctx->createVertexColorAccumulator();
    xlVertexColorAccumulator* ghostLines = ctx->createVertexColorAccumulator();
    xlVertexTextureAccumulator* labels = ctx->createVertexTextureAccumulator();
    for (int row = 0; row < (int)mSequenceElements->GetVisibleRowInformationSize(); row++) {
        Row_Information_Struct* ri = mSequenceElements->GetVisibleRowInformation(row);
        EffectLayer* layer = mSequenceElements->GetEffectLayer(ri);
        if (layer == nullptr) continue;
        float y1 = row * DEFAULT_ROW_HEADING_HEIGHT + 1;
        float y2 = (row + 1) * DEFAULT_ROW_HEADING_HEIGHT - 1;
        auto as = o->assigned.find(ri->element->GetUid());
        if (as != o->assigned.end()) {
            // A row only one participant may edit: tinted in their colour,
            // lighter when it is this user's.
            const xlColor& c = as->second.colour;
            fills->AddRectAsTriangles(0, y1, width, y2, xlColor(c.red, c.green, c.blue, as->second.mine ? 14 : 34));
            fills->AddRectAsTriangles(0, y2 - 2, width, y2, xlColor(c.red, c.green, c.blue, 170));
        }
        for (int i = 0; i < layer->GetEffectCount(); i++) {
            Effect* e = layer->GetEffect(i);
            float x1 = mTimeline->GetPositionFromTimeMS(e->GetStartTimeMS());
            float x2 = mTimeline->GetPositionFromTimeMS(e->GetEndTimeMS());
            if (x2 < 0) continue;
            if (x1 > width) break;
            SeqObjectId uid = e->GetUid();
            auto f = o->flashUntil.find(uid);
            if (f != o->flashUntil.end() && f->second > o->now) {
                fills->AddRectAsTriangles(x1, y1, x2, y2, xlColor(255, 220, 0, 90));
            }
            auto out = o->outlines.find(uid);
            if (out != o->outlines.end()) {
                for (size_t k = 0; k < out->second.size(); ++k) {
                    float in = 1.0f + 2.0f * k;
                    outlineLines->AddRectAsLines(x1 + in, y1 + in, x2 - in, y2 - in, out->second[k]);
                }
            }
            auto lock = o->locks.find(uid);
            if (lock != o->locks.end()) {
                float tw = font.widthOf(lock->second.initials, factor);
                float bh = (y2 - y1) * 0.6f;
                fills->AddRectAsTriangles(x1 + 2, y1 + 1, x1 + 6 + tw, y1 + 1 + bh, lock->second.colour);
                font.populate(*labels, x1 + 4, y1 + bh - 1, lock->second.initials, factor);
            }
        }
        for (const auto& g : o->ghosts) {
            if (g.effect.layer != layer->GetUid()) continue;
            float gx1 = mTimeline->GetPositionFromTimeMS(g.startMS);
            float gx2 = mTimeline->GetPositionFromTimeMS(g.endMS);
            if (gx2 < 0 || gx1 > width) continue;
            xlColor tint = g.deleting ? xlColor(200, 40, 40, 60) : xlColor(o->ghostColour.red, o->ghostColour.green, o->ghostColour.blue, 50);
            fills->AddRectAsTriangles(gx1, y1 + 1, gx2, y2 - 1, tint);
            ghostLines->AddRectAsDashedLines(gx1 + 1, y1 + 2, gx2 - 1, y2 - 2, translateToBacking(5), o->ghostColour);
        }
    }
    ctx->enableBlending();
    ctx->drawTriangles(fills->Flush());
    ctx->drawLines(outlineLines->Flush());
    ctx->drawLines(ghostLines->Flush());
    if (fontTexture != nullptr) {
        ctx->drawTexture(labels->Flush(), fontTexture);
    }
    ctx->disableBlending();
    delete fills;
    delete outlineLines;
    delete ghostLines;
    delete labels;
}

void EffectsGrid::DrawAgentPresence(xlGraphicsContext* ctx) {
    AgentPresence* ap = AgentPresence::Current();
    if (ap == nullptr || ap->agents.empty() || mSequenceElements == nullptr || mTimeline == nullptr) return;
    int width = getWidth();
    xlVertexColorAccumulator* fills = ctx->createVertexColorAccumulator();
    bool any = false;
    for (int row = 0; row < (int)mSequenceElements->GetVisibleRowInformationSize(); row++) {
        Row_Information_Struct* ri = mSequenceElements->GetVisibleRowInformation(row);
        if (ri == nullptr || ri->element == nullptr) continue;
        float y1 = row * DEFAULT_ROW_HEADING_HEIGHT + 1;
        float y2 = (row + 1) * DEFAULT_ROW_HEADING_HEIGHT - 1;
        for (const auto& a : ap->agents) {
            bool focused = false;
            for (const auto& r : a.rows) {
                if (r == ri->element->GetName()) {
                    focused = true;
                    break;
                }
            }
            if (!focused) continue;
            float x1 = 0;
            float x2 = width;
            if (a.startMS >= 0 && a.endMS > a.startMS) {
                x1 = std::max(0.0f, (float)mTimeline->GetPositionFromTimeMS(a.startMS));
                x2 = std::min((float)width, (float)mTimeline->GetPositionFromTimeMS(a.endMS));
            }
            if (x2 <= x1) continue;
            fills->AddRectAsTriangles(x1, y1, x2, y2, xlColor(a.colour.red, a.colour.green, a.colour.blue, 28));
            fills->AddRectAsTriangles(x1, y2 - 2, x2, y2, xlColor(a.colour.red, a.colour.green, a.colour.blue, 150));
            any = true;
        }
    }
    if (any) {
        ctx->enableBlending();
        ctx->drawTriangles(fills->Flush());
        ctx->disableBlending();
    }
    delete fills;
}

void EffectsGrid::FillRegionFromTimingMarks() {
    Effect* sourceEffect = mSelectedEffect;
    if (sourceEffect == nullptr) {
        spdlog::debug("FillRegionFromTimingMarks: No source effect");
        return;
    }

    EffectLayer* el = sourceEffect->GetParentEffectLayer();
    if (el == nullptr) {
        spdlog::debug("FillRegionFromTimingMarks: No parent effect layer");
        return;
    }

    SongStructureManager& ssm = mSequenceElements->GetSongStructureManager();
    const SongStructureRegion* region = ssm.GetRegionAtTime(sourceEffect->GetStartTimeMS());
    if (region == nullptr) {
        spdlog::debug("FillRegionFromTimingMarks: No song structure region at time {}", sourceEffect->GetStartTimeMS());
        return;
    }

    spdlog::debug("FillRegionFromTimingMarks: Region '{}' [{}-{} ms]",
        region->name, region->startTimeMS, region->endTimeMS);

    Element* timingElement = GetActiveTimingElement();
    if (timingElement == nullptr) {
        spdlog::debug("FillRegionFromTimingMarks: No active timing element");
        return;
    }

    TimingElement* te = dynamic_cast<TimingElement*>(timingElement);
    if (te == nullptr) {
        return;
    }

    EffectLayer* timingLayer = nullptr;
    for (int i = te->GetEffectLayerCount() - 1; i >= 0; i--) {
        EffectLayer* tl = te->GetEffectLayer(i);
        if (tl != nullptr && tl->GetEffectCount() > 0) {
            timingLayer = tl;
            break;
        }
    }

    if (timingLayer == nullptr) {
        spdlog::debug("FillRegionFromTimingMarks: No timing layer with marks found");
        return;
    }

    std::string effectName = xlights->GetEffectManager().GetEffectName(sourceEffect->GetEffectIndex());
    std::string settings = sourceEffect->GetSettingsAsString();
    std::string palette = sourceEffect->GetPaletteAsString();
    long sourceStart = sourceEffect->GetStartTimeMS();
    long sourceEnd = sourceEffect->GetEndTimeMS();
    long sourceDuration = sourceEnd - sourceStart;

    mSequenceElements->get_undo_mgr().CreateUndoStep();

    int effectsCreated = 0;

    for (int i = 0; i < timingLayer->GetEffectCount(); i++) {
        Effect* timingMark = timingLayer->GetEffect(i);
        long markStart = timingMark->GetStartTimeMS();
        long markEnd = timingMark->GetEndTimeMS();

        if (markEnd <= region->startTimeMS || markStart >= region->endTimeMS) {
            continue;
        }

        if (markStart < region->startTimeMS) {
            markStart = region->startTimeMS;
        }

        // Skip the timing mark that overlaps with the source effect
        if (markStart < sourceEnd && markEnd > sourceStart) {
            continue;
        }

        long newStart = mTimeline->RoundToMultipleOfPeriod(markStart, mSequenceElements->GetFrequency());
        long newEnd = mTimeline->RoundToMultipleOfPeriod(newStart + sourceDuration, mSequenceElements->GetFrequency());

        if (newEnd > region->endTimeMS) {
            newEnd = mTimeline->RoundToMultipleOfPeriod(region->endTimeMS, mSequenceElements->GetFrequency());
        }

        if (newEnd <= newStart) continue;

        if (el->HasEffectsInTimeRange(newStart, newEnd)) {
            continue;
        }

        Effect* newEffect = mSequenceElements->GetCommandExecutor().AddEffect(el, effectName, settings, palette,
            newStart, newEnd, EFFECT_NOT_SELECTED, false);
        if (newEffect != nullptr) {
            effectsCreated++;
        }
    }

    if (effectsCreated == 0) {
        mSequenceElements->get_undo_mgr().CancelLastStep();
    }

    spdlog::debug("FillRegionFromTimingMarks: Created {} effects in region '{}'",
        effectsCreated, region->name);

    sendRenderDirtyEvent();
    ForceRefresh();
}

void EffectsGrid::CreateSymbolFromEffect()
{
    Effect* targetEffect = _rightClickEffect != nullptr ? _rightClickEffect : mSelectedEffect;
    if (targetEffect == nullptr) {
        return;
    }

    EffectSymbolManager& symbolMgr = mSequenceElements->GetEffectSymbolManager();

    wxTextEntryDialog dlg(this, "Enter a name for the effect symbol:", "Create Effect Symbol",
        xlights->GetEffectManager().GetEffectName(targetEffect->GetEffectIndex()) + " Symbol");

    if (dlg.ShowModal() != wxID_OK) {
        return;
    }

    std::string symbolName = dlg.GetValue().ToStdString();
    if (symbolName.empty()) {
        wxMessageBox("Symbol name cannot be empty.", "Error", wxOK | wxICON_ERROR, this);
        return;
    }

    if (symbolMgr.GetSymbolByName(symbolName) != nullptr) {
        wxMessageBox("A symbol with this name already exists. Please choose a different name.",
            "Error", wxOK | wxICON_ERROR, this);
        return;
    }

    if (!SymbolEdits::Create(*mSequenceElements, symbolName, targetEffect).empty()) {
        wxMessageBox(wxString::Format("Symbol '%s' created successfully.\nThe effect is now linked to this symbol.",
            symbolName.c_str()), "Symbol Created", wxOK | wxICON_INFORMATION, this);
    }
}

void EffectsGrid::UnlinkEffectFromSymbol()
{
    auto selectedEffects = GetSelectedEffects();

    auto includeIfMissing = [&selectedEffects](Effect* candidate) {
        if (candidate == nullptr) return;
        for (const auto& ef : selectedEffects) {
            if (ef == candidate) return;
        }
        selectedEffects.push_back(candidate);
    };
    includeIfMissing(mSelectedEffect);
    includeIfMissing(_rightClickEffect);

    SymbolEdits::Unlink(*mSequenceElements, std::vector<Effect*>(selectedEffects.begin(), selectedEffects.end()));

    sendRenderDirtyEvent();
}

void EffectsGrid::LinkEffectToSymbol(int symbolIndex)
{
    EffectSymbolManager& symbolMgr = mSequenceElements->GetEffectSymbolManager();
    std::vector<EffectSymbol*> symbols = symbolMgr.GetAllSymbols();

    if (symbolIndex < 0 || symbolIndex >= static_cast<int>(symbols.size())) {
        return;
    }

    EffectSymbol* symbol = symbols[symbolIndex];
    if (symbol == nullptr) {
        return;
    }

    std::vector<Effect*> effectsToLink;

    auto includeIfMissing = [&effectsToLink](Effect* candidate) {
        if (candidate == nullptr) return;
        if (candidate->GetParentEffectLayer()->GetParentElement()->GetType() == ElementType::ELEMENT_TYPE_TIMING) return;
        for (Effect* existing : effectsToLink) {
            if (existing == candidate) return;
        }
        effectsToLink.push_back(candidate);
    };

    includeIfMissing(_rightClickEffect);

    auto selectedEffects = GetSelectedEffects();
    for (Effect* eff : selectedEffects) {
        includeIfMissing(eff);
    }

    includeIfMissing(mSelectedEffect);

    if (effectsToLink.empty()) {
        return;
    }

    SymbolEdits::Link(*mSequenceElements, effectsToLink, symbol->GetId());

    sendRenderDirtyEvent();
}
