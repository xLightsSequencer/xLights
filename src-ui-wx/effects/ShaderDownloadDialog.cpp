/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "xLightsMain.h"
#include "ShaderDownloadDialog.h"

#include <wx/wx.h>
#include <wx/msgdlg.h>
#include <wx/stopwatch.h>
#include <wx/progdlg.h>
#include <wx/dir.h>
#include <wx/display.h>
#include <wx/generic/statbmpg.h>
#include <wx/hyperlink.h>
#include <wx/splitter.h>
#include <wx/srchctrl.h>
#include <wx/zipstrm.h>
#include <wx/wfstream.h>
#include <wx/dir.h>
#include "CachedFileDownloader.h"
#include "UtilFunctions.h"
#include "shared/utils/wxFilterQuery.h"
#include "shared/utils/wxUtilities.h"
#include "utils/ExternalHooks.h"
#include <log.h>

#include "utils/CurlManager.h"
#undef min
#undef max


class MShader
{
    std::string _webpage = "";
    std::string _download = "";

public:
    static std::string __downloadPattern;
    static std::string __webpagePattern;
    std::string _id = "";
    std::string _name = "";
    std::string _fsFile = "";
    int _rating = 0;
    std::string _imageURL = "";
    std::string _imageFile = "";
    std::string _comment = "";

    std::string GetDownload()
    {
        if (__downloadPattern != "" && _id != "") {
            wxString s(__downloadPattern);
            s.Replace("{id}", _id);
            return s.ToStdString();
        }
        return _download;
    }

    std::string GetWebpage()
    {
        if (__webpagePattern != "" && _id != "") {
            wxString s(__webpagePattern);
            s.Replace("{id}", _id);
            return s.ToStdString();
        }
        return _webpage;
    }

    MShader(pugi::xml_node n)
    {
        for (pugi::xml_node l = n.first_child(); l; l = l.next_sibling()) {
            std::string nn = l.name();
            std::transform(nn.begin(), nn.end(), nn.begin(), ::tolower);
            if (nn == "name") {
                _name = l.text().get();
            }
            else if (nn == "link") {
                _webpage = l.text().get();
            }
            else if (nn == "download") {
                _download = l.text().get();
            }
            else if (nn == "image") {
                _imageURL = l.text().get();
            }
            else if (nn == "id") {
                _id = l.text().get();
            }
            else if (nn == "rating") {
                _rating = l.text().as_int();
            }
            else if (nn == "comment") {
                _comment = l.text().get();
            }
            else {
                wxASSERT(false);
            }
        }
    }

    virtual ~MShader()
    {
    }

    void DownloadImages()
    {
        if (_imageURL != "") {
            _imageFile = ShaderDownloadDialog::GetCache().GetFile(_imageURL, CACHEFOR::CACHETIME_LONG, "jpg");
        }
    }

    std::string ExtractFSFromZip(const std::string& zipFile)
    {
        std::string fn;

        wxFileInputStream fin(zipFile);
        wxZipInputStream zin(fin);
        wxZipEntry* ent = zin.GetNextEntry();
        while (ent != nullptr) {
            if (wxFileName(ent->GetName()).GetExt().Lower() == "fs") {
                fn = xLightsFrame::CurrentDir + "/Shaders/" + ent->GetName();
                wxFileOutputStream fout(fn);
                zin.Read(fout);
                return fn;
            }
            ent = zin.GetNextEntry();
        }

        return "";
    }

