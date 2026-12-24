/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "VAMPPluginDialog.h"
#include "render/SequenceFile.h"
#include "TimingDialogLayout.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <vector>

#include <wx/wx.h>
#include <wx/checkbox.h>
#include <wx/choice.h>
#include <wx/slider.h>
#include <wx/progdlg.h>

#include "vamp-hostsdk/PluginLoader.h"
#include "UtilFunctions.h"
#include "shared/utils/wxUtilities.h"
#include "xLightsMain.h"

using namespace Vamp;

VAMPPluginDialog::VAMPPluginDialog(wxWindow* parent,wxWindowID id,const wxPoint& pos,const wxSize& size) :
    wxDialog(parent, id, wxEmptyString, pos, size, wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER | wxMAXIMIZE_BOX)
{
    _form = new wxScrolledWindow(this, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxVSCROLL | wxTAB_TRAVERSAL);
    _form->SetScrollRate(0, FromDIP(10));
    TimingName = new wxTextCtrl(_form, wxID_ANY, _("Timing"));
}

VAMPPluginDialog::~VAMPPluginDialog()
{
}

namespace {
std::function<float()> CreateNumberControl(wxWindow* parent, const Vamp::PluginBase::ParameterDescriptor& param, float value, wxWindow*& row)
{
    const double min = param.minValue;
    const double range = std::max(0.0, double(param.maxValue) - min);
    double step = param.isQuantized ? param.quantizeStep : 0.0;
    if (step <= 0.0) {
        // 1000 to 10000 steps, each a round number
        step = range > 0.0 ? std::pow(10.0, std::floor(std::log10(range) - 3.0 + 1e-6)) : 1.0;
    }
    // Quantized settings stay on their steps, others also reach the maximum. 0.01 absorbs the rounding of float steps.
    const double steps = param.isQuantized ? std::floor(range / step + 0.01) : std::ceil(range / step - 0.01);
    const int last = std::max(1, int(steps));
    const int start = std::clamp(int(std::lround((value - min) / step)), 0, last);
    auto valueAt = [=](int position) { return position == start ? value : float(min + std::min(position * step, range)); };
    auto textAt = [=](int position) { return wxString::Format("%g", valueAt(position)); };

    row = new wxPanel(parent);
    auto* slider = new wxSlider(row, wxID_ANY, start, 0, last, wxDefaultPosition, row->FromDIP(wxSize(200, -1)));
    slider->SetToolTip(wxString::FromUTF8(param.description));
    auto* text = new wxStaticText(row, wxID_ANY, textAt(start));
    int width = text->GetTextExtent("00.000").x; // so most sliders get the same length
    for (int position : { 0, 1, start, last - 1, last }) {
        width = std::max(width, text->GetTextExtent(textAt(position)).x);
    }
    text->SetMinSize(wxSize(width, -1));
    auto* sizer = new wxBoxSizer(wxHORIZONTAL);
    sizer->Add(slider, 1, wxALIGN_CENTER_VERTICAL | wxRIGHT, row->FromDIP(8));
    sizer->Add(text, 0, wxALIGN_CENTER_VERTICAL);
    row->SetSizer(sizer);
    row->SetToolTip(slider->GetToolTipText());

    slider->Bind(wxEVT_SLIDER, [=](wxCommandEvent&) { text->SetLabel(textAt(slider->GetValue())); });
    return [=] { return valueAt(slider->GetValue()); };
}
}

// Opens as high as the settings need, or scrolls them when the screen is too small.
void VAMPPluginDialog::FitToScreen()
{
    wxSize form = _form->GetSizer()->GetMinSize();
    _form->SetMinSize(wxSize(form.x + wxSystemSettings::GetMetric(wxSYS_VSCROLL_X, this), std::min(form.y, FromDIP(160))));
    TimingDialogLayout::AddButtons(this, _form, _("Generate"));
    const wxSize around = GetSize() - _form->GetSize();
    const int room = wxDisplay(GetParent()).GetClientArea().GetHeight() - around.y;
    SetSize(around + wxSize(_form->GetMinSize().x, std::min(form.y, room)));
    CentreOnParent();
}

