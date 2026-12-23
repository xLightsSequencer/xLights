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

#include <wx/wupdlock.h>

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

    SetupTests();
#ifdef _MSC_VER
    MSWDisableComposited();
#endif
}

ServicesPanel::~ServicesPanel()
{
	//(*Destroy(ServicesPanel)
	//*)
}

void ServicesPanel::SetupTests() {
    ChoiceServicesTest->Clear();
    int count = 0;
    for (auto const& ss : m_serviceManager->getServices()) {
        if (ss->IsAvailable() && ss->IsEnabled()) {
            ChoiceServicesTest->Append(ss->GetLLMName());
            count++;
        }
    }
    if (count > 0) {
        ChoiceServicesTest->SetSelection(0);
    }
    ChoiceServicesTest->Enable(count > 0);
    ButtonTest->Enable(count > 0);
}


bool ServicesPanel::TransferDataToWindow() {
    // Rebuilding the grid after a setting change would otherwise jump back to
    // the top and lose the selected row.
    int const keep = wxPropertyGrid::SelectionState | wxPropertyGrid::ScrollPosState | wxPropertyGrid::ExpandedState;
    wxString const state = servicesGrid->GetRoot()->GetChildCount() > 0 ? servicesGrid->SaveEditableState(keep) : wxString();
    wxWindowUpdateLocker noUpdates(servicesGrid);
    servicesGrid->Clear();
    for (auto const& ss : m_serviceManager->getServices()) {
        // Populate the model dropdown for services that can list their models.
        // GetAvailableModels() is a no-op once it has fetched (or attempted),
        // so this only hits the network on first open / after a credential edit.
        if (ss->SupportsModelListing() && ss->IsAvailable()) {
            (void)ss->GetAvailableModels(false); // called for its cache-populating side effect
        }
        PropertyGridBuilder::Append(servicesGrid, ss->GetProperties());
    }
    if (!state.empty()) {
        servicesGrid->RestoreEditableState(state, keep);
    }
    return true;
}

bool ServicesPanel::TransferDataFromWindow() {

    for (auto const& ss : m_serviceManager->getServices()) {
        ss->SaveSettings();
    }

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

    // A credential/endpoint change clears the service's cached model list.
    // Re-fetch it and rebuild the grid so the model setting turns into (or
    // refreshes) a dropdown. Deferred via CallAfter so we don't fetch or
    // rebuild the grid from inside its own change event. GetAvailableModels()
    // only hits the network when the cache was actually invalidated.
    if (service->SupportsModelListing()) {
        CallAfter([this, service]() {
            (void)service->GetAvailableModels(false); // cache-populating side effect
            TransferDataToWindow();
            SetupTests();
        });
    }
}

void ServicesPanel::OnChoiceServicesTestSelect(wxCommandEvent& event)
{

}
