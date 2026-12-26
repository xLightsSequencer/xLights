/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "VendorMusicDialog.h"

#include <wx/button.h>
#include <wx/display.h>
#include <wx/generic/statbmpg.h>
#include <wx/hyperlink.h>
#include <wx/intl.h>
#include <wx/panel.h>
#include <wx/progdlg.h>
#include <wx/sizer.h>
#include <wx/splitter.h>
#include <wx/srchctrl.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>
#include <wx/utils.h>

#include <log.h>
#include <wx/msgdlg.h>
#include <wx/stopwatch.h>
#include "CachedFileDownloader.h"
#include "UtilFunctions.h"
#include "shared/utils/wxUtilities.h"
#include "shared/utils/wxFilterQuery.h"
#include "xLightsMain.h"

CachedFileDownloader& VendorMusicDialog::GetCache() {
    return CachedFileDownloader::GetDefaultCache();
}

VendorMusicDialog::VendorMusicDialog(wxWindow* parent) :
    wxDialog(parent, wxID_ANY, _("Download Sequences and Lyrics"), wxDefaultPosition, wxDefaultSize, wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER | wxMAXIMIZE_BOX)
{
    const int gap = FromDIP(10);
    const int halfGap = FromDIP(5);

    auto addDetails = [this](wxWindow* panel) {
        auto* text = new wxTextCtrl(panel, wxID_ANY, wxEmptyString, wxDefaultPosition, wxDefaultSize, wxTE_MULTILINE | wxTE_READONLY);
        text->SetMinSize(FromDIP(wxSize(160, 80)));
        return text;
    };
    auto addLink = [halfGap](wxWindow* panel, wxSizer* sizer, const wxString& label) {
        auto* link = new wxHyperlinkCtrl(panel, wxID_ANY, label, "https://xlights.org");
        SetLinkColours(link);
        sizer->Add(link, 0, wxTOP, halfGap);
        return link;
    };

    SplitterWindow1 = new wxSplitterWindow(this, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxSP_3DSASH | wxSP_LIVE_UPDATE);
    SplitterWindow1->SetMinimumPaneSize(FromDIP(200));

    Panel3 = new wxPanel(SplitterWindow1);
    TextCtrl_Search = new wxSearchCtrl(Panel3, wxID_ANY);
    TextCtrl_Search->SetDescriptiveText(_("Search songs, artists and creators"));
    TextCtrl_Search->ShowCancelButton(true);
    TreeCtrl_Navigator = new wxTreeCtrl(Panel3, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxTR_FULL_ROW_HIGHLIGHT | wxTR_HIDE_ROOT | wxTR_SINGLE | wxTR_DEFAULT_STYLE);
    auto* left = new wxBoxSizer(wxVERTICAL);
    left->Add(TextCtrl_Search, 0, wxEXPAND | wxRIGHT | wxBOTTOM, halfGap);
    left->Add(TreeCtrl_Navigator, 1, wxEXPAND | wxRIGHT, halfGap);
    Panel3->SetSizer(left);

    Panel1 = new wxPanel(SplitterWindow1);
    StaticText_Hint = new wxStaticText(Panel1, wxID_ANY, wxEmptyString);

    PanelVendor = new wxPanel(Panel1);
    StaticBitmap_VendorImage = new wxGenericStaticBitmap(PanelVendor, wxID_ANY, wxNullBitmap, wxDefaultPosition, wxDefaultSize, wxBORDER_NONE | wxFULL_REPAINT_ON_RESIZE);
    StaticBitmap_VendorImage->SetScaleMode(wxStaticBitmapBase::Scale_AspectFit);
    StaticBitmap_VendorImage->SetMinSize(FromDIP(wxSize(160, 100)));
    TextCtrl_VendorDetails = addDetails(PanelVendor);
    auto* vendorSizer = new wxBoxSizer(wxVERTICAL);
    vendorSizer->Add(StaticBitmap_VendorImage, 1, wxEXPAND | wxBOTTOM, halfGap);
    vendorSizer->Add(TextCtrl_VendorDetails, 1, wxEXPAND);
    HyperlinkCtrl_Website = addLink(PanelVendor, vendorSizer, _("Open the website"));
    HyperlinkCtrl_Facebook = addLink(PanelVendor, vendorSizer, _("Open the Facebook page"));
    PanelVendor->SetSizer(vendorSizer);

    Panel_Item = new wxPanel(Panel1);
    TextCtrl_ModelDetails = addDetails(Panel_Item);
    auto* itemSizer = new wxBoxSizer(wxVERTICAL);
    itemSizer->Add(TextCtrl_ModelDetails, 1, wxEXPAND);
    HyperlinkCtrl_WebLink = addLink(Panel_Item, itemSizer, _("Open the web page"));
    HyperlinkCtrl_VideoLink = addLink(Panel_Item, itemSizer, _("Watch the video"));
    HyperlinkCtrl_MusicLink = addLink(Panel_Item, itemSizer, _("Buy the music"));
    Panel_Item->SetSizer(itemSizer);

    auto* right = new wxBoxSizer(wxVERTICAL);
    right->Add(StaticText_Hint, 0, wxLEFT, halfGap);
    right->Add(PanelVendor, 1, wxEXPAND | wxLEFT, halfGap);
    right->Add(Panel_Item, 1, wxEXPAND | wxLEFT, halfGap);
    Panel1->SetSizer(right);
    SplitterWindow1->SplitVertically(Panel3, Panel1);

    auto* buttons = new wxStdDialogButtonSizer();
    Button_Download = new wxButton(this, wxID_ANY, _("Download"));
    Button_Download->SetDefault();
    buttons->SetAffirmativeButton(Button_Download);
    buttons->SetCancelButton(new wxButton(this, wxID_CLOSE));
    buttons->Realize();
    SetEscapeId(wxID_CLOSE);

    auto* sizer = new wxBoxSizer(wxVERTICAL);
    sizer->Add(SplitterWindow1, 1, wxEXPAND | wxALL, gap);
    sizer->Add(buttons, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, gap);
    SetSizer(sizer);

    TextCtrl_Search->Bind(wxEVT_TEXT, [this](wxCommandEvent&) { FillTree(); });
    TextCtrl_Search->Bind(wxEVT_SEARCH_CANCEL, [this](wxCommandEvent&) {
        TextCtrl_Search->ChangeValue(wxEmptyString);
        FillTree();
    });
    TreeCtrl_Navigator->Bind(wxEVT_TREE_ITEM_ACTIVATED, &VendorMusicDialog::OnTreeCtrl_NavigatorItemActivated, this);
    TreeCtrl_Navigator->Bind(wxEVT_TREE_SEL_CHANGED, &VendorMusicDialog::OnTreeCtrl_NavigatorSelectionChanged, this);
    Button_Download->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { DownloadSelected(); });

    spdlog::debug("File cache size: {}", GetCache().size());

    ShowDetails(nullptr);
    ValidateWindow();

    SetMinSize(FromDIP(wxSize(500, 360)));
    wxSize size = FromDIP(wxSize(780, 540));
    size.DecTo(wxDisplay(this).GetClientArea().GetSize());
    SetSize(size);
    Layout();
    SplitterWindow1->SetSashPosition(FromDIP(390));
    CenterOnParent();
    TextCtrl_Search->SetFocus();
}

