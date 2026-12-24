#include "ModelRemap.h"

#include <algorithm>

#include <wx/button.h>
#include <wx/display.h>
#include <wx/filedlg.h>
#include <wx/filename.h>
#include <wx/filepicker.h>
#include <wx/intl.h>
#include <wx/msgdlg.h>
#include <wx/panel.h>
#include <wx/sizer.h>
#include <wx/textctrl.h>

#include "preferences/PreferencesLayout.h"
#include "utils/ExternalHooks.h"

ModelRemap::ModelRemap(wxWindow* parent) :
    wxDialog(parent, wxID_ANY, _("Remap Custom Model"), wxDefaultPosition, wxDefaultSize, wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER) {
    auto* page = new wxPanel(this);
    auto newPicker = [page]() {
        return new wxFilePickerCtrl(page, wxID_ANY, wxEmptyString, _("Select a file"), "*.xmodel", wxDefaultPosition, wxDefaultSize, wxFLP_FILE_MUST_EXIST | wxFLP_OPEN | wxFLP_USE_TEXTCTRL);
    };
    FilePickerCtrl_Original = newPicker();
    FilePickerCtrl_NewWiring = newPicker();
    TextCtrl_Messages = new wxTextCtrl(page, wxID_ANY, wxEmptyString, wxDefaultPosition, wxDefaultSize, wxTE_MULTILINE | wxTE_READONLY);
    TextCtrl_Messages->SetMinSize(FromDIP(wxSize(-1, 120)));

    PreferencesLayout layout(page);
    layout.AddText(_("Creates a new xmodel file with the wiring of one custom model and the faces, states and submodels of another. "
                     "Both models must have the same size and pixel positions."));
    layout.AddRow(_("Faces, states and submodels from"), FilePickerCtrl_Original);
    layout.AddRow(_("Wiring from"), FilePickerCtrl_NewWiring);
    layout.AddText(_("Faces, states and submodels in the wiring file are not kept."));
    layout.AddWide(TextCtrl_Messages, true);
    layout.Finish();

    Button_Generate = new wxButton(this, wxID_ANY, _("Generate"));
    auto* buttons = new wxStdDialogButtonSizer();
    buttons->SetAffirmativeButton(Button_Generate);
    buttons->SetCancelButton(new wxButton(this, wxID_CANCEL));
    buttons->Realize();
    Button_Generate->SetDefault();

    auto* sizer = new wxBoxSizer(wxVERTICAL);
    sizer->Add(page, 1, wxEXPAND);
    sizer->Add(buttons, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, FromDIP(8));
    SetSizerAndFit(sizer);
    wxSize s = FromDIP(wxSize(700, 480));
    s.DecTo(wxDisplay(this).GetClientArea().GetSize());
    SetSize(s);
    CentreOnParent();

    FilePickerCtrl_Original->Bind(wxEVT_FILEPICKER_CHANGED, [this](wxFileDirPickerEvent&) { ValidateWindow(); });
    FilePickerCtrl_NewWiring->Bind(wxEVT_FILEPICKER_CHANGED, [this](wxFileDirPickerEvent&) { ValidateWindow(); });
    Button_Generate->Bind(wxEVT_BUTTON, &ModelRemap::OnButton_GenerateClick, this);
    ValidateWindow();
}

void ModelRemap::OnButton_GenerateClick(wxCommandEvent& event) {
    newWiringProperties.Remap(originalProperties);
    if (newWiringProperties.Save(this)) {
        EndDialog(wxCLOSE);
    }
}

void ModelRemap::ValidateWindow() {
    std::string message;
    originalProperties.Load(FilePickerCtrl_Original->GetFileName().GetFullPath());
    newWiringProperties.Load(FilePickerCtrl_NewWiring->GetFileName().GetFullPath());

    if (!originalProperties.IsOk() && !newWiringProperties.IsOk()) {
        message = "Choose the two xmodel files.";
    } else if (!originalProperties.IsOk()) {
        message = newWiringProperties.Message();
        message += "\n\nChoose a valid file for the faces, states and submodels.";
    } else if (!newWiringProperties.IsOk()) {
        message = originalProperties.Message();
        message += "\n\nChoose a valid file for the wiring.";
    } else {
        newWiringProperties.Compare(originalProperties);
        message = originalProperties.Message() + "\n\n" + newWiringProperties.Message();
        if (!originalProperties.ContainsFSSM()) {
            message += "\n\nThe first model has no faces, states or submodels to copy.";
        }
    }

    TextCtrl_Messages->SetValue(message);

    Button_Generate->Enable(originalProperties.IsOk() && newWiringProperties.IsOk());
}