    void DownloadFS()
    {
        if (xLightsFrame::CurrentDir == "") {
            return;
        }

        auto download = GetDownload();

        if (download != "") {
            // make sure the shaders folder is there
            wxMkDir(xLightsFrame::CurrentDir + "/Shaders", wxS_DIR_DEFAULT);
            std::string fn = xLightsFrame::CurrentDir + "/Shaders/" + _name + ".fs";
            if (CurlManager::HTTPSGetFile(download, fn)) {
                wxFile f;
                if (f.Open(fn)) {
                    char token[3];
                    memset(token, 0x00, sizeof(token));
                    f.Read(token, sizeof(token) - 1);
                    f.Close();
                    if (strcmp(token, "PK") == 0) {
                        wxRenameFile(fn, xLightsFrame::CurrentDir + "/Shaders/" + _name + ".zip", true);
                        fn = ExtractFSFromZip(xLightsFrame::CurrentDir + "/Shaders/" + _name + ".zip");
                    }
                    else if (strcmp(token, "<!") == 0) {
                        wxRemoveFile(fn);
                        fn = "";
                        spdlog::debug("Shader file download failed and returned a non fs file.");
                    }
                    else if (strcmp(token, "{\\\"")) {
                        wxString newFile = xLightsFrame::CurrentDir + "/Shaders/" + _name + ".json";
                        wxRenameFile(fn, newFile, true);

                        wxFile ff(newFile);
                        if (!ff.IsOpened()) {
                            wxRemoveFile(fn);
                            fn = "";
                            spdlog::debug("Shader file download failed load fs file.");
                        }
                        else {
                            wxString json;
                            ff.ReadAll(&json);
                            ff.Close();

                            try {
                                nlohmann::json root = nlohmann::json::parse(json.ToStdString());
                                auto shader = root["rawFragmentSource"].get<std::string>();

                                wxFile fff(fn, wxFile::OpenMode::write);
                                if (fff.IsOpened()) {
                                    fff.Write(shader);
                                    fff.Close();
                                } else {
                                    spdlog::debug("Shader file download failed load to create fs file.");
                                }
                            } catch (std::exception& e) {
                                wxRemoveFile(fn);
                                fn = "";
                                spdlog::debug("Shader file download failed load fs file. Error: {}, JSON: {}", 
                                    e.what(), json.ToStdString().c_str());
                                return;
                            }
                        }
                    }
                    else {
                        wxRemoveFile(fn);
                        fn = "";
                        spdlog::debug("Shader file download failed and returned a non fs file.");
                    }
                }

                _fsFile = fn;
            }
        }
    }
};

std::string MShader::__downloadPattern;
std::string MShader::__webpagePattern;

class ShaderTreeItemData : public wxTreeItemData
{
public:
    ShaderTreeItemData(MShader* shader) : _shader(shader) { }
    MShader* GetShader() const { return _shader; }

private:
    MShader* _shader;
};