enum class VAMPCONVERT {
    USELABEL,
    USEFIRSTVALUE,
    USEFIRSTVALUEASMIDINOTE
};

void processFeatures( Vamp::Plugin::FeatureList &feature, std::vector<int> &starts, std::vector<int> &ends, std::vector<std::string> &labels, VAMPCONVERT convert) {
    bool hadDuration = true;
    for (size_t x = 0; x < feature.size(); x++) {
        int start = feature[x].timestamp.msec() + feature[x].timestamp.sec * 1000;
        starts.push_back(start);
        if (!hadDuration) {
            ends.push_back(start);
        }
        hadDuration = feature[x].hasDuration;
        if (hadDuration) {
            int end = start + feature[x].duration.msec() + feature[x].duration.sec * 1000;
            ends.push_back(end);
        }
        if (convert == VAMPCONVERT::USEFIRSTVALUE) {
            labels.push_back(wxString::Format("%f", feature[x].values[0]));
        } else if (convert == VAMPCONVERT::USEFIRSTVALUEASMIDINOTE) {
            labels.push_back(AudioManager::MidiToNote(feature[x].values[0]));
        } else {
            labels.push_back(feature[x].label);
        }
    }
    if (!hadDuration) {
        ends.push_back(starts[starts.size() - 1]);
    }
}

