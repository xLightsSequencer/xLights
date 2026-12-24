/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "VendorModelDialog.h"

#include <algorithm>
#include <log.h>
#include <wx/animate.h>
#include <wx/button.h>
#include <wx/checkbox.h>
#include <wx/display.h>
#include <wx/generic/statbmpg.h>
#include <wx/hyperlink.h>
#include <wx/intl.h>
#include <wx/msgdlg.h>
#include <wx/panel.h>
#include <wx/sizer.h>
#include <wx/splitter.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>
#include <wx/stopwatch.h>
#include <wx/progdlg.h>
#include "settings/XLightsConfigAdapter.h"
#include <wx/dir.h>
#include <wx/tokenzr.h>
#include <wx/wfstream.h>
#include <wx/zipstrm.h>
#include <wx/regex.h>

#include "CachedFileDownloader.h"
#include "UtilFunctions.h"
#include "shared/utils/wxUtilities.h"
#include "shared/utils/wxFilterQuery.h"
#include "utils/ExternalHooks.h"
#include "import_export/VendorCatalog.h"

// R-VendorCatalog (2026-05-13): the data classes + XML parser
// for the vendor catalog moved to `src-core/import_export/`
// (single-source with iPad's vendor-browser sheet). Local M*
// aliases preserve the rest of this dialog's call sites.
using MVendor = vendor_catalog::Vendor;
using MModel = vendor_catalog::Model;
using MModelWiring = vendor_catalog::ModelWiring;
using MVendorCategory = vendor_catalog::Category;

// Replaces the legacy `MModel::GetColour()` / `MModelWiring::GetColour()`
// methods which lived on the data classes when they used `wxColour`.
// Orange = no downloadable xmodel; cyan-or-blue = a wiring exists.
static wxColour NotDownloadableColour() {
    return IsDarkMode() ? wxColour(255, 128, 0) : wxColour(184, 80, 0);
}

static wxColour TreeItemColourForModel(const MModel* m) {
    return m->HasDownloadableXmodel() ? CyanOrBlue() : NotDownloadableColour();
}

// Extract the host portion ("example.com") from a URL string.
// Replaces `wxURI::GetServer()` for the link-formatting paths.
static std::string ExtractURLServer(const std::string& url) {
    const auto schemeEnd = url.find("://");
    const size_t hostStart = (schemeEnd == std::string::npos) ? 0 : schemeEnd + 3;
    const auto hostEnd = url.find('/', hostStart);
    return (hostEnd == std::string::npos)
        ? url.substr(hostStart)
        : url.substr(hostStart, hostEnd - hostStart);
}

class VendorBaseTreeItemData : public wxTreeItemData
{
public:
    VendorBaseTreeItemData(std::string type) : _type(type) { }

    std::string GetType() const { return _type; }

private:
    std::string _type;
};

class MVendorTreeItemData : public VendorBaseTreeItemData
{
public:
    MVendorTreeItemData(MVendor* vendor) : VendorBaseTreeItemData("Vendor"), _vendor(vendor) { }

    MVendor* GetVendor() const { return _vendor; }

private:
    MVendor * _vendor;
};

class MCategoryTreeItemData : public VendorBaseTreeItemData
{
public:
    MCategoryTreeItemData(MVendorCategory* category) : VendorBaseTreeItemData("Category"), _category(category) { }

    MVendorCategory* GetCategory() const { return _category; }

private:
    MVendorCategory * _category;
};

class MModelTreeItemData : public VendorBaseTreeItemData
{
public:
    MModelTreeItemData(MModel* model) : VendorBaseTreeItemData("Model"), _model(model) { }

    MModel* GetModel() const { return _model; }

private:
    MModel * _model;
};

class MWiringTreeItemData : public VendorBaseTreeItemData
{
public:
    MWiringTreeItemData(MModelWiring* wiring) : VendorBaseTreeItemData("Wiring"), _wiring(wiring) { }

    MModelWiring* GetWiring() const { return _wiring; }

private:
    MModelWiring* _wiring;
};

static wxString DisclaimerText()
{
    return _("Models are provided by the vendors, not by xLights. They are free to use in your layout, but the designs are copyrighted and not licensed for recreation or public distribution.");
}