void RemapModelProperties::RemapNodes(pugi::xml_node n, const std::string& attr, const std::map<uint32_t, uint32_t>& mapping) {
    wxString str = n.attribute(attr).as_string();

    std::vector<uint32_t> nl;

    auto rs = wxSplit(str, ',');
    for (const auto& r : rs) {
        if (r.Contains("-")) {
            auto hl = wxSplit(r, '-');
            if (hl.size() == 2) {
                uint32_t a1 = wxAtoi(hl[0]);
                uint32_t a2 = wxAtoi(hl[1]);
                if (a1 <= a2) {
                    for (uint32_t i = a1; i <= a2; ++i) {
                        nl.push_back(i);
                    }
                } else {
                    for (uint32_t i = a1; i >= a2; --i) {
                        nl.push_back(i);
                    }
                }
            }
        } else if (r == "") {
            nl.push_back(0);
        } else {
            nl.push_back(wxAtoi(r));
        }
    }

    std::vector<uint32_t> nnl;
    for (const auto it : nl) {
        if (mapping.find(it) == mapping.end()) {
            // didnt find value, check if a placeholder
            if (it == 0) {
                nnl.push_back(0);
            }
        } else {
            nnl.push_back(mapping.at(it));
        }
    }

    // now recreate the string
    std::string stro;
    uint32_t runstart = 0;
    uint32_t rundir = 0;
    uint32_t runlast = 0xFFFFFFFF;
    uint32_t runlen = 0;

    for (const auto it : nnl) {
        if (it == 0) {
            if (runlast == 0xFFFFFFFF) {
                stro += ",";
            } else {
                if (runlen != 0) {
                    if (runlen == 1) {
                        stro += std::to_string(runstart) + ",";
                    } else {
                        // need to close off the run
                        if (rundir == 1) {
                            // run up
                            stro += std::to_string(runstart) + "-" + std::to_string(runstart + (runlen - 1)) + ",";
                        } else if (rundir == 2) {
                            stro += std::to_string(runstart) + "-" + std::to_string(runstart - (runlen - 1)) + ",";
                        }
                    }
                    runstart = it;
                    runlast = it;
                    runlen = 0;
                    rundir = 0;
                }
            }
        } else {
            // we could be in a run
            bool runbroke = false;
            if (rundir == 0) {
                if (runstart == 0) {
                    runstart = it;
                    runlast = it;
                    runlen = 1;
                } else {
                    if (it == runlast + 1) {
                        rundir = 1;
                        runlast = it;
                        ++runlen;
                    } else if (it == runlast - 1) {
                        rundir = 2;
                        runlast = it;
                        ++runlen;
                    } else {
                        runbroke = true;
                    }
                }
            } else if (rundir == 1) {
                if (it == runlast + 1) {
                    runlast = it;
                    ++runlen;
                } else {
                    runbroke = true;
                }
            } else if (rundir == 2) {
                if (it == runlast - 1) {
                    runlast = it;
                    ++runlen;
                } else {
                    runbroke = true;
                }
            }
            if (runbroke) {
                if (runlen == 1) {
                    stro += std::to_string(runstart) + ",";
                } else {
                    // need to close off the run
                    if (rundir == 1) {
                        // run up
                        stro += std::to_string(runstart) + "-" + std::to_string(runstart + (runlen - 1)) + ",";
                    } else if (rundir == 2) {
                        stro += std::to_string(runstart) + "-" + std::to_string(runstart - (runlen - 1)) + ",";
                    }
                }

                runstart = it;
                runlast = it;
                runlen = 1;
                rundir = 0;
            }
        }
    }

    if (runlen != 0) {
        if (runlen == 1) {
            stro += std::to_string(runstart);
        } else {
            // need to close off the run
            if (rundir == 1) {
                // run up
                stro += std::to_string(runstart) + "-" + std::to_string(runstart + (runlen - 1));
            } else if (rundir == 2) {
                stro += std::to_string(runstart) + "-" + std::to_string(runstart - (runlen - 1));
            }
        }
    }

    n.remove_attribute(attr);
    n.append_attribute(attr) = stro;
}

void RemapModelProperties::ParseData(const std::string& data) {
    _data.clear();

    auto layers = wxSplit(data, '|');
    for (const auto& l : layers) {
        auto rows = wxSplit(l, ';');
        for (const auto& r : rows) {
            auto cells = wxSplit(r, ',');
            for (const auto& c : cells) {
                if (c == "") {
                    _data.push_back(0);
                } else {
                    _data.push_back(wxAtoi(c));
                }
            }
        }
    }
}

