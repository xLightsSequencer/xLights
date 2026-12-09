/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "ImportConvertDmxMovingHeadDialog.h"

#include <wx/button.h>
#include <wx/filedlg.h>
#include <wx/filename.h>
#include <wx/grid.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>

#include <algorithm>
#include <filesystem>
#include <map>
#include <string_view>

#include "xLightsMain.h"
#include "models/Model.h"
#include "models/DMX/DmxMovingHeadComm.h"
#include "effects/DMXEffect.h"
#include "effects/MovingHeadEffect.h"
#include "import_export/AutoMapper.h"
#include "import_export/DmxMovingHeadConverter.h"
#include "render/Effect.h"
#include "render/EffectLayer.h"
#include "render/Element.h"
#include "render/SequenceEditCapture.h"
#include "render/SequenceElements.h"
#include "render/SequenceFile.h"
#include "render/SequencePackage.h"
#include "utils/string_utils.h"
#include "XmlSerializer/XmlNodeKeys.h"

ImportConvertDmxMovingHeadDialog::ImportConvertDmxMovingHeadDialog(wxWindow* parent, xLightsFrame* xlights)
    : _xlights(xlights)
{
    Create(parent, wxID_ANY, "Import/Convert DMX Moving Head Effects", wxDefaultPosition, wxSize(780, 560), wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER);

    auto* topSizer = new wxBoxSizer(wxVERTICAL);

    auto* fileSizer = new wxBoxSizer(wxHORIZONTAL);
    auto* chooseButton = new wxButton(this, wxID_ANY, "Choose Donor Sequence...");
    fileSizer->Add(chooseButton, 0, wxALL, 5);
    _pathLabel = new wxStaticText(this, wxID_ANY, "No donor sequence selected.");
    fileSizer->Add(_pathLabel, 1, wxALL | wxALIGN_CENTER_VERTICAL, 5);
    topSizer->Add(fileSizer, 0, wxEXPAND);

    topSizer->Add(new wxStaticText(this, wxID_ANY,
                                    "Pick a vendor sequence (.xsq/.xsqz/.zip) that has old-style DMX effects on its "
                                    "moving-head models. Map each donor model to one of your own below, then Convert."),
                  0, wxLEFT | wxRIGHT | wxTOP, 5);

    _grid = new wxGrid(this, wxID_ANY);
    _grid->CreateGrid(0, 3);
    _grid->SetColLabelValue(0, "Donor Model");
    _grid->SetColLabelValue(1, "DMX Effects");
    _grid->SetColLabelValue(2, "Convert To");
    _grid->SetColSize(0, 220);
    _grid->SetColSize(1, 90);
    _grid->SetColSize(2, 280);
    _grid->SetRowLabelSize(0);
    topSizer->Add(_grid, 1, wxEXPAND | wxALL, 5);

    auto* buttonSizer = new wxBoxSizer(wxHORIZONTAL);
    _convertButton = new wxButton(this, wxID_ANY, "Convert");
    _convertButton->Disable();
    buttonSizer->Add(_convertButton, 0, wxALL, 5);
    buttonSizer->AddStretchSpacer(1);
    auto* closeButton = new wxButton(this, wxID_CANCEL, "Close");
    buttonSizer->Add(closeButton, 0, wxALL, 5);
    topSizer->Add(buttonSizer, 0, wxEXPAND);

    _log = new wxTextCtrl(this, wxID_ANY, wxEmptyString, wxDefaultPosition, wxSize(-1, 140), wxTE_MULTILINE | wxTE_READONLY);
    topSizer->Add(_log, 0, wxEXPAND | wxALL, 5);

    SetSizer(topSizer);
    Layout();

    chooseButton->Bind(wxEVT_BUTTON, &ImportConvertDmxMovingHeadDialog::OnChooseFile, this);
    _convertButton->Bind(wxEVT_BUTTON, &ImportConvertDmxMovingHeadDialog::OnConvert, this);
}

ImportConvertDmxMovingHeadDialog::~ImportConvertDmxMovingHeadDialog()
{
}

void ImportConvertDmxMovingHeadDialog::OnChooseFile(wxCommandEvent& event)
{
    wxFileDialog dlg(this, "Choose Donor Sequence", wxEmptyString, wxEmptyString,
                      "xLights Sequence Package (*.zip;*.xsqz)|*.zip;*.xsqz|xLights Sequence (*.xsq)|*.xsq|All files (*.*)|*.*",
                      wxFD_OPEN | wxFD_FILE_MUST_EXIST);
    if (dlg.ShowModal() != wxID_OK) {
        return;
    }
    LoadDonor(dlg.GetPath());
}