VendorModelDialog::VendorModelDialog(wxWindow* parent, const std::string& showFolder) :
    wxDialog(parent, wxID_ANY, _("Download Models"), wxDefaultPosition, wxDefaultSize, wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER | wxMAXIMIZE_BOX),
    _showFolder(showFolder), _insertLabel(_("Insert Model"))
{
    const int gap = FromDIP(10);
    const int halfGap = FromDIP(5);

    auto addImage = [this](wxWindow* panel) {
        auto* image = new wxGenericStaticBitmap(panel, wxID_ANY, wxNullBitmap, wxDefaultPosition, wxDefaultSize, wxBORDER_NONE | wxFULL_REPAINT_ON_RESIZE);
        image->SetScaleMode(wxStaticBitmapBase::Scale_AspectFit);
        image->SetMinSize(FromDIP(wxSize(160, 100)));
        return image;
    };
    auto addDetails = [this](wxWindow* panel) {
        auto* text = new wxTextCtrl(panel, wxID_ANY, wxEmptyString, wxDefaultPosition, wxDefaultSize, wxTE_MULTILINE | wxTE_READONLY);
        text->SetMinSize(FromDIP(wxSize(160, 80)));
        return text;
    };
    auto addLink = [](wxWindow* panel, const wxString& label) {
        auto* link = new wxHyperlinkCtrl(panel, wxID_ANY, label, "https://xlights.org");
        link->SetNormalColour(CyanOrBlue());
        return link;
    };

    SplitterWindow1 = new wxSplitterWindow(this, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxSP_3D | wxSP_LIVE_UPDATE);
    SplitterWindow1->SetMinimumPaneSize(FromDIP(220));

    Panel3 = new wxPanel(SplitterWindow1);
    TextCtrl_Search = new wxSearchCtrl(Panel3, wxID_ANY, wxEmptyString, wxDefaultPosition, wxDefaultSize, wxTE_PROCESS_ENTER);
    TextCtrl_Search->SetDescriptiveText(_("Search models"));
    TextCtrl_Search->ShowCancelButton(true);
    TreeCtrl_Navigator = new wxTreeCtrl(Panel3, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxTR_FULL_ROW_HIGHLIGHT | wxTR_HIDE_ROOT | wxTR_ROW_LINES | wxTR_MULTIPLE | wxTR_DEFAULT_STYLE);
    auto* legend = new wxStaticText(Panel3, wxID_ANY, _("Orange models cannot be downloaded"));
    legend->SetForegroundColour(NotDownloadableColour());
    auto* left = new wxBoxSizer(wxVERTICAL);
    left->Add(TextCtrl_Search, 0, wxEXPAND | wxRIGHT | wxBOTTOM, halfGap);
    left->Add(TreeCtrl_Navigator, 1, wxEXPAND | wxRIGHT, halfGap);
    left->Add(legend, 0, wxTOP, halfGap);
    Panel3->SetSizer(left);

    Panel1 = new wxPanel(SplitterWindow1);
    StaticText_Hint = new wxStaticText(Panel1, wxID_ANY, _("Choose a vendor or a model to see it here."));

    PanelVendor = new wxPanel(Panel1);
    StaticBitmap_VendorImage = addImage(PanelVendor);
    TextCtrl_VendorDetails = addDetails(PanelVendor);
    HyperlinkCtrl_Website = addLink(PanelVendor, _("Open the vendor's website"));
    HyperlinkCtrl_Facebook = addLink(PanelVendor, _("Open the vendor's Facebook page"));
    CheckBox_DontDownload = new wxCheckBox(PanelVendor, wxID_ANY, _("Don't download this vendor's list of models"));
    auto* vendorSizer = new wxBoxSizer(wxVERTICAL);
    vendorSizer->Add(StaticBitmap_VendorImage, 1, wxEXPAND | wxBOTTOM, halfGap);
    vendorSizer->Add(TextCtrl_VendorDetails, 1, wxEXPAND);
    vendorSizer->Add(HyperlinkCtrl_Website, 0, wxTOP, halfGap);
    vendorSizer->Add(HyperlinkCtrl_Facebook, 0, wxTOP, halfGap);
    vendorSizer->Add(CheckBox_DontDownload, 0, wxTOP, gap);
    PanelVendor->SetSizer(vendorSizer);

    Panel_Item = new wxPanel(Panel1);
    ItemImagePanel = new wxPanel(Panel_Item);
    Button_Prior = new wxButton(ItemImagePanel, wxID_ANY, "<", wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);
    Button_Prior->SetToolTip(_("Previous picture"));
    StaticBitmap_ModelImage = addImage(ItemImagePanel);
    AnimationCtrl1 = new wxAnimationCtrl(ItemImagePanel, wxID_ANY);
    AnimationCtrl1->SetMinSize(FromDIP(wxSize(160, 100)));
    Button_Next = new wxButton(ItemImagePanel, wxID_ANY, ">", wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);
    Button_Next->SetToolTip(_("Next picture"));
    auto* imageSizer = new wxBoxSizer(wxHORIZONTAL);
    imageSizer->Add(Button_Prior, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, halfGap);
    imageSizer->Add(StaticBitmap_ModelImage, 1, wxEXPAND);
    imageSizer->Add(AnimationCtrl1, 1, wxEXPAND);
    imageSizer->Add(Button_Next, 0, wxALIGN_CENTER_VERTICAL | wxLEFT, halfGap);
    ItemImagePanel->SetSizer(imageSizer);
    TextCtrl_ModelDetails = addDetails(Panel_Item);
    StaticText_Note = new wxStaticText(Panel_Item, wxID_ANY, wxEmptyString);
    HyperlinkCtrl_ModelWebLink = addLink(Panel_Item, "https://xlights.org");
    auto* itemSizer = new wxBoxSizer(wxVERTICAL);
    itemSizer->Add(ItemImagePanel, 3, wxEXPAND | wxBOTTOM, halfGap);
    itemSizer->Add(TextCtrl_ModelDetails, 2, wxEXPAND);
    itemSizer->Add(StaticText_Note, 0, wxTOP, halfGap);
    itemSizer->Add(HyperlinkCtrl_ModelWebLink, 0, wxTOP, halfGap);
    Panel_Item->SetSizer(itemSizer);

    auto* right = new wxBoxSizer(wxVERTICAL);
    right->Add(StaticText_Hint, 0, wxLEFT, halfGap);
    right->Add(PanelVendor, 1, wxEXPAND | wxLEFT, halfGap);
    right->Add(Panel_Item, 1, wxEXPAND | wxLEFT, halfGap);
    Panel1->SetSizer(right);
    SplitterWindow1->SplitVertically(Panel3, Panel1);

    StaticText_Disclaimer = new wxStaticText(this, wxID_ANY, DisclaimerText(), wxDefaultPosition, wxDefaultSize, wxST_NO_AUTORESIZE);

    auto* buttons = new wxStdDialogButtonSizer();
    Button_InsertModel = new wxButton(this, wxID_OK, _insertLabel);
    Button_InsertModel->SetDefault();
    buttons->AddButton(Button_InsertModel);
    buttons->AddButton(new wxButton(this, wxID_CANCEL));
    buttons->Realize();

    auto* sizer = new wxBoxSizer(wxVERTICAL);
    sizer->Add(SplitterWindow1, 1, wxEXPAND | wxALL, gap);
    sizer->Add(StaticText_Disclaimer, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, gap);
    sizer->Add(buttons, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, gap);
    SetSizer(sizer);

    TextCtrl_Search->Bind(wxEVT_TEXT, &VendorModelDialog::OnTextCtrl_SearchText, this);
    TextCtrl_Search->Bind(wxEVT_TEXT_ENTER, &VendorModelDialog::OnTextCtrl_SearchTextEnter, this);
    TextCtrl_Search->Bind(wxEVT_SEARCH, &VendorModelDialog::OnButton_SearchClick, this);
    TextCtrl_Search->Bind(wxEVT_SEARCH_CANCEL, &VendorModelDialog::OnSearchCancelClick, this);
    TreeCtrl_Navigator->Bind(wxEVT_TREE_ITEM_ACTIVATED, &VendorModelDialog::OnTreeCtrl_NavigatorItemActivated, this);
    TreeCtrl_Navigator->Bind(wxEVT_TREE_SEL_CHANGED, &VendorModelDialog::OnTreeCtrl_NavigatorSelectionChanged, this);
    CheckBox_DontDownload->Bind(wxEVT_CHECKBOX, &VendorModelDialog::OnCheckBox_DontDownloadClick, this);
    Button_Prior->Bind(wxEVT_BUTTON, &VendorModelDialog::OnButton_PriorClick, this);
    Button_Next->Bind(wxEVT_BUTTON, &VendorModelDialog::OnButton_NextClick, this);
    Button_InsertModel->Bind(wxEVT_BUTTON, &VendorModelDialog::OnButton_InsertModelClick, this);
    Bind(wxEVT_SIZE, &VendorModelDialog::OnResize, this);
    // A caller may give the button another name before it shows the dialog.
    Bind(wxEVT_INIT_DIALOG, [this](wxInitDialogEvent& event) {
        _insertLabel = Button_InsertModel->GetLabelText();
        event.Skip();
    });
    _filterTimer.SetOwner(this);
    Bind(wxEVT_TIMER, &VendorModelDialog::OnFilterTimer, this, _filterTimer.GetId());

    ShowDetails(nullptr);
    ValidateWindow();

    SetMinSize(FromDIP(wxSize(560, 440)));
    wxSize size = FromDIP(wxSize(780, 540));
    size.DecTo(wxDisplay(this).GetClientArea().GetSize());
    SetSize(size);
    Layout();
    SplitterWindow1->SetSashPosition(FromDIP(320));
    CenterOnParent();
    TextCtrl_Search->SetFocus();
}