void RemapModelProperties::ParseCompressedData(const std::string& data) {
    _data.assign((size_t)_w * _h * _d, 0);

    // format: node,row,col[,layer];...  (only non-empty cells are stored)
    auto nodeStrings = wxSplit(data, ';');
    for (const auto& n : nodeStrings) {
        auto parts = wxSplit(n, ',');
        if (parts.size() >= 3) {
            uint32_t node = wxAtoi(parts[0]);
            uint32_t row = wxAtoi(parts[1]);
            uint32_t col = wxAtoi(parts[2]);
            uint32_t layer = (parts.size() >= 4) ? wxAtoi(parts[3]) : 0;
            if (row < _h && col < _w && layer < _d) {
                _data[layer * _h * _w + row * _w + col] = node;
            }
        }
    }
}

void RemapModelProperties::Load(const std::string& filename) {
    _ok = false;
    _faces = 0;
    _states = 0;
    _submodels = 0;
    _w = 0;
    _h = 0;
    _d = 0;
    _filename = filename;
    _message = "";
    _modelNode = pugi::xml_node();
    if (wxFile::Exists(filename)) {
        _xmodel.load_file(filename.c_str());
        pugi::xml_node root = _xmodel.document_element();
        if (root) {
            _message = filename;

            // Resolve the actual model node — two supported file shapes:
            //   Old: <custommodel .../>  (root is the model)
            //   New: <models type="exported"><model DisplayAs="Custom" .../>
            pugi::xml_node modelNode;
            if (std::string_view(root.name()) == "custommodel") {
                modelNode = root;
            } else if (std::string_view(root.name()) == "models") {
                for (pugi::xml_node child = root.first_child(); child; child = child.next_sibling()) {
                    if (std::string_view(child.name()) == "model" &&
                        std::string_view(child.attribute("DisplayAs").as_string()) == "Custom") {
                        modelNode = child;
                        break;
                    }
                }
                if (!modelNode) {
                    _message += "\nNo Custom model found in file.";
                }
            } else {
                _message += std::string("\nModel is not a custom model: ") + root.name();
            }

            if (modelNode) {
                _modelNode = modelNode;
                // extract model properties
                // dimensions
                _w = !modelNode.attribute("CustomWidth").empty() ? modelNode.attribute("CustomWidth").as_int(0) : modelNode.attribute("parm1").as_int(0);
                _h = !modelNode.attribute("CustomHeight").empty() ? modelNode.attribute("CustomHeight").as_int(0) : modelNode.attribute("parm2").as_int(0);
                _d = modelNode.attribute("Depth").as_int(1);

                _message += "\nSize: " + std::to_string(_w) + " x " + std::to_string(_h) + " x " + std::to_string(_d);

                if (_w == 0 || _h == 0 || _d == 0) {
                    _message += "\nThe size is not valid.";
                } else {
                    // number of pixels — support both old (CustomModel) and new (CustomModelCompressed) formats
                    std::string compressedData = modelNode.attribute("CustomModelCompressed").as_string();
                    if (!compressedData.empty()) {
                        ParseCompressedData(compressedData);
                    } else {
                        ParseData(modelNode.attribute("CustomModel").as_string());
                    }

                    uint32_t cnt = 0;
                    for (const auto& it : _data) {
                        if (it != 0) {
                            cnt++;
                        }
                    }

                    if (cnt == 0) {
                        _message += "\nNo pixels.";
                    } else {
                        _message += "\nPixels: " + std::to_string(cnt);
                        _ok = true;

                        for (pugi::xml_node n = modelNode.first_child(); n; n = n.next_sibling()) {
                            std::string_view nname = n.name();
                            if (nname == "faceInfo")
                                _faces++;
                            else if (nname == "subModel")
                                _submodels++;
                            else if (nname == "stateInfo")
                                _states++;
                        }
                        _message += "\nFaces: " + std::to_string(_faces) + ", states: " + std::to_string(_states) + ", submodels: " + std::to_string(_submodels);
                    }
                }
            }
        }
    }
}

void RemapModelProperties::Compare(RemapModelProperties& original) {
    // compare dimensions
    if (_w != original.GetWidth() || _h != original.GetHeight() || _d != original.GetDepth()) {
        _ok = false;
        _message += "\n\nThe models do not have the same size.";
    } else {
        uint32_t remapped = 0;

        // compare pixels are all in the same place
        auto it1 = _data.begin();
        auto it2 = original.GetData().begin();

        while (it1 != _data.end() && it2 != original.GetData().end()) {
            if ((*it1 == 0 && *it2 != 0) || (*it1 != 0 && *it2 == 0)) {
                _message += "\n\nThe pixels are not in the same places. The first difference is at pixel " + std::to_string(std::max(*it1, *it2)) + (*it1 == 0 ? " of the first model." : " of the second model.");
                _ok = false;
                return;
            }

            if (*it1 != *it2)
                ++remapped;

            ++it1;
            ++it2;
        }
        if (remapped == 0) {
            _message += "\n\nNo pixels are different between the models. Did you choose the correct model files?";
            _ok = false;
        } else {
            _message += "\n\nPixels to remap: " + std::to_string(remapped);
        }
    }
}