void ImportConvertDmxMovingHeadDialog::LoadDonor(const wxString& path)
{
    _donorModels.clear();
    _donorSequence.reset();
    _log->Clear();
    _convertButton->Disable();
    if (_grid->GetNumberRows() > 0) {
        _grid->DeleteRows(0, _grid->GetNumberRows());
    }

    std::string const showDir = _xlights->GetShowDirectory();
    SequencePackage xsqPkg(std::filesystem::path(path.ToStdString()), showDir, _xlights->GetSeqXmlFileName().ToStdString(), &_xlights->AllModels);

    if (xsqPkg.IsPkg()) {
        xsqPkg.Extract();
    } else {
        xsqPkg.FindRGBEffectsFile();
    }
    if (!xsqPkg.IsValid() && xsqPkg.IsPkg()) {
        _pathLabel->SetLabel(path);
        LogLine("The selected file doesn't appear to be a valid xLights Sequence Package.");
        return;
    }
    if (!xsqPkg.HasRGBEffects()) {
        // The walk-up in FindRGBEffectsFile() didn't find it (donor nested deeper,
        // or the layout file lives somewhere else entirely) - let the user point
        // straight at it rather than failing outright.
        LogLine("The donor sequence has no layout data (xlights_rgbeffects.xml) nearby. "
                "Please locate it.");
        wxString startDir = wxFileName(xsqPkg.IsPkg() ? wxString(xsqPkg.GetXsqFile().string()) : path).GetPath();
        wxFileDialog pickDlg(this, "Locate the donor show's xlights_rgbeffects.xml", startDir, "xlights_rgbeffects.xml",
                              "xlights_rgbeffects.xml|xlights_rgbeffects.xml|XML files (*.xml)|*.xml",
                              wxFD_OPEN | wxFD_FILE_MUST_EXIST);
        bool loaded = false;
        wxString chosenPath;
        if (pickDlg.ShowModal() == wxID_OK) {
            chosenPath = pickDlg.GetPath();
            loaded = xsqPkg.LoadRGBEffectsFile(std::filesystem::path(chosenPath.ToStdString()));
        }
        if (!loaded) {
            _pathLabel->SetLabel(path);
            LogLine("No layout data was selected - can't determine the donor's moving-head models' "
                    "channel layout.");
            return;
        }
        LogLine("Using layout data from: " + chosenPath);
    }

    SequenceFile xlf(xsqPkg.GetXsqFile().string());
    auto importDoc = xlf.Open(showDir, true, xsqPkg.GetXsqFile().string());
    if (!importDoc) {
        _pathLabel->SetLabel(path);
        LogLine("The donor sequence could not be opened.");
        return;
    }

    _donorSequence = std::make_unique<SequenceElements>(_xlights);
    _donorSequence->SetFrequency(_xlights->GetSequenceElements().GetFrequency());
    _donorSequence->SetViewsManager(_xlights->GetViewsManager());
    _donorSequence->LoadSequencerFile(xlf, *importDoc, showDir, true);
    xlf.AdjustEffectSettingsForVersion(*_donorSequence, _xlights);

    std::map<std::string, pugi::xml_node> modelNodes;
    pugi::xml_node modelsNode;
    for (pugi::xml_node node = xsqPkg.GetRgbEffectsFile().document_element().first_child(); node; node = node.next_sibling()) {
        if (std::string_view(node.name()) == XmlNodeKeys::ModelsNodeName) {
            modelsNode = node;
            break;
        }
    }
    if (modelsNode) {
        for (pugi::xml_node node = modelsNode.first_child(); node; node = node.next_sibling()) {
            modelNodes[node.attribute(XmlNodeKeys::NameAttribute).as_string()] = node;
        }
    }

    for (size_t e = 0; e < _donorSequence->GetElementCount(); ++e) {
        Element* el = _donorSequence->GetElement(e);
        if (el->GetType() != ElementType::ELEMENT_TYPE_MODEL) continue;

        auto it = modelNodes.find(el->GetName());
        if (it == modelNodes.end()) continue;

        // Owned standalone - CreateModel() only deserialises, it doesn't register
        // the donor model into the live AllModels (which is only used here as
        // deserialisation context, e.g. to resolve model-group members).
        std::unique_ptr<Model> donorModel(_xlights->AllModels.CreateModel(it->second));
        auto* mh = dynamic_cast<DmxMovingHeadComm*>(donorModel.get());
        if (mh == nullptr) continue;

        std::vector<DonorOccurrence> occurrences;
        for (size_t l = 0; l < el->GetEffectLayerCount(); ++l) {
            EffectLayer* layer = el->GetEffectLayer((int)l);
            for (Effect* eff : layer->GetEffects()) {
                if (eff->GetEffectName() != "DMX") continue;
                DonorOccurrence occ;
                occ.startMS = eff->GetStartTimeMS();
                occ.endMS = eff->GetEndTimeMS();
                occ.result = DmxMovingHeadConverter::ConvertDmxEffectToMovingHead(eff, mh);
                occurrences.push_back(std::move(occ));
            }
        }
        if (occurrences.empty()) continue;

        DonorModelInfo info;
        info.name = el->GetName();
        info.model = std::move(donorModel);
        info.occurrences = std::move(occurrences);
        _donorModels.push_back(std::move(info));
    }

    // Vendor-conversion-tool fallback: a head with no effects of its own, driven
    // instead by small per-ability "control" models aliased into its channel block.
    FindProxyChannelDonorModels(modelNodes);

    _pathLabel->SetLabel(path);
    if (_donorModels.empty()) {
        LogLine("No DMX effects were found on any moving-head model in the donor sequence.");
        return;
    }

    PopulateGrid();
    _convertButton->Enable();
}