void VendorModelDialog::ShowDetails(wxWindow* panel)
{
    StaticText_Hint->Show(panel == nullptr);
    PanelVendor->Show(panel == PanelVendor);
    Panel_Item->Show(panel == Panel_Item);
    Panel1->Layout();
}

bool VendorModelDialog::DlgInit(wxProgressDialog* prog, int low, int high)
{
    if (LoadTree(prog, low, high)) {
        ValidateWindow();
        return true;
    }

    return false;
}
bool VendorModelDialog::FindModelFile(const std::string &vendor, const std::string &model) {
    for (auto &v : _vendors) {
        if (v->_name == vendor) {
            for (auto &m: v->_models) {
                if (m->_name == model && !m->_wiring.empty()) {
                    (void)DownloadModel(m->_wiring.front());
                    if (_modelFile != "") {
                        return true;
                    }
                }
            }
        }
    }
    return false;
}

pugi::xml_document* VendorModelDialog::GetXMLFromURL(wxURI url, std::string& filename, wxProgressDialog* prog, int low, int high, bool keepProgress) const
{
    filename = "";
    std::function<bool(int)> progressFn;
    if (prog) {
        progressFn = [prog](int value) -> bool { return prog->Update(value); };
    }
    wxFileName fn = wxFileName(VendorModelDialog::GetCache().GetFile(url.BuildURI().ToStdString(), CACHEFOR::CACHETIME_SESSION, "", progressFn, low, high, keepProgress));
    if (FileExists(fn)) {
        filename = fn.GetFullPath();
        auto doc = new pugi::xml_document();
        if (!doc->load_file(filename.c_str())) {
            delete doc;
            return nullptr;
        }
        return doc;
    }

    return nullptr;
}

bool VendorModelDialog::LoadTree(wxProgressDialog* prog, int low, int high)
{
    const std::string vendorlink = "https://raw.githubusercontent.com/xLightsSequencer/xLights/master/download/xlights_vendors.xml";
    //const std::string vendorlink = "http://localhost/xlights_vendors.xml";

    std::string filename;
    if (prog != nullptr)
        prog->Update(low, "Downloading vendor list");
    pugi::xml_document* vd = GetXMLFromURL(wxURI(vendorlink), filename, prog, low, high, true);
    if (prog != nullptr)
        prog->Update(high, "Parsing vendor list");

    if (vd != nullptr && vd->document_element()) {
        pugi::xml_node root = vd->document_element();

        for (pugi::xml_node v = root.first_child(); v; v = v.next_sibling())
        {
            if (::Lower(v.name()) == "vendor")
            {
                int maxModels = -1;
                std::string url = "";
                std::string name = "";

                for (pugi::xml_node link = v.first_child(); link; link = link.next_sibling())
                {
                    if (::Lower(link.name()) =="link")
                    {
                        url = link.text().get();
                    }
                    else if (::Lower(link.name()) =="maxmodels")
                    {
                        maxModels = link.text().as_int();
                    }
                    else if (::Lower(link.name()) =="name")
                    {
                        name = link.text().get();
                    }
                }

                if (name != "" && IsVendorSuppressed(name))
                {
                    MVendor* mv = new MVendor(name);
                    _vendors.push_back(mv);

                    spdlog::debug("Vendor {} not downloaded as suppressed.", name);
                }
                else
                {
                    if (url != "") {
                        std::string vfilename;
                        if (prog != nullptr)
                            prog->Update(low, "Downloading " + name + " data.");
                        pugi::xml_document* d = GetXMLFromURL(wxURI(url), vfilename, prog, low, high, true);
                        if (d != nullptr && d->document_element()) {
                            if (prog != nullptr)
                                prog->Update(high, "Parsing " + name + " data.");
                            MVendor* mv = new MVendor(*d, maxModels);
                            _vendors.push_back(mv);
                            delete d;
                            spdlog::debug("Vendor {} downloaded.", name);
                        } else {
                            delete d;
                            spdlog::debug("Vendor {} failed to download or validate.", name);
                        }
                    }
                    else
                    {
                        spdlog::debug("Vendor {} has no url for its models.", name);
                    }
                }
            }
        }
    }
    if (prog != nullptr) prog->Update(100);
    if (vd != nullptr)
    {
        delete vd;
    }

    if (_vendors.size() == 0)
    {
        DisplayError("Unable to retrieve any vendor information", this);
        return false;
    }

    BuildModelSearchIndex();
    RebuildTreeUI();

    return true;
}

