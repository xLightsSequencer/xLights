#include "PropertyGridBuilder.h"

#include <wx/panel.h>
#include <wx/propgrid/propgrid.h>
#include <wx/propgrid/advprops.h>
#include <wx/sizer.h>

#include <functional>
#include <string>

namespace PropertyGridBuilder {

static wxPGProperty* MakeProperty(const ServiceProperty& p) {
    wxPGProperty* prop = nullptr;
    const std::string str = std::holds_alternative<std::string>(p.value) ? std::get<std::string>(p.value) : std::string();
    switch (p.kind) {
        case ServiceProperty::Kind::Category:
            return new wxPropertyCategory(p.label.empty() ? p.category : p.label);
        case ServiceProperty::Kind::Bool:
            prop = new wxBoolProperty(p.label, p.id, std::holds_alternative<bool>(p.value) && std::get<bool>(p.value));
            break;
        case ServiceProperty::Kind::Int:
            prop = new wxIntProperty(p.label, p.id, std::holds_alternative<int>(p.value) ? std::get<int>(p.value) : 0);
            break;
        case ServiceProperty::Kind::String:
        case ServiceProperty::Kind::Secret:
            prop = new wxStringProperty(p.label, p.id, str);
            break;
        case ServiceProperty::Kind::Choice: {
            wxPGChoices choices;
            for (const auto& c : p.choices) choices.Add(c);
            int sel = 0;
            for (size_t i = 0; i < p.choices.size(); ++i) {
                if (p.choices[i] == str) { sel = static_cast<int>(i); break; }
            }
            prop = new wxEnumProperty(p.label, p.id, choices, sel);
            break;
        }
    }
    if (prop && !p.help.empty()) prop->SetHelpString(p.help);
    return prop;
}

// Changing the editor or its attributes asserts on a property that is not in a grid yet.
static void SetupEditor(wxPGProperty* prop, const ServiceProperty& p) {
    if (p.kind == ServiceProperty::Kind::Bool) prop->SetEditor("CheckBox");
    if (p.kind == ServiceProperty::Kind::Secret) prop->SetAttribute(wxPG_STRING_PASSWORD, true);
}

void Append(wxPropertyGrid* page, const std::vector<ServiceProperty>& props) {
    for (const auto& p : props) {
        SetupEditor(page->Append(MakeProperty(p)), p);
    }
}

void Replace(wxPropertyGrid* page, wxPGProperty* row, const ServiceProperty& p) {
    SetupEditor(page->ReplaceProperty(row, MakeProperty(p)), p);
}

wxPanel* MakePanel(wxWindow* parent,
                   const std::vector<ServiceProperty>& props,
                   std::function<void(const wxPropertyGridEvent&)> onChanged) {
    auto* panel = new wxPanel(parent);
    auto* sizer = new wxBoxSizer(wxVERTICAL);
    auto* grid = new wxPropertyGrid(panel, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                                    wxPG_SPLITTER_AUTO_CENTER | wxPG_DEFAULT_STYLE);
    grid->SetPropertyAttributeAll(wxPG_BOOL_USE_CHECKBOX, true);
    Append(grid, props);
    sizer->Add(grid, 1, wxEXPAND | wxALL, 0);
    panel->SetSizer(sizer);
    if (onChanged) {
        grid->Bind(wxEVT_PG_CHANGED,
                   [cb = std::move(onChanged)](wxPropertyGridEvent& e) { cb(e); });
    }
    return panel;
}

void Dispatch(const wxPropertyGridEvent& event,
              const std::function<void(const std::string&, bool)>& setBool,
              const std::function<void(const std::string&, int)>& setInt,
              const std::function<void(const std::string&, const std::string&)>& setString) {
    auto* prop = event.GetProperty();
    if (!prop) return;
    std::string id = prop->GetName().ToStdString();
    const wxVariant value = event.GetPropertyValue();
    const wxString type = value.GetType();
    if (type == "bool") {
        if (setBool) setBool(id, value.GetBool());
    } else if (type == "long") {
        // wxEnumProperty selection also arrives as a long. If the editor has a
        // string value (enum choice), prefer the choice label.
        if (prop->IsKindOf(CLASSINFO(wxEnumProperty))) {
            std::string s = prop->GetValueAsString().ToStdString();
            if (setString) setString(id, s);
        } else if (setInt) {
            setInt(id, static_cast<int>(value.GetLong()));
        }
    } else if (type == "string") {
        if (setString) setString(id, value.GetString().ToStdString());
    }
}

} // namespace PropertyGridBuilder