void ImportConvertDmxMovingHeadDialog::FindProxyChannelDonorModels(const std::map<std::string, pugi::xml_node>& modelNodes)
{
    // headName -> its per-ability channel tracks, gathered from every control
    // model whose StringN wiring aliases into that head's channel block.
    std::map<std::string, std::vector<DmxProxyChannelTrack>> headTracks;

    for (auto const& [proxyName, proxyNode] : modelNodes) {
        Element* proxyEl = _donorSequence->GetElement(proxyName);
        auto* proxyMe = (proxyEl != nullptr) ? dynamic_cast<ModelElement*>(proxyEl) : nullptr;
        if (proxyMe == nullptr || proxyMe->GetStrandCount() == 0) continue;
        StrandElement* strand = proxyMe->GetStrand(0);
        if (strand == nullptr) continue;

        for (pugi::xml_attribute attr = proxyNode.first_attribute(); attr; attr = attr.next_attribute()) {
            std::string const attrName = attr.name();
            if (!StartsWith(attrName, "String")) continue;
            std::string const indexStr = attrName.substr(6);
            if (indexStr.empty()) continue;
            int const stringIndex = wxAtoi(indexStr); // 1-based
            if (stringIndex <= 0) continue;

            auto alias = DmxMovingHeadConverter::ParseChannelAlias(attr.as_string());
            if (!alias) continue;
            auto const& [headName, channel] = *alias;
            if (headName == proxyName) continue; // self-reference, not a head alias

            NodeLayer* nl = strand->GetNodeLayer(stringIndex - 1);
            if (nl == nullptr || nl->GetEffectCount() == 0) continue;

            headTracks[headName].push_back({channel, nl});
        }
    }

    for (auto& [headName, tracks] : headTracks) {
        // Already covered by the plain single-model scan above.
        bool alreadyCovered = std::any_of(_donorModels.begin(), _donorModels.end(),
                                           [&](DonorModelInfo const& i) { return i.name == headName; });
        if (alreadyCovered) continue;

        auto it = modelNodes.find(headName);
        if (it == modelNodes.end()) continue;

        std::unique_ptr<Model> donorModel(_xlights->AllModels.CreateModel(it->second));
        auto* mh = dynamic_cast<DmxMovingHeadComm*>(donorModel.get());
        if (mh == nullptr) continue;

        auto windows = DmxMovingHeadConverter::ConvertProxyChannelsToMovingHead(tracks, mh);
        if (windows.empty()) continue;

        std::vector<DonorOccurrence> occurrences;
        occurrences.reserve(windows.size());
        for (auto& w : windows) {
            DonorOccurrence occ;
            occ.startMS = w.startMS;
            occ.endMS = w.endMS;
            occ.result = std::move(w.result);
            occurrences.push_back(std::move(occ));
        }

        DonorModelInfo info;
        info.name = headName;
        info.model = std::move(donorModel);
        info.occurrences = std::move(occurrences);
        _donorModels.push_back(std::move(info));
    }
}