void VendorModelDialog::BuildModelSearchIndex()
{
    _modelSearchText.clear();
    _categorySearchText.clear();
    _categoryModels.clear();
    _uncategorizedModels.clear();
    for (const auto& vendor : _vendors) {
        // Sorted here so every per-category list built below is sorted too.
        vendor->_models.sort([](const MModel* a, const MModel* b) {
            return wxString::FromUTF8(a->_name).CmpNoCase(wxString::FromUTF8(b->_name)) < 0;
        });

        const wxString vendorLower = wxString::FromUTF8(vendor->_name).Lower();
        std::unordered_map<std::string, MVendorCategory*> catById;
        std::vector<MVendorCategory*> stack(vendor->_categories.begin(), vendor->_categories.end());
        while (!stack.empty()) {
            MVendorCategory* c = stack.back();
            stack.pop_back();
            if (c == nullptr) continue;
            catById[c->_id] = c;
            _categorySearchText[c] = vendorLower + " / " + wxString::FromUTF8(c->GetPath()).Lower();
            stack.insert(stack.end(), c->_categories.begin(), c->_categories.end());
        }

        for (const auto& m : vendor->_models) {
            if (m == nullptr) continue;
            wxString hay = wxString::FromUTF8(m->_name);
            for (const auto& w : m->_wiring) {
                if (w != nullptr) {
                    hay << " / " << wxString::FromUTF8(w->_name);
                }
            }
            _modelSearchText[m] = hay.Lower();

            bool categorized = false;
            for (const auto& cid : m->_categoryIds) {
                auto it = catById.find(cid);
                if (it != catById.end()) {
                    _categoryModels[it->second].push_back(m);
                    categorized = true;
                }
            }
            if (!categorized) {
                // Models with no (resolvable) category would otherwise never
                // appear anywhere; list them directly under the vendor.
                _uncategorizedModels[vendor].push_back(m);
            }
        }
    }
}

// Every token must appear in at least one of the two haystacks (the
// category path text and the model text are kept separate so matching
// never has to concatenate strings per model per rebuild).
bool VendorModelDialog::FilterMatches(const wxString& hayLowerA, const wxString& hayLowerB) const
{
    for (const auto& token : _filterTokens) {
        if (hayLowerA.Find(token) == wxNOT_FOUND && hayLowerB.Find(token) == wxNOT_FOUND) {
            return false;
        }
    }
    return true;
}

// Same node shapes as the original tree: a multi-wiring model is a Model
// node with one Wiring child per downloadable .xmodel; otherwise a single
// model or wiring leaf.
void VendorModelDialog::AppendModelNodes(wxTreeItemId parent, MModel* model)
{
    const wxColour colour = TreeItemColourForModel(model);
    if (model->_wiring.size() > 1) {
        wxTreeItemId tid = TreeCtrl_Navigator->AppendItem(parent, wxString::FromUTF8(model->_name), -1, -1, new MModelTreeItemData(model));
        for (const auto& w : model->_wiring) {
            wxTreeItemId id = TreeCtrl_Navigator->AppendItem(tid, wxString::FromUTF8(w->_name), -1, -1, new MWiringTreeItemData(w));
            TreeCtrl_Navigator->SetItemTextColour(id, colour);
        }
    } else if (model->_wiring.size() == 0) {
        wxTreeItemId id = TreeCtrl_Navigator->AppendItem(parent, wxString::FromUTF8(model->_name), -1, -1, new MModelTreeItemData(model));
        TreeCtrl_Navigator->SetItemTextColour(id, colour);
    } else {
        wxTreeItemId id = TreeCtrl_Navigator->AppendItem(parent, wxString::FromUTF8(model->_name), -1, -1, new MWiringTreeItemData(model->_wiring.front()));
        TreeCtrl_Navigator->SetItemTextColour(id, colour);
    }
}

int VendorModelDialog::AddModels(wxTreeItemId parent, const std::vector<MModel*>& models, const wxString& pathTextLower)
{
    int added = 0;
    for (auto* m : models) {
        if (!_filterTokens.empty()) {
            // Every model is indexed at load; a miss shouldn't happen, but if
            // it does treat it as non-matching rather than leaking it past the filter.
            auto it = _modelSearchText.find(m);
            if (it == _modelSearchText.end() || !FilterMatches(pathTextLower, it->second)) {
                continue;
            }
        }
        AppendModelNodes(parent, m);
        ++added;
    }
    return added;
}

int VendorModelDialog::AddHierarchy(wxTreeItemId parent, MVendor* vendor, const std::list<MVendorCategory*>& categories)
{
    int total = 0;
    for (const auto& it : categories) {
        if (it == nullptr) continue;
        wxTreeItemId tid = TreeCtrl_Navigator->AppendItem(parent, wxString::FromUTF8(it->_name), -1, -1, new MCategoryTreeItemData(it));
        int here = AddHierarchy(tid, vendor, it->_categories);
        auto cm = _categoryModels.find(it);
        if (cm != _categoryModels.end()) {
            auto cs = _categorySearchText.find(it);
            here += AddModels(tid, cm->second, cs != _categorySearchText.end() ? cs->second : wxString());
        }
        if (here == 0) {
            // Empty categories were never shown (master pruned them post-build);
            // under a filter this is also what removes non-matching branches.
            TreeCtrl_Navigator->Delete(tid);
            continue;
        }
        TreeCtrl_Navigator->Expand(tid);
        total += here;
    }
    return total;
}