bool VendorMusicDialog::DlgInit(std::string hash, std::string showFolder)
{
    _showFolder = showFolder;
    _hash = hash;
    return LoadTree();
}

void VendorMusicDialog::ShowDetails(wxWindow* panel)
{
    const bool nothingFound = !_vendors.empty() && TreeCtrl_Navigator->GetCount() <= 1;
    StaticText_Hint->SetLabel(nothingFound ? _("Nothing found. Try another search.") : _("Choose a sequence or lyrics to see the details here."));
    StaticText_Hint->Show(panel == nullptr);
    PanelVendor->Show(panel == PanelVendor);
    Panel_Item->Show(panel == Panel_Item);
    Panel1->Layout();
}

pugi::xml_document* VendorMusicDialog::GetXMLFromURL(wxURI url, std::string& filename) const
{
    filename = "";
    wxFileName fn = wxFileName(VendorMusicDialog::GetCache().GetFile(url.BuildURI().ToStdString(), CACHEFOR::CACHETIME_SESSION));
    if (fn.Exists()) {
        filename = fn.GetFullPath();
        auto doc = new pugi::xml_document();
        if (!doc->load_file(fn.GetFullPath().mb_str())) {
            delete doc;
            return nullptr;
        }
        return doc;
    }

    return nullptr;
}

