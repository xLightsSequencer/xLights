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

class xLightsFrame;

namespace pugi { class xml_node; }

#include <wx/dialog.h>

#include <set>

#include "render/SequenceData.h"

class OutputManager;
class wxButton;
class wxCheckBox;
class wxChoice;
class wxFileDialog;
class wxStaticText;
class wxTextCtrl;

typedef SequenceData SeqDataType;

class ConvertDialog: public wxDialog
{
    xLightsFrame* _parent;
    wxString msgBuffer;
    wxArrayString FileNames;
    SeqDataType& SeqData;
    OutputManager* _outputManager;
    std::set<int> LorTimingList; // contains a list of period numbers, set by ReadLorFile()
    std::string& mediaFilename;
    wxArrayString& ChannelNames;
    wxArrayInt& ChannelColors;
    wxArrayString& ChNames;

    bool mapEmptyChannels();
    bool showChannelMapping();
    bool isSetOffAtEnd();
    bool WriteLedBlinkyFile(const wxString& filename);
    bool WriteVixenFile(const wxString& filename);
    void WriteVirFile(const wxString& filename) const;
    void WriteHLSFile(const wxString& filename) const;
    void WriteLSPFile(const wxString& filename) const;
    void WriteLorFile(const wxString& filename);
    void WriteLcbFile(const wxString& filename) const;
    void WriteConductorFile(const wxString& filename) const;
    bool LoadVixenProfile(const wxString& ProfileName, wxArrayInt& VixChannels, wxArrayString& VixChannelNames);
    void ReadConductorFile(const wxString& FileName);
    void ReadGlediatorFile(const wxString& FileName);
    void ReadVixFile(const wxString& filename);
    void ReadHLSFile(const wxString& filename);
    void ReadLorFile(const wxString& filename, int LORImportInterval);
    void DoConversion(const wxString& Filename, const wxString& Out3);
    wxString FromAscii(const char *val);
    wxString getAttributeValueSafe(pugi::xml_node node, const char * name);

	public:

        void PlayerError(const wxString& msg);
        void ConversionError(const wxString& msg);
        void AppendConvertStatus(const wxString &msg, bool flushBuffer = true);
        void SetStatusText(const wxString &msg);
        ConvertDialog(wxWindow* parent, SeqDataType& SeqData_, OutputManager* outputManager_, std::string& mediaFilename_, wxArrayString& ChannelNames_, wxArrayInt& ChannelColors_, wxArrayString& ChNames_);

        wxButton* ButtonChooseFile;
        wxButton* ButtonStartConversion;
        wxCheckBox* CheckBoxMapEmptyChannels;
        wxCheckBox* CheckBoxOffAtEnd;
        wxCheckBox* CheckBoxShowChannelMapping;
        wxCheckBox* MapLORChannelsWithNoNetwork;
        wxChoice* ChoiceOutputFormat;
        wxChoice* LORImportTimeResolution;
        wxFileDialog* FileDialogConvert;
        wxStaticText* StaticTextStatus;
        wxTextCtrl* TextCtrlConversionStatus;
        wxTextCtrl* TextCtrlFilename;

    private:
        void ValidateWindow();
        void OnButtonChooseFileClick(wxCommandEvent& event);
        void OnButtonStartConversionClick(wxCommandEvent& event);
};