// Rebuilds the tree from the cached _vendors data honouring the current
// filter. The Vendor -> Category -> Model hierarchy is preserved; a filter
// prunes branches with no matching models. Called once at the end of
// LoadTree() and whenever the filter changes (debounced).
void VendorModelDialog::RebuildTreeUI()
{
    if (_treeRebuilding) {
        return;
    }
    struct RebuildScope {
        bool& flag;
        wxTreeCtrl* tree;
        RebuildScope(bool& f, wxTreeCtrl* t) : flag(f), tree(t) {
            flag = true;
            tree->Freeze();
        }
        ~RebuildScope() {
            tree->Thaw();
            flag = false;
        }
    } guard(_treeRebuilding, TreeCtrl_Navigator);

    // The tree about to be deleted may contain _lastSearchItem; using the
    // stale id after DeleteAllItems reads a deleted item.
    _lastSearchItem = wxTreeItemId();

    // Hoist the suppress-list read; IsVendorSuppressed hits wxConfig per call.
    std::string const suppressList = GetXLightsConfig()->Read("xLightsVendorSuppress", "DMX Fixture Library|");

    TreeCtrl_Navigator->UnselectAll();
    TreeCtrl_Navigator->DeleteAllItems();
    wxTreeItemId root = TreeCtrl_Navigator->AddRoot("Vendors");
    wxTreeItemId first;
    for (const auto& it : _vendors) {
        const wxString vendorLower = wxString::FromUTF8(it->_name).Lower();
        wxTreeItemId v = TreeCtrl_Navigator->AppendItem(root, wxString::FromUTF8(it->_name), -1, -1, new MVendorTreeItemData(it));
        int added = 0;
        if (!Contains(suppressList, it->_name)) {
            added = AddHierarchy(v, it, it->_categories);
            auto um = _uncategorizedModels.find(it);
            if (um != _uncategorizedModels.end()) {
                added += AddModels(v, um->second, vendorLower);
            }
        }
        // With a filter active, hide vendors with nothing matching unless
        // the vendor name itself matches (keeps suppressed and model-less
        // vendors reachable when searched for by name). With no filter,
        // every vendor is shown.
        if (!_filterTokens.empty() && added == 0 && !FilterMatches(vendorLower)) {
            TreeCtrl_Navigator->Delete(v);
            continue;
        }
        if (!first.IsOk()) {
            first = v;
        }
        // Under an active filter, expand the surviving vendors so matches
        // are visible without a click — a bounded set, unlike expanding the
        // whole catalog. With no filter, vendors stay collapsed as before.
        if (!_filterTokens.empty()) {
            TreeCtrl_Navigator->Expand(v);
        }
    }

    // Only scroll to the first vendor on the initial build so filter
    // rebuilds don't yank the scroll position.
    if (_initialBuild && first.IsOk()) {
        TreeCtrl_Navigator->EnsureVisible(first);
    }
    _initialBuild = false;

    // The rebuild dropped any selection; keep the detail panels in step.
    ShowDetails(nullptr);

    // Refresh after the RebuildScope destructor runs Thaw — repainting
    // inside the freeze leaves the visible area showing a stale frame.
    CallAfter([this]() {
        TreeCtrl_Navigator->Refresh();
        TreeCtrl_Navigator->Update();
    });
}

VendorModelDialog::~VendorModelDialog()
{
    GetCache().Save();

    for (const auto& it : _vendors) {
        delete it;
    }
}

void VendorModelDialog::OnButton_PriorClick(wxCommandEvent& event)
{
    if (GetFocusedItem().IsOk())
    {
        wxTreeItemData* tid = TreeCtrl_Navigator->GetItemData(GetFocusedItem());

        if (tid != nullptr)
        {
            std::string type = ((VendorBaseTreeItemData*)tid)->GetType();

            if (type == "Model")
            {
                _currImage--;
                LoadModelImage(((MModelTreeItemData*)tid)->GetModel()->_imageFiles, _currImage);
            }
            else if (type == "Wiring")
            {
                _currImage--;
                LoadModelImage(((MWiringTreeItemData*)tid)->GetWiring()->_imageFiles, _currImage);
            }
            ValidateWindow();
        }
    }
}

void VendorModelDialog::OnButton_NextClick(wxCommandEvent& event)
{
    if (GetFocusedItem().IsOk())
    {
        wxTreeItemData* tid = TreeCtrl_Navigator->GetItemData(GetFocusedItem());

        if (tid != nullptr)
        {
            std::string type = ((VendorBaseTreeItemData*)tid)->GetType();

            if (type == "Model")
            {
                _currImage++;
                LoadModelImage(((MModelTreeItemData*)tid)->GetModel()->_imageFiles, _currImage);
            }
            else if (type == "Wiring")
            {
                _currImage++;
                LoadModelImage(((MWiringTreeItemData*)tid)->GetWiring()->_imageFiles, _currImage);
            }
            ValidateWindow();
        }
    }
}

bool VendorModelDialog::DownloadModel(MModelWiring* wiring)
{

    wiring->DownloadXModel();

    // If the download was cancelled or otherwise failed, the xmodel file won't exist on disk
    if (!FileExists(wiring->_xmodelFile)) {
        return false;
    }

    const wxFileName xmodelPath(wiring->_xmodelFile);
    if (xmodelPath.GetExt().Lower() == "zip") {
        // we need to open the zip ... place the files in the "modeldownload" folder in the show folder
        spdlog::debug("    opening zipped model " + _modelFile);

        auto dir = _showFolder + GetPathSeparator() + "modeldownload";
        if (!wxDir::Exists(dir)) {
            spdlog::debug("Creating modeldownload directory " + dir);
            wxMkdir(dir);
        }

        // files should be .jpg/png/bmp/obj ... and one xmodel file
        wxFileInputStream fin(xmodelPath.GetFullPath());
        if (fin.IsOk()) {
            wxZipInputStream zin(fin);
            if (zin.IsOk()) {
                wxZipEntry* ent = zin.GetNextEntry();
                while (ent != nullptr) {

                    // create any needed subfolders
                    if (ent->GetName().Contains('\\') || ent->GetName().Contains('/')) {
                        wxArrayString aa = wxSplit(ent->GetName(), '\\');
                        wxArrayString bb = wxSplit(ent->GetName(), '/');

                        auto createdirs = [](const wxString& parent, const wxString& sub) {
                            auto d = parent + wxFileName::GetPathSeparator() + sub;
                            if (!wxDir::Exists(d)) {
                                spdlog::debug("Creating modeldownload subdirectory " + d.ToStdString());
                                wxMkdir(d);
                            }
                            return d;
                        };

                        wxString parent = dir;
                        for (size_t i = 0; i < aa.size() - 1; i++) {
                            parent = createdirs(parent, aa[i]);
                        }

                        parent = dir;
                        for (size_t i = 0; i < bb.size() - 1; i++) {
                            parent = createdirs(parent, bb[i]);
                        }
                    }

                    auto file = dir + GetPathSeparator() + ent->GetName();
                    if (wxFileName(ent->GetName()).GetExt().Lower() == "xmodel") {
                        _modelFile = file;
                        _modelWidthMM = wiring->GetWidthMM();
                        _modelHeightMM = wiring->GetHeightMM();
                        _modelDepthMM = wiring->GetDepthMM();
                    }

                    if (!FileExists(file)) {
                        spdlog::debug("        model file " + file.ToStdString() + " downloaded.");
                        wxFileOutputStream fout(file);
                        zin.Read(fout);
                    }
                    else {
                        spdlog::warn("        skipping file " + file.ToStdString() + " it already exists.");
                    }

                    ent = zin.GetNextEntry();
                }
            }
            else {
                spdlog::error("Failed to open zip file.");
                return false;
            }
        }
        else {
            spdlog::error("Failed to open zip file.");
            return false;
        }
    }
    else {
        _modelFile = wiring->_xmodelFile;
        _modelWidthMM = wiring->GetWidthMM();
        _modelHeightMM = wiring->GetHeightMM();
        _modelDepthMM = wiring->GetDepthMM();
    }
    return !_modelFile.empty();
}