bool VendorMusicDialog::LoadTree()
{
    wxProgressDialog prog(GetTitle(), _("Loading the lists of sequences and lyrics..."), 100, GetParent(), wxPD_APP_MODAL | wxPD_AUTO_HIDE);
    prog.Pulse();

    const std::string vendorlink = "https://raw.githubusercontent.com/xLightsSequencer/xLights/master/download/xlights_vendors.xml";
    //const std::string vendorlink = "http://127.0.0.1:3000/xlights_vendors.xml";

    std::string filename;
    pugi::xml_document* vd = GetXMLFromURL(wxURI(vendorlink), filename);
    if (vd != nullptr && vd->document_element()) {
        pugi::xml_node root = vd->document_element();

        for (pugi::xml_node v = root.first_child(); v; v = v.next_sibling()) {
            if (::Lower(v.name()) == "musicvendor") {
                int max = -1;
                std::string url = "";

                for (pugi::xml_node link = v.first_child(); link; link = link.next_sibling()) {
                    if (::Lower(link.name()) == "link") {
                        url = link.text().get();
                    } else if (::Lower(link.name()) == "maxitems") {
                        max = link.text().as_int();
                    }
                }

                if (url != "") {
                    prog.Pulse();
                    std::string vfilename;
                    pugi::xml_document* d = GetXMLFromURL(wxURI(url), vfilename);
                    if (d != nullptr) {
                        MSLVendor* mv = new MSLVendor(*d, max, &VendorMusicDialog::GetCache());
                        _vendors.push_back(mv);
                        delete d;
                    }
                }
            }
        }
    }
    if (vd != nullptr) {
        delete vd;
    }

    prog.Update(100);
    FillTree();

    // With a hash, only what belongs to that song counts.
    return _hash == "" ? !_vendors.empty() : TreeCtrl_Navigator->GetCount() > 1;
}

void VendorMusicDialog::FillTree()
{
    _filling = true;
    TreeCtrl_Navigator->Freeze();
    TreeCtrl_Navigator->UnselectAll(); // on Windows, deleting a selected item takes the focus from the search box
    TreeCtrl_Navigator->DeleteAllItems();
    wxTreeItemId root = TreeCtrl_Navigator->AddRoot("Vendors");
    for (const auto& it : _vendors) {
        wxTreeItemId v = TreeCtrl_Navigator->AppendItem(root, it->_name, -1, -1, new MSLVendorTreeItemData(it));
        if (_hash == "") {
            AddHierachy(v, it, it->_categories);
        } else {
            AddSequenceLyrics(v, it->GetSequenceLyrics(_hash), true);
        }
        if (TreeCtrl_Navigator->HasChildren(v)) {
            TreeCtrl_Navigator->Expand(v);
        } else if (_hash != "" || !TextCtrl_Search->IsEmpty()) {
            TreeCtrl_Navigator->Delete(v);
        }
    }
    if (!TextCtrl_Search->IsEmpty()) {
        TreeCtrl_Navigator->ExpandAll();
    }
    TreeCtrl_Navigator->Thaw();
    _filling = false;

    ShowDetails(nullptr);
    ValidateWindow();
}

void VendorMusicDialog::AddHierachy(wxTreeItemId id, MSLVendor* vendor, std::list<MSLVendorCategory*> categories)
{
    for (const auto& it : categories) {
        wxTreeItemId tid = TreeCtrl_Navigator->AppendItem(id, it->_name, -1, -1, new MSLCategoryTreeItemData(it));
        AddHierachy(tid, vendor, it->_categories);
        TreeCtrl_Navigator->Expand(tid);
        AddSequenceLyrics(tid, vendor->GetSequenceLyricsForCategory(it->_id), false);
        if (!TreeCtrl_Navigator->HasChildren(tid)) {
            TreeCtrl_Navigator->Delete(tid);
        }
    }
}

void VendorMusicDialog::AddSequenceLyrics(wxTreeItemId v, const std::list<MSLSequenceLyric*>& items, bool typeOnly)
{
    const wxFilterQuery query(TextCtrl_Search->GetValue());
    for (const auto& it : items) {
        std::string label = it->_title;
        if (label != "") {
            label += " - ";
        }
        if (it->_artist != "") {
            label += it->_artist;
            label += " - ";
        }
        label += it->GetType();
        if (query.Matches(label + " " + it->_creator)) {
            TreeCtrl_Navigator->AppendItem(v, typeOnly ? it->GetType() : label, -1, -1, new MSLSequenceLyricTreeItemData(it));
        }
    }
}

VendorMusicDialog::~VendorMusicDialog()
{
    GetCache().Save();

    // On Windows a tree with items reports a changed selection while it is destroyed, when the data is gone.
    _filling = true;
    TreeCtrl_Navigator->UnselectAll();
    TreeCtrl_Navigator->DeleteAllItems();

    for (const auto& it : _vendors) {
        delete it;
    }
}