wxString VAMPPluginDialog::ProcessPlugin(SequenceFile* xml_file, xLightsFrame *xLightsParent, const wxString &name, AudioManager* media) 
{
    Vamp::Plugin *p = media->GetVamp()->GetPlugin(std::string(name.c_str()));
    SetTitle(wxString::FromUTF8(p->getName()));

    int output = 0;
    Plugin::OutputList outputs = p->getOutputDescriptors();
    if (outputs.size() > 1) {
        for (size_t x = 0; x < outputs.size(); x++) {
            wxString pname = wxString::FromUTF8(p->getName().c_str());
            wxString outputName = wxString::FromUTF8(outputs[x].name.c_str());
            if (outputName != pname) {
                pname = wxString::Format(wxT("%s: %s"),
                                        pname.c_str(), outputName.c_str());
            }
            if (name == pname) {
                output = x;
                TimingName->SetValue(xLightsParent->GetUniqueTimingName(outputName));
            }
        }
    } else {
        TimingName->SetValue(xLightsParent->GetUniqueTimingName(p->getName()));
    }

    PluginBase::ParameterList params = p->getParameterDescriptors();
    std::vector<std::function<float()>> values;
    PreferencesLayout layout(_form);
    layout.AddText(wxString::FromUTF8(p->getDescription()));
    TimingDialogLayout::AddGrowingRow(layout, _("Track name"), TimingName);
    if (params.size() > 1) {
        layout.AddHeading(_("Settings"));
    }
    for (size_t x = 0; x < params.size(); x++) {
        wxString tip = wxString::FromUTF8(params[x].description.c_str());
        wxString unit = wxString::FromUTF8(params[x].unit.c_str());

        float value = p->getParameter(params[x].identifier);
        wxString labelText = wxString::FromUTF8(params[x].name.c_str());
        if (!unit.IsEmpty()) {
            labelText += wxT(" (") + unit + wxT(")");
        }

        if (params[x].isQuantized &&
            params[x].valueNames.empty() &&
            params[x].quantizeStep == 1.0 &&
            params[x].minValue == 0.0 &&
            params[x].maxValue == 1.0)
        {
            wxCheckBox *cb = new wxCheckBox(_form, wxID_ANY, wxControl::EscapeMnemonics(labelText));
            cb->SetValue(value > 0.5);
            cb->SetToolTip(tip);
            layout.AddCheckBox(cb);
            values.push_back([cb] { return cb->GetValue() ? 1.0f : 0.0f; });
        }
        else if (params[x].isQuantized &&
                 params[x].quantizeStep == 1.0 &&
                 !params[x].valueNames.empty())
        {

            wxChoice *choice = new wxChoice(_form, wxID_ANY);

            for (size_t i = 0, cnt = params[x].valueNames.size(); i < cnt; i++)
            {
                wxString choicetxt = wxString::FromUTF8(params[x].valueNames[i].c_str());
                choice->Append(choicetxt);
                if (size_t(value - params[x].minValue + 0.5) == i) {
                    choice->SetSelection(i);
                }
            }
            choice->SetToolTip(tip);
            layout.AddRow(wxControl::EscapeMnemonics(labelText), choice);
            const float minValue = params[x].minValue;
            values.push_back([choice, minValue] { return minValue + std::max(0, choice->GetSelection()); });
        }
        else
        {
            wxWindow* row;
            values.push_back(CreateNumberControl(_form, params[x], value, row));
            TimingDialogLayout::AddGrowingRow(layout, wxControl::EscapeMnemonics(labelText), row);
        }

    }
    layout.Finish();
    FitToScreen();
    Bind(wxEVT_UPDATE_UI, [this](wxUpdateUIEvent& event) { event.Enable(!TimingName->IsEmpty()); }, wxID_OK);
    TimingName->SetFocus();

    VAMPCONVERT convert = VAMPCONVERT::USELABEL;
    if (name == "Polyphonic Transcription") {
        convert = VAMPCONVERT::USEFIRSTVALUEASMIDINOTE;
    }

    int res = ShowModal();
    if (res == wxID_OK) {
        while (xml_file->TimingAlreadyExists(TimingName->GetValue().ToStdString(), xLightsParent)) {
            DisplayError("Timing track " + TimingName->GetValue() + " already exists", this);
            res = ShowModal();
            if (res != wxID_OK) {
                return "";
            }
        }

        std::vector<int> starts;
        std::vector<int> ends;
        std::vector<std::string> labels;

        size_t step = p->getPreferredStepSize();
        size_t block = p->getPreferredBlockSize();
        if (block == 0) {
            if (step != 0) {
                block = step;
            }  else {
                block = 1024;
            }
        }
        if (step == 0) {
            step = block;
        }
        float *pdata[2];
        std::string error;
		media->SetStepBlock(step, block);

        for (size_t x = 0; x < params.size(); x++) {
            p->setParameter(params[x].identifier, values[x]());
        }
        int channels = media->GetChannels();
        if ((size_t)channels > p->getMaxChannelCount()) {
            channels = 1;
        }
        p->initialise(channels, step, block);
        pdata[0] =media->GetFilteredLeftDataPtr(0);
        pdata[1] = media->GetFilteredRightDataPtr(0);
        
        wxProgressDialog progress("Processing Audio", "");
        long totalLen = media->GetTrackSize();
        long len = media->GetTrackSize();
		int percent = 0;
        long start = 0;
        while (len) {
            //int request = block;
            //if (request > len) request = len;

			pdata[0] = media->GetFilteredLeftDataPtr(start);
			pdata[1] = media->GetFilteredRightDataPtr(start);

            Vamp::RealTime timestamp = Vamp::RealTime::frame2RealTime(start, media->GetRate());
            Vamp::Plugin::FeatureSet features = p->process(pdata, timestamp);
            processFeatures(features[output], starts, ends, labels, convert);

            if (len > (long)step) {
                len -= step;
            } else {
                len = 0;
            }
            start += step;
            
            int newp = (int)((start * 100) / totalLen);
            if (newp != percent) {
                percent = newp;
                progress.Update(percent);
            }
        }
        Vamp::Plugin::FeatureSet features = p->getRemainingFeatures();
        processFeatures(features[output], starts, ends, labels, convert);
        progress.Update(100);

        xml_file->AddNewTimingSection(TimingName->GetValue().ToStdString(), xLightsParent, starts, ends, labels);
        return TimingName->GetValue();
    }
    return "";
}