wxTreeItemId VendorModelDialog::GetFocusedItem() const
{
    // Use wxTreeCtrl's native focused-item API (confirmed available and used elsewhere
    // in the codebase, e.g. SeqSettingsDialog.cpp). This returns the actual focused
    // item rather than guessing from the last selection, which matters for multi-select
    // trees where selection ordering is not guaranteed.
    return TreeCtrl_Navigator->GetFocusedItem();
}

std::vector<MModelWiring*> VendorModelDialog::GetSelectedWirings()
{
    std::vector<MModelWiring*> wirings;
    wxArrayTreeItemIds selections;
    TreeCtrl_Navigator->GetSelections(selections);

    for (size_t i = 0; i < selections.GetCount(); i++) {
        wxTreeItemId itemId = selections[i];
        if (!itemId.IsOk()) continue;

        wxTreeItemData* tid = TreeCtrl_Navigator->GetItemData(itemId);
        if (tid == nullptr) continue;

        std::string type = ((VendorBaseTreeItemData*)tid)->GetType();

        MModelWiring* wiring = nullptr;
        if (type == "Wiring") {
            wiring = ((MWiringTreeItemData*)tid)->GetWiring();
        } else if (type == "Model") {
            MModel* model = ((MModelTreeItemData*)tid)->GetModel();
            if (model->_wiring.size() == 1) {
                wiring = model->_wiring.front();
            }
        }

        if (wiring != nullptr && wiring->HasDownloadableXmodel() && std::find(wirings.begin(), wirings.end(), wiring) == wirings.end()) {
            wirings.push_back(wiring);
        }
    }

    return wirings;
}

void VendorModelDialog::DownloadSelectedModels()
{
    _downloadedModels.clear();

    auto wirings = GetSelectedWirings();
    for (auto* wiring : wirings) {
        _modelFile.clear();
        _modelWidthMM = -1;
        _modelHeightMM = -1;
        _modelDepthMM = -1;

        // If any download in the batch is cancelled or fails, abort the whole batch
        // and leave a clean state (no partial results) per the PR's intended behavior
        if (!DownloadModel(wiring)) {
            _downloadedModels.clear();
            _modelFile.clear();
            _modelWidthMM = -1;
            _modelHeightMM = -1;
            _modelDepthMM = -1;
            return;
        }

        _downloadedModels.push_back({_modelFile, _modelWidthMM, _modelHeightMM, _modelDepthMM});
    }

    // Populate legacy single-model fields from first result for backward compatibility
    if (!_downloadedModels.empty()) {
        _modelFile = _downloadedModels[0].modelFile;
        _modelWidthMM = _downloadedModels[0].widthMM;
        _modelHeightMM = _downloadedModels[0].heightMM;
        _modelDepthMM = _downloadedModels[0].depthMM;
    }
}

void VendorModelDialog::OnButton_InsertModelClick(wxCommandEvent& event)
{
    auto wirings = GetSelectedWirings();
    if (wirings.empty()) {
        return;
    }

    DownloadSelectedModels();

    if (_downloadedModels.empty()) {
        ShowDownloadFailed();
        return;
    }

    EndDialog(wxID_OK);
}

void VendorModelDialog::ShowDownloadFailed()
{
    wxMessageBox(_("Nothing was inserted because a model could not be downloaded. Try again later or choose another model."), GetTitle(), wxOK | wxICON_WARNING, this);
}

void VendorModelDialog::OnTreeCtrl_NavigatorItemActivated(wxTreeEvent& event)
{
    wxTreeItemId startid = event.GetItem();

    SetCursor(wxCURSOR_WAIT);

    if (startid.IsOk()) {
        wxTreeItemData* tid = TreeCtrl_Navigator->GetItemData(startid);

        if (tid != nullptr) {
            std::string type = ((VendorBaseTreeItemData*)tid)->GetType();

            MModelWiring* wiring = nullptr;

            if (type == "Model") {
                MModel* model = ((MModelTreeItemData*)tid)->GetModel();
                if (model->_wiring.size() == 1) {
                    wiring = model->_wiring.front();
                }
            }
            else if (type == "Wiring") {
                wiring = ((MWiringTreeItemData*)tid)->GetWiring();
            }

            if (wiring == nullptr) {
                event.Skip();
            } else if (wiring->HasDownloadableXmodel()) {
                if (DownloadModel(wiring)) {
                    EndDialog(wxID_OK);
                } else {
                    ShowDownloadFailed();
                }
            }
        }
    }

    SetCursor(wxCURSOR_DEFAULT);

    ValidateWindow();
}

void VendorModelDialog::OnTreeCtrl_NavigatorSelectionChanged(wxTreeEvent& event)
{
    // Fired synchronously by DeleteAllItems during a rebuild — the item is doomed.
    if (_treeRebuilding) {
        return;
    }
    wxTreeItemId startid = event.GetItem();
    if (!startid.IsOk()) {
        startid = GetFocusedItem();
    }
    // User manually selected a different item — clear the search bold/cursor.
    if (_lastSearchItem.IsOk() && startid != _lastSearchItem) {
        TreeCtrl_Navigator->SetItemBold(_lastSearchItem, false);
        _lastSearchItem = wxTreeItemId();
    }
    UpdatePanelForItem(startid);
}

void VendorModelDialog::UpdatePanelForItem(wxTreeItemId item)
{
    static bool busy = false;
    if (busy) return;
    busy = true;

    SetCursor(wxCURSOR_WAIT);

    wxWindow* shown = nullptr;
    if (item.IsOk())
    {
        wxTreeItemData* tid = TreeCtrl_Navigator->GetItemData(item);

        if (tid != nullptr)
        {
            std::string type = ((VendorBaseTreeItemData*)tid)->GetType();

            if (type == "Vendor")
            {
                PopulateVendorPanel(((MVendorTreeItemData*)tid)->GetVendor());
                shown = PanelVendor;
            }
            else if (type == "Category")
            {
                PopulateVendorPanel(((MCategoryTreeItemData*)tid)->GetCategory()->_vendor);
                shown = PanelVendor;
            }
            else if (type == "Model")
            {
                PopulateModelPanel(((MModelTreeItemData*)tid)->GetModel());
                shown = Panel_Item;
            }
            else if (type == "Wiring")
            {
                PopulateModelPanel(((MWiringTreeItemData*)tid)->GetWiring());
                shown = Panel_Item;
            }
        }
    }
    ShowDetails(shown);

    ValidateWindow();
    SetCursor(wxCURSOR_DEFAULT);
    busy = false;
}

