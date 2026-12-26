#pragma once

#include <wx/dialog.h>

#include "models/DMX/DmxMovingHeadAdv.h"

class wxButton;
class wxGrid;
class wxGridEvent;

class PositionZoneDialog: public wxDialog
{
    public:

        PositionZoneDialog(DmxMovingHeadAdv& model, std::vector<PositionZone>& zones, wxWindow* parent);
        virtual ~PositionZoneDialog();

    private:

        void OnButton_AddZoneClick(wxCommandEvent& event);
        void OnButton_DeleteZoneClick(wxCommandEvent& event);
        void OnGrid_ZonesCellChanged(wxGridEvent& event);
        void OnButton_ExportZonesClick(wxCommandEvent& event);
        void OnButton_ImportZonesClick(wxCommandEvent& event);

        void AppendZoneRow(const PositionZone& zone);
        void ZonesChanged();
        static wxString ZoneDisplayName(const PositionZone& zone, size_t index);
        void FlushPendingExportNotifications();

        DmxMovingHeadAdv& _model;
        std::vector<PositionZone>& _zones;

        // Notifying other models' AddASAPWork while this dialog is still modal lets the
        // queued CallAfter(DoASAPWork) fire mid-dialog (wx dispatches CallAfter events even
        // inside a nested modal loop) and rebuild the layout/property grid out from under this
        // dialog's own parent grid, so these are collected during Export and only flushed once
        // this dialog's modal session has fully ended (see the destructor).
        std::vector<DmxMovingHeadAdv*> _pendingExportNotifyTargets;

        bool _valueRefused = false;
        wxGrid* Grid_Zones;
        wxButton* Button_DeleteZone;
        wxButton* Button_ExportZones;
};