MSLSequenceLyric* VendorMusicDialog::GetSelectedSequenceLyric() const
{
    const wxTreeItemId selected = TreeCtrl_Navigator->GetSelection();
    auto* data = selected.IsOk() ? dynamic_cast<MSLSequenceLyricTreeItemData*>(TreeCtrl_Navigator->GetItemData(selected)) : nullptr;
    return data == nullptr ? nullptr : data->GetSequenceLyric();
}

// The dialog stays open so the user can download several items.
void VendorMusicDialog::DownloadSelected()
{
    auto* doc = GetSelectedSequenceLyric();
    if (doc == nullptr) {
        return;
    }
    std::string filename;
    {
        wxBusyCursor busy;
        filename = doc->Download(xLightsFrame::CurrentDir);
    }
    if (filename == "") {
        wxMessageBox(_("The file could not be downloaded. Try again later or choose another one."), GetTitle(), wxOK | wxICON_WARNING, this);
        return;
    }
    wxMessageBox(wxString::Format(_("Saved in the show folder as:\n%s"), filename), GetTitle(), wxOK | wxICON_INFORMATION, this);
}

void VendorMusicDialog::OnTreeCtrl_NavigatorItemActivated(wxTreeEvent& event)
{
    ValidateWindow();
    if (Button_Download->IsEnabled()) {
        DownloadSelected();
    } else {
        event.Skip();
    }
}

void VendorMusicDialog::OnTreeCtrl_NavigatorSelectionChanged(wxTreeEvent& event)
{
    static bool busy = false;

    if (busy || _filling) {
        return;
    }

    // Because this code triggers a web download this function can be re-entered and this is not good
    busy = true;

    wxTreeItemId startid = TreeCtrl_Navigator->GetSelection();

    SetCursor(wxCURSOR_WAIT);

    wxWindow* shown = nullptr;
    if (TreeCtrl_Navigator->GetSelection().IsOk()) {
        wxTreeItemData* tid = TreeCtrl_Navigator->GetItemData(startid);

        if (tid != nullptr) {
            std::string type = ((MSLVendorBaseTreeItemData*)tid)->GetType();

            if (type == "Vendor") {
                PopulateVendorPanel(((MSLVendorTreeItemData*)tid)->GetVendor());
                shown = PanelVendor;
            } else if (type == "SequenceLyric") {
                PopulateSequenceLyricPanel(((MSLSequenceLyricTreeItemData*)tid)->GetSequenceLyric());
                shown = Panel_Item;
            } else {
                PopulateVendorPanel(((MSLCategoryTreeItemData*)tid)->GetCategory()->GetVendor());
                shown = PanelVendor;
            }
        }
    }
    ShowDetails(shown);

    ValidateWindow();

    SetCursor(wxCURSOR_DEFAULT);

    busy = false;

    if (startid != TreeCtrl_Navigator->GetSelection()) {
        // selection changed while we were processing so lets try again
        wxPostEvent(TreeCtrl_Navigator, event);
    }
}

void VendorMusicDialog::ValidateWindow()
{
    const auto* selected = GetSelectedSequenceLyric();
    Button_Download->Enable(selected != nullptr && selected->_download.BuildURI() != "");
}

void VendorMusicDialog::PopulateVendorPanel(MSLVendor* vendor)
{
    const bool hasLogo = vendor->_logoFile.FileExists() && _vendorImage.LoadFile(vendor->_logoFile.GetFullPath());
    StaticBitmap_VendorImage->Show(hasLogo);
    if (hasLogo) {
        LoadImage(StaticBitmap_VendorImage, &_vendorImage);
    }

    TextCtrl_VendorDetails->SetValue(vendor->GetDescription());
    ShowLink(HyperlinkCtrl_Facebook, vendor->_facebook.BuildURI());
    ShowLink(HyperlinkCtrl_Website, vendor->_website.BuildURI());
    PanelVendor->Layout();
}

void VendorMusicDialog::LoadImage(wxGenericStaticBitmap* sb, wxImage* image) const
{
    if (image->GetWidth() == 0 || image->GetHeight() == 0)
        return;

    sb->SetBitmap(wxBitmap(*image));
    sb->GetParent()->Layout();
}

void VendorMusicDialog::PopulateSequenceLyricPanel(MSLSequenceLyric* msl)
{
    TextCtrl_ModelDetails->SetValue(msl->GetDescription());
    ShowLink(HyperlinkCtrl_WebLink, msl->_webpage.BuildURI());
    ShowLink(HyperlinkCtrl_VideoLink, msl->_video.BuildURI());
    ShowLink(HyperlinkCtrl_MusicLink, msl->_music.BuildURI());
    Panel_Item->Layout();
}