void VendorModelDialog::ValidateWindow()
{

    // Check multi-select for Insert button state and label
    auto wirings = GetSelectedWirings();
    Button_InsertModel->Enable(!wirings.empty());
    Button_InsertModel->SetLabel(wirings.size() > 1 ? wxString::Format(_("Insert %zu Models"), wirings.size()) : _insertLabel);
    Layout(); // the wider text needs a wider button

    if (GetFocusedItem().IsOk())
    {
        wxTreeItemData* tid = TreeCtrl_Navigator->GetItemData(GetFocusedItem());

        if (tid != nullptr)
        {
            int imageCount = 0;
            std::string type = ((VendorBaseTreeItemData*)tid)->GetType();

            if (type == "Wiring")
            {
                imageCount = ((MWiringTreeItemData*)tid)->GetWiring()->_imageFiles.size();
            }

            if (type == "Model")
            {
                imageCount = ((MModelTreeItemData*)tid)->GetModel()->_imageFiles.size();
            }

            if (_currImage > 0)
            {
                Button_Prior->Enable();
            }
            else
            {
                Button_Prior->Disable();
            }

            if (_currImage < imageCount - 1)
            {
                Button_Next->Enable();
            }
            else
            {
                Button_Next->Disable();
            }
        }
    }
    else
    {
        Button_Next->Disable();
        Button_Prior->Disable();
    }
}

void VendorModelDialog::PopulateVendorPanel(MVendor* vendor)
{
    _shownVendor = vendor;
    if (vendor == nullptr)
    {
        return;
    }

    CheckBox_DontDownload->SetValue(IsVendorSuppressed(vendor->_name));

    const bool hasLogo = FileExists(vendor->_logoFile) && _vendorImage.LoadFile(wxString(vendor->_logoFile));
    StaticBitmap_VendorImage->Show(hasLogo);
    if (hasLogo)
    {
        LoadImage(StaticBitmap_VendorImage, &_vendorImage);
    }

    TextCtrl_VendorDetails->SetValue(vendor->GetDescription());

    auto showLink = [](wxHyperlinkCtrl* link, const std::string& url) {
        if (!url.empty())
        {
            link->SetURL(url);
            link->SetToolTip(url);
        }
        link->Show(!url.empty());
    };
    showLink(HyperlinkCtrl_Facebook, vendor->_facebook);
    showLink(HyperlinkCtrl_Website, vendor->_website);
    PanelVendor->Layout();
}

void VendorModelDialog::LoadImage(wxGenericStaticBitmap* sb, wxImage* image) const
{
    if (image->GetWidth() == 0 || image->GetHeight() == 0) return;

    sb->SetBitmap(wxBitmap(*image));
    sb->GetParent()->Layout();
}

void VendorModelDialog::LoadModelImage(const std::list<std::string>& imageFiles, int image)
{
    wxAnimation animation;

    if (AnimationCtrl1->IsPlaying()) {
        AnimationCtrl1->Stop();
    }
    AnimationCtrl1->Hide();
    StaticBitmap_ModelImage->Hide();

    auto it = imageFiles.begin();
    for (int i = 0; i < image; i++) {
        ++it;
    }

    if (FileExists(*it)) {
        const wxFileName fn(*it);
        wxString ext = fn.GetExt().Lower();
        if (ext != "jpg" && ext != "jpeg" && ext != "png" && ext != "bmp" &&
            animation.LoadFile(fn.GetFullPath(), wxANIMATION_TYPE_GIF)) {
            AnimationCtrl1->Show();
            AnimationCtrl1->SetAnimation(animation);
            AnimationCtrl1->Play();
        } else if (_modelImage.LoadFile(fn.GetFullPath())) {
            StaticBitmap_ModelImage->Show();
            LoadImage(StaticBitmap_ModelImage, &_modelImage);
        }
    }
    ItemImagePanel->Layout();
    ItemImagePanel->Refresh();
}

void VendorModelDialog::PopulateModelPanel(MModel* model)
{
    model->DownloadImages();
    wxString note;
    if (!model->HasDownloadableXmodel())
    {
        note = _("This model cannot be downloaded.");
    }
    else if (model->_wiring.size() > 1)
    {
        note = _("Choose one of its wiring options in the list to insert it.");
    }
    PopulateItemPanel(model->_imageFiles, model->GetDescription(), model->_webpage, note);
}

void VendorModelDialog::PopulateModelPanel(MModelWiring* wiring)
{
    wiring->DownloadImages();
    PopulateItemPanel(wiring->_imageFiles, wiring->GetDescription(), wiring->_model->_webpage,
                      wiring->HasDownloadableXmodel() ? wxString() : _("This model cannot be downloaded."));
}

void VendorModelDialog::PopulateItemPanel(const std::list<std::string>& imageFiles, const std::string& description, const std::string& webpage, const wxString& note)
{
    ItemImagePanel->Show(!imageFiles.empty());
    Button_Prior->Show(imageFiles.size() > 1);
    Button_Next->Show(imageFiles.size() > 1);
    _currImage = 0;
    if (!imageFiles.empty())
    {
        LoadModelImage(imageFiles, _currImage);
    }

    TextCtrl_ModelDetails->SetValue(description);
    StaticText_Note->SetLabel(note);
    StaticText_Note->Show(!note.empty());

    if (!webpage.empty())
    {
        HyperlinkCtrl_ModelWebLink->SetURL(webpage);
        HyperlinkCtrl_ModelWebLink->SetLabel("View model at " + ExtractURLServer(webpage));
        HyperlinkCtrl_ModelWebLink->SetToolTip(webpage);
    }
    HyperlinkCtrl_ModelWebLink->Show(!webpage.empty());

    Panel_Item->Layout();
}

void VendorModelDialog::OnResize(wxSizeEvent& event)
{
    StaticText_Disclaimer->SetLabel(DisclaimerText());
    StaticText_Disclaimer->Wrap(std::max(1, GetClientSize().GetWidth() - 2 * FromDIP(10)));
    event.Skip();
}