ShaderDownloadDialog::ShaderDownloadDialog(wxWindow* parent) :
    wxDialog(parent, wxID_ANY, _("Download a Shader"), wxDefaultPosition, wxDefaultSize, wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER | wxMAXIMIZE_BOX)
{
    const int gap = FromDIP(10);
    const int halfGap = FromDIP(5);

    SplitterWindow1 = new wxSplitterWindow(this, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxSP_3DSASH | wxSP_LIVE_UPDATE);
    SplitterWindow1->SetMinimumPaneSize(FromDIP(200));

    Panel3 = new wxPanel(SplitterWindow1);
    SearchCtrl_Filter = new wxSearchCtrl(Panel3, wxID_ANY);
    SearchCtrl_Filter->SetDescriptiveText(_("Search shaders"));
    SearchCtrl_Filter->ShowCancelButton(true);
    TreeCtrl_Navigator = new wxTreeCtrl(Panel3, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxTR_FULL_ROW_HIGHLIGHT | wxTR_HIDE_ROOT | wxTR_NO_LINES | wxTR_SINGLE);
    auto* left = new wxBoxSizer(wxVERTICAL);
    left->Add(SearchCtrl_Filter, 0, wxEXPAND | wxRIGHT | wxBOTTOM, halfGap);
    left->Add(TreeCtrl_Navigator, 1, wxEXPAND | wxRIGHT, halfGap);
    left->Add(new wxStaticText(Panel3, wxID_ANY, _("Find more shaders on these websites")), 0, wxTOP, gap);
    for (const char* site : { "interactiveshaderformat.com", "shadertoy.com", "glslsandbox.com" }) {
        auto* link = new wxHyperlinkCtrl(Panel3, wxID_ANY, site, wxString("https://") + site);
        SetLinkColours(link);
        left->Add(link, 0, wxTOP, halfGap);
    }
    Panel3->SetSizer(left);

    Panel1 = new wxPanel(SplitterWindow1);
    StaticText_Hint = new wxStaticText(Panel1, wxID_ANY, _("Choose a shader to see it here."));
    StaticText_Name = new wxStaticText(Panel1, wxID_ANY, wxEmptyString, wxDefaultPosition, wxDefaultSize, wxST_ELLIPSIZE_END | wxST_NO_AUTORESIZE);
    StaticText_Name->SetFont(StaticText_Name->GetFont().Bold());
    StaticText_Rating = new wxStaticText(Panel1, wxID_ANY, wxEmptyString);
    HyperlinkCtrl_Website = new wxHyperlinkCtrl(Panel1, wxID_ANY, _("Open the web page"), "https://xlights.org");
    SetLinkColours(HyperlinkCtrl_Website);
    StaticBitmap_VendorImage = new wxGenericStaticBitmap(Panel1, wxID_ANY, wxNullBitmap, wxDefaultPosition, wxDefaultSize, wxBORDER_NONE | wxFULL_REPAINT_ON_RESIZE);
    StaticBitmap_VendorImage->SetScaleMode(wxStaticBitmapBase::Scale_AspectFit);
    StaticBitmap_VendorImage->SetMinSize(FromDIP(wxSize(160, 100)));
    auto* right = new wxBoxSizer(wxVERTICAL);
    right->Add(StaticText_Hint, 0, wxLEFT | wxBOTTOM, halfGap);
    right->Add(StaticText_Name, 0, wxEXPAND | wxLEFT | wxBOTTOM, halfGap);
    right->Add(StaticText_Rating, 0, wxLEFT | wxBOTTOM, halfGap);
    right->Add(HyperlinkCtrl_Website, 0, wxLEFT | wxBOTTOM, halfGap);
    right->Add(StaticBitmap_VendorImage, 1, wxEXPAND | wxLEFT | wxTOP, halfGap);
    Panel1->SetSizer(right);
    SplitterWindow1->SplitVertically(Panel3, Panel1);

    auto* buttons = new wxStdDialogButtonSizer();
    Button_Download = new wxButton(this, wxID_OK, _("Download"));
    Button_Download->SetDefault();
    buttons->AddButton(Button_Download);
    buttons->AddButton(new wxButton(this, wxID_CANCEL));
    buttons->Realize();

    auto* sizer = new wxBoxSizer(wxVERTICAL);
    sizer->Add(SplitterWindow1, 1, wxEXPAND | wxALL, gap);
    sizer->Add(buttons, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, gap);
    SetSizer(sizer);

    auto applyFilter = [this]() {
        FillTree();
        PopulateShaderPanel(nullptr);
        ValidateWindow();
    };
    SearchCtrl_Filter->Bind(wxEVT_TEXT, [applyFilter](wxCommandEvent&) { applyFilter(); });
    SearchCtrl_Filter->Bind(wxEVT_SEARCH_CANCEL, [this, applyFilter](wxCommandEvent&) {
        SearchCtrl_Filter->ChangeValue(wxEmptyString);
        applyFilter();
    });
    TreeCtrl_Navigator->Bind(wxEVT_TREE_ITEM_ACTIVATED, &ShaderDownloadDialog::OnTreeCtrl_NavigatorItemActivated, this);
    TreeCtrl_Navigator->Bind(wxEVT_TREE_SEL_CHANGED, &ShaderDownloadDialog::OnTreeCtrl_NavigatorSelectionChanged, this);
    Button_Download->Bind(wxEVT_BUTTON, &ShaderDownloadDialog::OnButton_DownloadClick, this);

    PopulateShaderPanel(nullptr);
    ValidateWindow();

    SetMinSize(FromDIP(wxSize(500, 360)));
    wxSize size = FromDIP(wxSize(760, 520));
    size.DecTo(wxDisplay(this).GetClientArea().GetSize());
    SetSize(size);
    Layout();
    SplitterWindow1->SetSashPosition(FromDIP(280));
    CenterOnParent();
    SearchCtrl_Filter->SetFocus();
}