void RemapModelProperties::Remap(RemapModelProperties& original) {
    // remove existing faces, states and submodels

    pugi::xml_node root = _modelNode;
    std::vector<pugi::xml_node> toremove;
    for (pugi::xml_node n = root.first_child(); n; n = n.next_sibling()) {
        std::string_view nname = n.name();
        if (nname == "faceInfo" || nname == "subModel" || nname == "stateInfo") {
            toremove.push_back(n);
        }
    }
    for (const auto& it : toremove) {
        root.remove_child(it);
    }

    std::map<uint32_t, uint32_t> mapping;
    auto it1 = _data.begin();
    auto it2 = original.GetData().begin();

    while (it1 != _data.end() && it2 != original.GetData().end()) {
        if (*it1 != 0 && *it2 != 0) {
            mapping[*it2] = *it1;
        }

        ++it1;
        ++it2;
    }

    pugi::xml_node origXml = original.GetXml();
    for (pugi::xml_node n = origXml.first_child(); n; n = n.next_sibling()) {
        std::string_view nname = n.name();
        if (nname == "faceInfo") {
            pugi::xml_node nn = root.append_copy(n);

            static const std::vector<std::string> faceAttrs = {
                "Eyes-Closed", "Eyes-Closed2", "Eyes-Closed3",
                "Eyes-Open", "Eyes-Open2", "Eyes-Open3",
                "FaceOutline", "FaceOutline2",
                "Mouth-AI", "Mouth-E", "Mouth-FV", "Mouth-L", "Mouth-MBP",
                "Mouth-O", "Mouth-U", "Mouth-WQ", "Mouth-etc", "Mouth-rest",
                "Mouth-AI2", "Mouth-E2", "Mouth-FV2", "Mouth-L2", "Mouth-MBP2",
                "Mouth-O2", "Mouth-U2", "Mouth-WQ2", "Mouth-etc2", "Mouth-rest2"
            };
            for (const auto& fa : faceAttrs) {
                if (!nn.attribute(fa.c_str()).empty()) {
                    RemapNodes(nn, fa, mapping);
                }
            }
        } else if (nname == "stateInfo") {
            pugi::xml_node nn = root.append_copy(n);

            // Collect names first — RemapNodes removes+reappends the attribute, which
            // would cause a by-handle iterator to visit the reappended copy a second time.
            std::vector<std::string> toRemap;
            for (pugi::xml_attribute attr = nn.first_attribute(); attr; attr = attr.next_attribute()) {
                std::string attrName = attr.name();
                if (attrName.size() >= 2 && attrName[0] == 's') {
                    bool allDigits = true;
                    for (size_t k = 1; k < attrName.size(); ++k) {
                        if (!std::isdigit((unsigned char)attrName[k])) {
                            allDigits = false;
                            break;
                        }
                    }
                    if (allDigits)
                        toRemap.push_back(attrName);
                }
            }
            for (const auto& attrName : toRemap) {
                RemapNodes(nn, attrName, mapping);
            }
        } else if (nname == "subModel") {
            pugi::xml_node nn = root.append_copy(n);

            for (uint32_t i = 0; i < 1000; ++i) {
                auto attr = "line" + std::to_string(i);
                if (!nn.attribute(attr).empty()) {
                    RemapNodes(nn, attr, mapping);
                }
            }
        }
    }
}

bool RemapModelProperties::Save(wxWindow* parent) {
    wxFileName fn(_filename);
    wxString newfn = fn.GetPath() + "/" + fn.GetName() + "_REMAP." + fn.GetExt();

    // The sandbox only grants the picked file, not its folder, so writing beside it can fail;
    // the Save dialog grants write access to the location the user chooses.
    if (!_xmodel.save_file(newfn.utf8_str().data())) {
        wxString chosen = wxFileSelector(_("Save remapped xModel"), fn.GetPath(), wxFileName(newfn).GetFullName(), "xmodel",
                                         _("xModel files (*.xmodel)|*.xmodel"), wxFD_SAVE | wxFD_OVERWRITE_PROMPT, parent);
        if (chosen.IsEmpty()) {
            return false;
        }
        newfn = chosen;
        ObtainAccessToURL(newfn.ToStdString(), true);
        if (!_xmodel.save_file(newfn.utf8_str().data())) {
            wxMessageBox(wxString::Format(_("Couldn't write %s."), newfn), _("xModel not saved"), wxOK | wxICON_ERROR, parent);
            return false;
        }
    }

    wxMessageBox(wxString::Format(_("xModel file %s created."), newfn), _("xModel file saved"), wxOK, parent);
    return true;
}