void VendorModelDialog::OnCheckBox_DontDownloadClick(wxCommandEvent& event)
{
    if (_shownVendor == nullptr) return;

    SuppressVendor(_shownVendor->_name, event.IsChecked());

    if (!event.IsChecked())
    {
        wxMessageBox(_("This vendor's models are listed the next time you open this window."), GetTitle(), wxOK | wxICON_INFORMATION, this);
    }
}

bool VendorModelDialog::IsVendorSuppressed(const std::string& vendor)
{
    auto* config = GetXLightsConfig();

    std::string const suppress = config->Read("xLightsVendorSuppress", "DMX Fixture Library|");

    return Contains(suppress, vendor);
}

void VendorModelDialog::SuppressVendor(const std::string& vendor, bool suppress)
{
    auto* config = GetXLightsConfig();

    std::string s = config->Read("xLightsVendorSuppress", "DMX Fixture Library|");

    if (suppress && !Contains(s, vendor))
    {
        if (!EndsWith(s, "|")) s += "|";
        s += vendor;
    }
    else if (!suppress && Contains(s, vendor))
    {
        Replace(s, vendor, "");
        Replace(s, "||", "|");
    }
    config->Write("xLightsVendorSuppress", s);
}

void VendorModelDialog::OnTextCtrl_SearchText(wxCommandEvent& event)
{
	if (_lastSearchItem.IsOk()) {
		TreeCtrl_Navigator->SetItemBold(_lastSearchItem, false);
	}
	_lastSearchItem = wxTreeItemId();
	_filterTimer.StartOnce(kFilterDebounceMs);
}

void VendorModelDialog::OnTextCtrl_SearchTextEnter(wxCommandEvent& event)
{
	ApplyFilterNow();
}

void VendorModelDialog::OnFilterTimer(wxTimerEvent& event)
{
	ApplyFilterNow();
}

void VendorModelDialog::OnSearchCancelClick(wxCommandEvent& event)
{
	TextCtrl_Search->ChangeValue(wxEmptyString);
	ApplyFilterNow();
	TreeCtrl_Navigator->SetFocus();
}

void VendorModelDialog::ApplyFilterNow()
{
	_filterTimer.Stop();
	_filterTokens.clear();
	wxStringTokenizer tk(TextCtrl_Search->GetValue().Lower());
	while (tk.HasMoreTokens()) {
		_filterTokens.push_back(tk.GetNextToken());
	}
	const bool filterHadFocus = (FindFocus() == TextCtrl_Search);
	RebuildTreeUI();
	if (filterHadFocus) {
		TextCtrl_Search->SetFocus();
		// Windows fires WM_SETFOCUS asynchronously and select-alls the edit
		// text after SetFocus() returns; defer the caret-to-end fix so it
		// runs after that, or the next keystroke replaces the typed text.
		CallAfter([this]() {
			const long pos = TextCtrl_Search->GetLastPosition();
			TextCtrl_Search->SetSelection(pos, pos);
			TextCtrl_Search->SetInsertionPointEnd();
		});
	}
	ValidateWindow();
}

void VendorModelDialog::OnButton_SearchClick(wxCommandEvent& event)
{
	// A debounced filter change may still be pending; apply it first so the
	// tree and _filterTokens reflect what's currently typed before we step.
	if (_filterTimer.IsRunning()) {
		ApplyFilterNow();
	}

	wxFilterQuery const searchQuery(TextCtrl_Search->GetValue());

	// cant search if tree is empty
	if (TreeCtrl_Navigator->GetChildrenCount(TreeCtrl_Navigator->GetRootItem()) == 0)
	{
		wxBell();
		return;
	}

	// Prefer the item we last landed on, so repeated presses advance through results.
	// GetSelection() is undefined for wxTR_MULTIPLE trees; GetFocusedItem() loses its
	// value when the tree doesn't have application focus (Windows). A member variable
	// is the only reliable way to track the search cursor.
	wxTreeItemId current = _lastSearchItem;
	if (!current.IsOk()) {
		current = GetFocusedItem();
	}
	if (!current.IsOk()) {
		current = TreeCtrl_Navigator->GetRootItem();
	}
	wxTreeItemId start = current;
	if (current.IsOk())
	{
		do
		{
			// if this node has children got to the first child
			if (TreeCtrl_Navigator->GetChildrenCount(current, false) > 0)
			{
				wxTreeItemIdValue cookie;
				current = TreeCtrl_Navigator->GetFirstChild(current, cookie);
			}
			else
			{
				// no child ... so go to the sibling
				auto sibling = TreeCtrl_Navigator->GetNextSibling(current);
				if (sibling.IsOk())
				{
					current = sibling;
				}
				else
				{
					// no sibling so we need to move up until a sibling exists and then get the next one.
					for (;;)
					{
						auto parent = TreeCtrl_Navigator->GetItemParent(current);
						if (parent == TreeCtrl_Navigator->GetRootItem())
						{
							current = parent;
							break;
						}
						else if (parent.IsOk())
						{
							sibling = TreeCtrl_Navigator->GetNextSibling(parent);
							if (sibling.IsOk())
							{
								current = sibling;
								break;
							}
							else
							{
								current = parent;
								if (current == TreeCtrl_Navigator->GetRootItem())
								{
									break;
								}
							}
						}
						else
						{
							wxBell();
							return;
						}
					}
				}
			}

			// Under an active filter the tree already holds only matches, so
			// step through its leaves (a raw substring check against one label
			// can never match a multi-token query). With no filter, keep the
			// classic label substring match.
			bool matches;
			if (!_filterTokens.empty()) {
				matches = TreeCtrl_Navigator->GetChildrenCount(current, false) == 0;
			} else {
				matches = searchQuery.Matches(TreeCtrl_Navigator->GetItemText(current));
			}
			if (current != TreeCtrl_Navigator->GetRootItem() && matches)
			{
				// Bold the found item for visual feedback without touching the
				// selection — SelectItem on wxTR_MULTIPLE clears all other selections
				// on Windows, which would wipe out the user's Ctrl+click choices.
				if (_lastSearchItem.IsOk()) {
					TreeCtrl_Navigator->SetItemBold(_lastSearchItem, false);
				}
				_lastSearchItem = current;
				TreeCtrl_Navigator->SetItemBold(current, true);
				TreeCtrl_Navigator->EnsureVisible(current);
				UpdatePanelForItem(current);
				if (current == start)
				{
					wxBell();
				}
				return;
			}

		} while (current != start);
		wxBell();
	}
}