bool ShaderDownloadDialog::DlgInit(wxProgressDialog* prog, int low, int high)
{
    if (LoadTree(prog, low, high))
    {
        ValidateWindow();
        return true;
    }

    return false;
}

pugi::xml_document* ShaderDownloadDialog::GetXMLFromURL(wxURI url, std::string& filename, wxProgressDialog* prog, int low, int high) const
{
    filename = "";
    std::function<bool(int)> progressFn;
    if (prog) {
        progressFn = [prog](int value) -> bool { return prog->Update(value); };
    }
    wxFileName fn = wxFileName(ShaderDownloadDialog::GetCache().GetFile(url.BuildURI().ToStdString(), CACHEFOR::CACHETIME_SESSION, "", progressFn, low, high));
    if (FileExists(fn))
    {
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

bool ShaderDownloadDialog::LoadTree(wxProgressDialog* prog, int low, int high)
{
    const std::string shaderlink = "https://raw.githubusercontent.com/xLightsSequencer/xLights/master/download/shaders.xml";

    bool rc = true;
    std::string filename;
    pugi::xml_document* vd = GetXMLFromURL(wxURI(shaderlink), filename, prog, low, high);
    if (vd != nullptr && vd->document_element())
    {
        pugi::xml_node root = vd->document_element();

        for (pugi::xml_node v = root.first_child(); v; v = v.next_sibling())
        {
            std::string vname = v.name();
            std::transform(vname.begin(), vname.end(), vname.begin(), ::tolower);
            if (vname == "shader")
            {
                _shaders.push_back(new MShader(v));
            }
            else if (vname == "downloadmaster")
            {
                MShader::__downloadPattern = v.text().get();
            }
            else if (vname == "linkmaster")
            {
                MShader::__webpagePattern = v.text().get();
            }
        }
    }
    if (vd != nullptr)
    {
        delete vd;
    }

    FillTree();
    if (_shaders.empty())
    {
        DisplayError("Unable to retrieve any shader information", this);
        rc = false;
    }

    return rc;
}

void ShaderDownloadDialog::FillTree()
{
    const wxFilterQuery filter(SearchCtrl_Filter->GetValue());

    _filling = true;
    TreeCtrl_Navigator->Freeze();
    TreeCtrl_Navigator->DeleteAllItems();
    wxTreeItemId root = TreeCtrl_Navigator->AddRoot("Shaders");
    for (const auto& it : _shaders)
    {
        if (filter.Matches(it->_name))
        {
            TreeCtrl_Navigator->AppendItem(root, it->_name, -1, -1, new ShaderTreeItemData(it));
        }
    }
    TreeCtrl_Navigator->SortChildren(root);
    wxTreeItemIdValue cookie;
    const wxTreeItemId first = TreeCtrl_Navigator->GetFirstChild(root, cookie);
    if (first.IsOk())
    {
        TreeCtrl_Navigator->EnsureVisible(first);
    }
    StaticText_Hint->SetLabel(first.IsOk() || _shaders.empty() ? _("Choose a shader to see it here.") : _("No shaders found. Try another search."));
    TreeCtrl_Navigator->Thaw();
    _filling = false;
}

ShaderDownloadDialog::~ShaderDownloadDialog()
{
    GetCache().Save();

    for (const auto& it : _shaders)
    {
        delete it;
    }
}

void ShaderDownloadDialog::OnTreeCtrl_NavigatorItemActivated(wxTreeEvent& event)
{
    if (DoDownload(event.GetItem()))
    {
        EndDialog(wxID_OK);
    }
}

void ShaderDownloadDialog::OnTreeCtrl_NavigatorSelectionChanged(wxTreeEvent& event)
{
    static bool busy = false;

    if (busy || _filling)
    {
        return;
    }

    // Because this code triggers a web download this function can be re-entered and this is not good
    busy = true;

    wxTreeItemId startid = TreeCtrl_Navigator->GetSelection();

    SetCursor(wxCURSOR_WAIT);

    if (TreeCtrl_Navigator->GetSelection().IsOk())
    {
        wxTreeItemData* tid = TreeCtrl_Navigator->GetItemData(startid);

        if (tid != nullptr)
        {
            if (tid == TreeCtrl_Navigator->GetRootItem())
            {
                PopulateShaderPanel(nullptr);
            }
            else
            {
                PopulateShaderPanel(((ShaderTreeItemData*)tid)->GetShader());
            }
            TreeCtrl_Navigator->SetFocus();
        }
    }
    else
    {
        PopulateShaderPanel(nullptr);
    }

    ValidateWindow();

    SetCursor(wxCURSOR_DEFAULT);

    busy = false;

    if (startid != TreeCtrl_Navigator->GetSelection())
    {
        // selection changed while we were processing so lets try again
        wxPostEvent(this, event);
    }
}

void ShaderDownloadDialog::ValidateWindow()
{
    const wxTreeItemId selected = TreeCtrl_Navigator->GetSelection();
    auto* data = selected.IsOk() ? dynamic_cast<ShaderTreeItemData*>(TreeCtrl_Navigator->GetItemData(selected)) : nullptr;
    Button_Download->Enable(data != nullptr && data->GetShader()->GetDownload() != "");
}

void ShaderDownloadDialog::PopulateShaderPanel(MShader* shader)
{
    wxLogNull logNo; //kludge: avoid error message when trying to load image

    StaticText_Hint->Show(shader == nullptr);
    StaticText_Name->Show(shader != nullptr);
    if (shader == nullptr)
    {
        StaticBitmap_VendorImage->Hide();
        StaticText_Rating->Hide();
        HyperlinkCtrl_Website->Hide();
        Panel1->Layout();
        return;
    }

    shader->DownloadImages();
    bool hasImage = false;
    if (FileExists(shader->_imageFile))
    {
        if (_shaderImage.LoadFile(shader->_imageFile) && _shaderImage.IsOk())
        {
            StaticBitmap_VendorImage->SetBitmap(wxBitmap(_shaderImage));
            hasImage = true;
        }
        else
        {
            wxRemoveFile(shader->_imageFile);
            shader->_imageFile = "";
        }
    }
    StaticBitmap_VendorImage->Show(hasImage);

    StaticText_Name->SetLabelText(shader->_name);
    StaticText_Rating->SetLabel(wxString::Format(_("Rating: %d of 5"), shader->_rating));
    StaticText_Rating->Show(shader->_rating != 0);

    ShowLink(HyperlinkCtrl_Website, shader->GetWebpage());

    Panel1->Layout();
    Panel1->Refresh();
}

void ShaderDownloadDialog::OnButton_DownloadClick(wxCommandEvent& event)
{
    if (TreeCtrl_Navigator->GetSelection().IsOk() && DoDownload(TreeCtrl_Navigator->GetSelection()))
    {
        EndDialog(wxID_OK);
    }
}

bool ShaderDownloadDialog::DoDownload(const wxTreeItemId& treeitem)
{
    wxTreeItemData* tid = TreeCtrl_Navigator->GetItemData(treeitem);
    if (tid == nullptr)
    {
        return false;
    }
    auto* shader = ((ShaderTreeItemData*)tid)->GetShader();
    {
        wxBusyCursor busy;
        shader->DownloadFS();
    }
    if (shader->_fsFile.empty())
    {
        wxMessageBox(xLightsFrame::CurrentDir == "" ? _("Choose a show folder first. The shader is saved in it.")
                                                    : _("This shader could not be downloaded. Try again later or choose another one."),
                     _("Download a Shader"), wxOK | wxICON_WARNING, this);
        return false;
    }
    _shaderFile = shader->_fsFile;
    return true;
}