void ImportConvertDmxMovingHeadDialog::PopulateGrid()
{
    _destChoices.clear();
    _destChoices.emplace_back("(skip)");
    for (auto const& [name, model] : _xlights->AllModels) {
        if (dynamic_cast<DmxMovingHeadComm*>(model) != nullptr) {
            _destChoices.push_back(name);
        }
    }

    wxArrayString choices;
    for (auto const& c : _destChoices) choices.Add(c);

    _grid->AppendRows((int)_donorModels.size());
    for (size_t r = 0; r < _donorModels.size(); ++r) {
        auto const& info = _donorModels[r];
        int const row = (int)r;
        _grid->SetCellValue(row, 0, info.name);
        _grid->SetReadOnly(row, 0, true);
        _grid->SetCellValue(row, 1, wxString::Format("%d", (int)info.occurrences.size()));
        _grid->SetReadOnly(row, 1, true);
        _grid->SetCellEditor(row, 2, new wxGridCellChoiceEditor(choices));

        // Auto-pair by name: a plain match first, then a punctuation-tolerant one.
        std::string best = "(skip)";
        for (auto const& destName : _destChoices) {
            if (destName == "(skip)") continue;
            Model* destModel = _xlights->AllModels[destName];
            if (destModel != nullptr && AutoMapper::MatchNorm(destName, info.name, "", "", destModel->GetAliases())) {
                best = destName;
                break;
            }
        }
        if (best == "(skip)") {
            for (auto const& destName : _destChoices) {
                if (destName == "(skip)") continue;
                Model* destModel = _xlights->AllModels[destName];
                if (destModel != nullptr && AutoMapper::MatchAggressive(destName, info.name, "", "", destModel->GetAliases())) {
                    best = destName;
                    break;
                }
            }
        }
        _grid->SetCellValue(row, 2, best);
    }
    _grid->ForceRefresh();
}

void ImportConvertDmxMovingHeadDialog::OnConvert(wxCommandEvent& event)
{
    SequenceElements& liveSeq = _xlights->GetSequenceElements();
    SequenceEditCapture capture(liveSeq, "Import/Convert DMX Moving Head Effects");

    int convertedCount = 0;
    int skippedCount = 0;

    for (size_t r = 0; r < _donorModels.size(); ++r) {
        auto const& info = _donorModels[r];
        std::string const destName = _grid->GetCellValue((int)r, 2).ToStdString();
        if (destName.empty() || destName == "(skip)") {
            continue;
        }

        Model* destModel = _xlights->AllModels[destName];
        auto* destMh = destModel != nullptr ? dynamic_cast<DmxMovingHeadComm*>(destModel) : nullptr;
        if (destMh == nullptr) {
            LogLine(wxString::Format("%s: destination model not found, skipped.", wxString(info.name)));
            continue;
        }

        Element* destElement = liveSeq.GetElement(destName);
        if (destElement == nullptr || destElement->GetEffectLayerCount() == 0) {
            LogLine(wxString::Format("%s -> %s: no sequencer row for the destination model, skipped.", wxString(info.name), wxString(destName)));
            continue;
        }
        EffectLayer* destLayer = destElement->GetEffectLayer(0);

        for (auto const& occ : info.occurrences) {
            auto const& result = occ.result;

            for (auto const& w : result.warnings) {
                LogLine(wxString::Format("%s [%d-%d]: %s", wxString(info.name), (int)occ.startMS, (int)occ.endMS, wxString(w)));
            }

            if (result.mhSettings.empty()) {
                ++skippedCount;
                continue;
            }

            Effect* ne = destLayer->AddEffect(0, "Moving Head", "", "", occ.startMS, occ.endMS, 0, false);
            if (ne == nullptr) {
                LogLine(wxString::Format("%s -> %s [%d-%d]: could not create the Moving Head effect (overlap?), skipped.",
                                          wxString(info.name), wxString(destName), (int)occ.startMS, (int)occ.endMS));
                ++skippedCount;
                continue;
            }
            ne->GetSettings()["E_TEXTCTRL_MH" + std::to_string(destMh->GetFixtureVal()) + "_Settings"] = result.mhSettings;
            MovingHeadEffect::RemapSingleFixtureSettings(ne->GetSettings(), destModel);
            ++convertedCount;
        }
    }

    liveSeq.IncrementChangeCount(nullptr);
    LogLine(wxString::Format("Done: %d effect(s) converted, %d skipped.", convertedCount, skippedCount));
}

void ImportConvertDmxMovingHeadDialog::LogLine(const wxString& line)
{
    _log->AppendText(line + "\n");
}
