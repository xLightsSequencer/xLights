#include "ServicesPanel.h"

#include "xLightsMain.h"
#include "ai/chatGPT.h"
#include "ai/ServiceManager.h"
#include "ai/PropertyGridBuilder.h"
#include "ai/aiBase.h"

//(*InternalHeaders(ServicesPanel)
#include <wx/intl.h>
#include <wx/string.h>
//*)

#include <wx/app.h>

//(*IdInit(ServicesPanel)
const wxWindowID ServicesPanel::ID_PROPERYMANAGER_SERVICES = wxNewId();
const wxWindowID ServicesPanel::ID_STATICTEXT1 = wxNewId();
const wxWindowID ServicesPanel::ID_CHOICE_SERVICES = wxNewId();
const wxWindowID ServicesPanel::ID_BUTTON_TEST = wxNewId();
//*)

BEGIN_EVENT_TABLE(ServicesPanel, wxPanel)
//(*EventTable(ServicesPanel)
//*)
END_EVENT_TABLE()
/*
class EditableListCtrl : public wxListCtrl {
public:
    EditableListCtrl(ServicesPanel* p, wxWindowID id, const wxPoint& pos, const wxSize& size, long style, const wxValidator& validator, const wxString& name) :
        wxListCtrl(p, id, pos, size, style, validator, name), parent(p) {
        Bind(wxEVT_LEFT_DOWN, &EditableListCtrl::OnLeftDown, this);
        Bind(wxEVT_TEXT_ENTER, &EditableListCtrl::OnTextEnter, this);
    }

    void SetServiceManager(ServiceManager* sm) {
        m_sm = sm;
    }

private:
    wxTextCtrl* m_textCtrl = nullptr;
    int m_editingRow = -1;
    int m_editingCol = -1;
    ServicesPanel *parent;
    ServiceManager* m_sm{nullptr};

    void OnLeftDown(wxMouseEvent& event) {
        int flags;
        int row = HitTest(event.GetPosition(), flags, nullptr);

        if (row != wxNOT_FOUND) {
            // check this cell is editable
            if (EditCell(row, event.GetX())) {
                event.Skip();
            }
        } else {
            event.Skip();
        }
    }

    bool EditCell(long item, int xpos) {
        if (m_textCtrl) {
            m_textCtrl->Destroy();
        }

        std::string service = GetItemText(item, 0);
        auto* svc = m_sm->getService(service);
        for (int col = 0; col <= 3; col++) {
            wxRect rect;
            GetSubItemRect(item, col, rect);
            //if (xpos >= rect.x && xpos < (rect.x + rect.width)) {
            //    if ((col == 1 && svc.idName != "") ||
            //        (col == 2 && svc.secretName1 != "") ||
            //        (col == 3 && svc.secretName2 != "")) {
            //        m_textCtrl = new wxTextCtrl(this, wxID_ANY, GetItemText(item, col),
            //                                    wxPoint(rect.x, rect.y), wxSize(rect.width, rect.height),
            //                                    wxTE_PROCESS_ENTER);
            //        m_textCtrl->SetFocus();
            //        m_textCtrl->SetSelection(-1, -1);
            //
            //        m_editingRow = item;
            //        m_editingCol = col;
            //        return false;
            //    }
            //    return true;
            //}
        }
        return true;

    }

    void OnTextEnter(wxCommandEvent& event) {
        if (m_textCtrl) {
            SetItem(m_editingRow, m_editingCol, m_textCtrl->GetValue());
            //if (wxPreferencesEditor::ShouldApplyChangesImmediately()) {
            //    parent->TransferDataFromWindow();
            //}
            m_textCtrl->Destroy();
            m_textCtrl = nullptr;
        }
    }

    void OnKillFocus(wxFocusEvent& event) {
		if (m_textCtrl) {
			SetItem(m_editingRow, m_editingCol, m_textCtrl->GetValue());
            //if (wxPreferencesEditor::ShouldApplyChangesImmediately()) {
            //    parent->TransferDataFromWindow();
            //}
			m_textCtrl->Destroy();
			m_textCtrl = nullptr;
		}
	}
};
*/
ServicesPanel::ServicesPanel(wxWindow* parent, ServiceManager* sm, wxWindowID id, const wxPoint& pos, const wxSize& size) :
    m_serviceManager(sm) {
	//(*Initialize(ServicesPanel)
	wxBoxSizer* BoxSizer1;
	wxFlexGridSizer* FlexGridSizer1;

	Create(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxTAB_TRAVERSAL, _T("wxID_ANY"));
	FlexGridSizer1 = new wxFlexGridSizer(0, 1, 0, 0);
	FlexGridSizer1->AddGrowableCol(0);
	FlexGridSizer1->AddGrowableRow(0);
	servicesGrid = new wxPropertyGrid(this,ID_PROPERYMANAGER_SERVICES,wxDefaultPosition,wxDefaultSize,wxPG_TOOLBAR|wxPG_SPLITTER_AUTO_CENTER|wxPG_DEFAULT_STYLE,_T("ID_PROPERYMANAGER_SERVICES"));
	servicesGrid->SetMinSize(wxDLG_UNIT(this,wxSize(200,150)));
	FlexGridSizer1->Add(servicesGrid, 1, wxALL|wxEXPAND, 5);
	BoxSizer1 = new wxBoxSizer(wxHORIZONTAL);
	StatictText1 = new wxStaticText(this, ID_STATICTEXT1, _("Select Service"), wxDefaultPosition, wxDefaultSize, wxALIGN_RIGHT, _T("ID_STATICTEXT1"));
	BoxSizer1->Add(StatictText1, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
	ChoiceServicesTest = new wxChoice(this, ID_CHOICE_SERVICES, wxDefaultPosition, wxDefaultSize, 0, 0, 0, wxDefaultValidator, _T("ID_CHOICE_SERVICES"));
	BoxSizer1->Add(ChoiceServicesTest, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
	ButtonTest = new wxButton(this, ID_BUTTON_TEST, _("Test"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_BUTTON_TEST"));
	ButtonTest->Disable();
	BoxSizer1->Add(ButtonTest, 0, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
	FlexGridSizer1->Add(BoxSizer1, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
	SetSizer(FlexGridSizer1);

	Connect(ID_CHOICE_SERVICES, wxEVT_COMMAND_CHOICE_SELECTED, (wxObjectEventFunction)&ServicesPanel::OnChoiceServicesTestSelect);
	Connect(ID_BUTTON_TEST, wxEVT_COMMAND_BUTTON_CLICKED, (wxObjectEventFunction)&ServicesPanel::OnButtonTestClick);
	//*)
    servicesGrid->SetPropertyAttributeAll(wxPG_BOOL_USE_CHECKBOX, true);
    servicesGrid->Connect(wxEVT_PG_CHANGED, (wxObjectEventFunction)&ServicesPanel::OnPropertyGridChange, 0, this);

    servicesGrid->Bind(wxEVT_PG_SELECTED, [this](wxPropertyGridEvent& e) {
        e.Skip();
        CallAfter([this]() { UpdateModelRows(); });
    });

    SaveBaseline();
    SetupTests();
#ifdef _MSC_VER
    MSWDisableComposited();
#endif
}

ServicesPanel::~ServicesPanel()
{
	//(*Destroy(ServicesPanel)
	//*)

    // Edits go straight into the services so Test can use them. Closing without
    // OK undoes the ones made since the last save.
    if (!wxPreferencesEditor::ShouldApplyChangesImmediately()) {
        for (auto const& ss : m_serviceManager->getServices()) {
            if (auto it = m_baseline.find(ss->GetLLMName()); it != m_baseline.end()) {
                ss->RestoreProperties(it->second);
            }
        }
    }
}

void ServicesPanel::SetupTests() {
    wxString const selected = ChoiceServicesTest->GetStringSelection();
    ChoiceServicesTest->Clear();
    int count = 0;
    for (auto const& ss : m_serviceManager->getServices()) {
        if (ss->IsAvailable() && ss->IsEnabled()) {
            ChoiceServicesTest->Append(ss->GetLLMName());
            count++;
        }
    }
    if (count > 0 && (selected.empty() || !ChoiceServicesTest->SetStringSelection(selected))) {
        ChoiceServicesTest->SetSelection(0);
    }
    ChoiceServicesTest->Enable(count > 0);
    ButtonTest->Enable(count > 0);
}


void ServicesPanel::SaveBaseline() {
    m_baseline.clear();
    for (auto const& ss : m_serviceManager->getServices()) {
        m_baseline[ss->GetLLMName()] = ss->GetProperties();
    }
}

static bool IsModelRow(ServiceProperty const& p) {
    return p.kind == ServiceProperty::Kind::Choice || p.kind == ServiceProperty::Kind::String;
}

bool ServicesPanel::TransferDataToWindow() {
    servicesGrid->Clear();
    m_modelRows.clear();
    for (auto const& ss : m_serviceManager->getServices()) {
        auto const props = ss->GetProperties();
        PropertyGridBuilder::Append(servicesGrid, props);
        if (ss->SupportsModelListing()) {
            for (auto const& p : props) {
                if (IsModelRow(p)) {
                    m_modelRows[p.id] = p;
                }
            }
            if (ss->IsAvailable()) {
                FetchModels(ss);
            }
        }
    }
    return true;
}

// The model list decides whether a model setting is a dropdown or a text box.
// The request can take many seconds, so it must not run on the UI thread.
void ServicesPanel::FetchModels(aiBase* service) {
    m_serviceManager->fetchModelsAsync(service, [this, alive = std::weak_ptr<bool>(m_alive)]() {
        wxTheApp->CallAfter([this, alive]() {
            if (!alive.expired()) {
                UpdateModelRows();
            }
        });
    });
}

// Replaces only the rows whose kind or choices changed, so the rest of the grid
// keeps its scroll position, selection, focus and half-typed text.
void ServicesPanel::UpdateModelRows() {
    for (auto const& ss : m_serviceManager->getServices()) {
        if (!ss->SupportsModelListing()) {
            continue;
        }
        for (auto const& p : ss->GetProperties()) {
            auto shown = m_modelRows.find(p.id);
            if (shown == m_modelRows.end() || (shown->second.kind == p.kind && shown->second.choices == p.choices)) {
                continue;
            }
            wxPGProperty* row = servicesGrid->GetPropertyByName(p.id);
            if (!row || row == servicesGrid->GetSelection()) {
                continue; // may be in use: wxEVT_PG_SELECTED updates it when the selection moves on
            }
            PropertyGridBuilder::Replace(servicesGrid, row, p);
            shown->second = p;
        }
    }
}

bool ServicesPanel::TransferDataFromWindow() {

    for (auto const& ss : m_serviceManager->getServices()) {
        ss->SaveSettings();
    }
    SaveBaseline();

    return true;
}

void ServicesPanel::OnButtonTestClick(wxCommandEvent& event) {

    auto ts = m_serviceManager->getService(ChoiceServicesTest->GetStringSelection());
    if (!ts) {
        return;
    }
    if (!ts->IsAvailable()) {
        wxMessageBox("Service " + ts->GetLLMName() + " is not yet configured or enabled. Please check configure parameter(s).", "Error", wxICON_ERROR);
        return;
    }
    auto const[msg, work] = ts->TestLLM();
    if (work) {
        wxMessageBox("Service " + ts->GetLLMName() + " is valid", "Success", wxICON_INFORMATION);
    } else {
        wxMessageBox("Service " + ts->GetLLMName() + " returned: " + (msg.empty() ? "No response" : msg), "Error", wxICON_ERROR);
    }
}

void ServicesPanel::OnPropertyGridChange(wxPropertyGridEvent& event) {
    wxString const name = event.GetPropertyName();
    auto const names = wxSplit(name, '.');
    if (names.size() < 2) {
        return; // Not a valid service property
    }
    aiBase* service = m_serviceManager->getService(names[0].ToStdString());
    if (!service) {
        return;
    }
    PropertyGridBuilder::Dispatch(event,
        [service](const std::string& id, bool v)               { service->SetProperty(id, v); },
        [service](const std::string& id, int v)                { service->SetProperty(id, v); },
        [service](const std::string& id, const std::string& v) { service->SetProperty(id, v); });

    if (wxPreferencesEditor::ShouldApplyChangesImmediately()) {
        TransferDataFromWindow();
    }
    SetupTests();

    // Only asks the server again if the edit changed the credentials or endpoint.
    if (service->SupportsModelListing()) {
        FetchModels(service);
    }
}

void ServicesPanel::OnChoiceServicesTestSelect(wxCommandEvent& event)
{

}
