/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "MatrixFaceDownloadDialog.h"

// The xml file that has the list of faces is held https://raw.githubusercontent.com/xLightsSequencer/xLights/master/download/xlights_faces.xml
// 
// The file format is a zip file containing the following:
//
// xxx.zip
//     xxx_AI_eo.png
//     xxx_E_eo.png
//     xxx_etc_eo.png
//     xxx_FV_eo.xml
//     xxx_L_eo.png
//     xxx_MBP_eo.png
//     xxx_O_eo.png
//     xxx_REST_ec.png
//     xxx_REST_eo.png
//     xxx_U_eo.png
//     xxx_WQ_eo.png
//
// You also need a xxx.png file to preview the face ... this is typically the xxx_AI_EO.png file renamed

#include <wx/button.h>
#include <wx/checkbox.h>
#include <wx/display.h>
#include <wx/generic/statbmpg.h>
#include <wx/intl.h>
#include <wx/msgdlg.h>
#include <wx/panel.h>
#include <wx/sizer.h>
#include <wx/splitter.h>
#include <wx/srchctrl.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>
#include <wx/utils.h>
#include <wx/stopwatch.h>
#include "CachedFileDownloader.h"
#include <wx/log.h>
#include <log.h>
#include "UtilFunctions.h"
#include "shared/utils/wxUtilities.h"
#include "shared/utils/wxFilterQuery.h"
#include "utils/ExternalHooks.h"

CachedFileDownloader& MatrixFaceDownloadDialog::GetCache() {
    return CachedFileDownloader::GetDefaultCache();
}

class MFace
{
public:
    wxURI _image;
    wxFileName _imageFile;
    std::string _name;
    std::string _description;
    std::string _artist;
    std::string _copyright;
    std::string _notes;
    wxURI _faceLink;
    wxFileName _faceFile;
    std::string _id;
    std::list<std::string> _categoryIds;
    int _width;
    int _height;
    int _minwidth;
    int _minheight;

    ~MFace()
    {
    }

    void DownloadImages()
    {
		std::string fn = MatrixFaceDownloadDialog::GetCache().GetFile(_image.BuildURI().ToStdString(), CACHEFOR::CACHETIME_LONG);
		if (fn != "")
		{
			_imageFile = wxFileName(fn);
		}
    }

    bool IsMinimumSizeOK(int width, int height) const
    {
        if (_minheight <= 0 && _minwidth <= 0) return true;
        if (width <= 0 && height <= 0) return true;

        bool ok = true;
        if (ok && width > 0 && _minwidth > 0)
        {
            ok = width >= _minwidth;
        }

        if (ok && height > 0 && _minheight > 0)
        {
            ok = height >= _minheight;
        }

        return ok;
    }

    MFace(pugi::xml_node n)
    {
        // static 

        _width = -1;
		_height = -1;
		_minwidth = -1;
		_minheight = -1;

        for (pugi::xml_node l = n.first_child(); l; l = l.next_sibling())
        {
            if (l.type() != pugi::node_comment)
            {
                std::string nn = ::Lower(l.name());
                if (nn == "name")
                {
                    _name = l.text().get();
                }
                else if (nn == "description")
                {
                    _description = l.text().get();
                }
                else if (nn == "artist")
                {
                    _artist = l.text().get();
                }
                else if (nn == "copyright")
                {
                    _copyright = l.text().get();
                }
                else if (nn == "facelink")
                {
                    _faceLink = wxURI(l.text().get());
                }
                else if (nn == "faceimage")
                {
                    _image = wxURI(l.text().get());
                }
                else if (nn == "id")
                {
                    _id = l.text().get();
                    //logger_base.debug("Face id %s", (const char *)_id.c_str());
                }
                else if (nn == "categoryid")
                {
                    _categoryIds.push_back(l.text().get());
                }
                else if (nn == "width")
                {
                    _width = l.text().as_int();
                }
                else if (nn == "height")
                {
                    _height = l.text().as_int();
                }
                else if (nn == "minwidth")
                {
                    _minwidth = l.text().as_int();
                }
                else if (nn == "minheight")
                {
                    _minheight = l.text().as_int();
                }
                else if (nn == "notes")
                {
                    _notes = l.text().get();
                }
                else
                {
                    wxASSERT(false);
                }
            }
        }
    }

	bool InCategory(std::string category)
    {
        for (auto it = _categoryIds.begin(); it != _categoryIds.end(); ++it)
        {
            if (*it == category) return true;
        }

        return false;
    }

    std::string GetDescription() const
    {
        std::string desc;

        if (_name != "")
        {
            desc += "Name: " + _name + "\n";
        }
        if (_description != "")
        {
            desc += "Description: " + _description + "\n";
        }
        if (_artist != "")
        {
            desc += "Artist: " + _artist + "\n";
        }
        if (_copyright != "")
        {
            desc += "Copyright: " + _copyright + "\n";
        }
		if (_width > 0)
		{
			desc += "Width: " + wxString::Format("%d", _width) + "\n";
		}
		if (_height > 0)
		{
			desc += "Height: " + wxString::Format("%d", _height) + "\n";
		}
		if (_minwidth > 0)
		{
			desc += "Minimum width: " + wxString::Format("%d", _minwidth) + "\n";
		}
		if (_minheight > 0)
		{
			desc += "Minimum height: " + wxString::Format("%d", _minheight) + "\n";
		}
        if (_notes != "")
        {
            desc += "\n" + _notes + "\n";
        }

        return desc;
    }

    void DownloadFace()
    {
        if (!FileExists(_faceFile))
        {
            _faceFile = MatrixFaceDownloadDialog::GetCache().GetFile(_faceLink.BuildURI().ToStdString(), CACHEFOR::CACHETIME_LONG);
        }
    }
};

class MFaceCategory
{
    void ParseCategories(pugi::xml_node n)
    {
        for (pugi::xml_node l = n.first_child(); l; l = l.next_sibling())
        {
            std::string nn = ::Lower(l.name());
            if (nn == "category")
            {
                _categories.push_back(new MFaceCategory(l, this));
            }
        }
    }

    public:
        std::string _id;
        std::string _name;
        MFaceCategory* _parent;
        std::list<MFaceCategory*> _categories;

    std::string GetPath() const
    {
        if (_parent != nullptr)
        {
            return _parent->GetPath() + "/" + _name;
        }
        else
        {
            return _name;
        }
    }

    MFaceCategory(pugi::xml_node n, MFaceCategory* parent)
    {
        _parent = parent;
        for (pugi::xml_node e = n.first_child(); e; e = e.next_sibling())
        {
            std::string nn = ::Lower(e.name());
            if (nn == "id")
            {
                _id = e.text().get();
            }
            else if (nn == "name")
            {
                _name = e.text().get();
            }
            else if (nn == "categories")
            {
                ParseCategories(e);
            }
            else
            {
                wxASSERT(false);
            }
        }
    }
    virtual ~MFaceCategory()
    {
        for (auto it = _categories.begin(); it != _categories.end(); ++it)
        {
            delete *it;
        }
    }
};

class FaceBaseTreeItemData : public wxTreeItemData
{
public:
    FaceBaseTreeItemData(std::string type) : _type(type) { }

    std::string GetType() const { return _type; }

private:
    std::string _type;
};

class FCategoryTreeItemData : public FaceBaseTreeItemData
{
public:
    FCategoryTreeItemData(MFaceCategory* category) : FaceBaseTreeItemData("Category"), _category(category) { }

    MFaceCategory* GetCategory() const { return _category; }

private:
    MFaceCategory * _category;
};

class MFaceTreeItemData : public FaceBaseTreeItemData
{
public:
    MFaceTreeItemData(MFace* face) : FaceBaseTreeItemData("Face"), _face(face) { }

    MFace* GetFace() const { return _face; }

private:
    MFace * _face;
};

MatrixFaceDownloadDialog::MatrixFaceDownloadDialog(wxWindow* parent) :
    wxDialog(parent, wxID_ANY, _("Download a Matrix Face"), wxDefaultPosition, wxDefaultSize, wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER | wxMAXIMIZE_BOX)
{
    const int gap = FromDIP(10);
    const int halfGap = FromDIP(5);

    SplitterWindow1 = new wxSplitterWindow(this, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxSP_3DSASH | wxSP_LIVE_UPDATE);
    SplitterWindow1->SetMinimumPaneSize(FromDIP(220));

    Panel3 = new wxPanel(SplitterWindow1);
    SearchCtrlFaces = new wxSearchCtrl(Panel3, wxID_ANY);
    SearchCtrlFaces->SetDescriptiveText(_("Search faces"));
    SearchCtrlFaces->ShowCancelButton(true);
    TreeCtrl_Navigator = new wxTreeCtrl(Panel3, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxTR_FULL_ROW_HIGHLIGHT | wxTR_HIDE_ROOT | wxTR_SINGLE | wxTR_DEFAULT_STYLE);
    CheckBox_FilterUnsuitable = new wxCheckBox(Panel3, wxID_ANY, _("Only faces that fit this matrix"));
    CheckBox_FilterUnsuitable->SetValue(true);
    auto* left = new wxBoxSizer(wxVERTICAL);
    left->Add(SearchCtrlFaces, 0, wxEXPAND | wxRIGHT | wxBOTTOM, halfGap);
    left->Add(TreeCtrl_Navigator, 1, wxEXPAND | wxRIGHT, halfGap);
    left->Add(CheckBox_FilterUnsuitable, 0, wxTOP, gap);
    Panel3->SetSizer(left);

    Panel1 = new wxPanel(SplitterWindow1);
    StaticText_Hint = new wxStaticText(Panel1, wxID_ANY, wxEmptyString);
    StaticBitmap_FaceImage = new wxGenericStaticBitmap(Panel1, wxID_ANY, wxNullBitmap, wxDefaultPosition, wxDefaultSize, wxBORDER_NONE | wxFULL_REPAINT_ON_RESIZE);
    StaticBitmap_FaceImage->SetScaleMode(wxStaticBitmapBase::Scale_AspectFit);
    StaticBitmap_FaceImage->SetMinSize(FromDIP(wxSize(160, 80)));
    TextCtrl_FaceDetails = new wxTextCtrl(Panel1, wxID_ANY, wxEmptyString, wxDefaultPosition, wxDefaultSize, wxTE_MULTILINE | wxTE_READONLY);
    TextCtrl_FaceDetails->SetMinSize(FromDIP(wxSize(160, 80)));
    auto* right = new wxBoxSizer(wxVERTICAL);
    right->Add(StaticText_Hint, 0, wxLEFT, halfGap);
    right->Add(StaticBitmap_FaceImage, 3, wxEXPAND | wxLEFT | wxBOTTOM, halfGap);
    right->Add(TextCtrl_FaceDetails, 2, wxEXPAND | wxLEFT, halfGap);
    Panel1->SetSizer(right);
    SplitterWindow1->SplitVertically(Panel3, Panel1);

    auto* buttons = new wxStdDialogButtonSizer();
    Button_InsertFace = new wxButton(this, wxID_OK, _("Insert Face"));
    Button_InsertFace->SetDefault();
    buttons->AddButton(Button_InsertFace);
    buttons->AddButton(new wxButton(this, wxID_CANCEL));
    buttons->Realize();

    auto* sizer = new wxBoxSizer(wxVERTICAL);
    sizer->Add(SplitterWindow1, 1, wxEXPAND | wxALL, gap);
    sizer->Add(buttons, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, gap);
    SetSizer(sizer);

    TreeCtrl_Navigator->Bind(wxEVT_TREE_ITEM_ACTIVATED, &MatrixFaceDownloadDialog::OnTreeCtrl_NavigatorItemActivated, this);
    TreeCtrl_Navigator->Bind(wxEVT_TREE_SEL_CHANGED, &MatrixFaceDownloadDialog::OnTreeCtrl_NavigatorSelectionChanged, this);
    CheckBox_FilterUnsuitable->Bind(wxEVT_CHECKBOX, &MatrixFaceDownloadDialog::OnFilterChanged, this);
    SearchCtrlFaces->Bind(wxEVT_TEXT, &MatrixFaceDownloadDialog::OnFilterChanged, this);
    SearchCtrlFaces->Bind(wxEVT_SEARCH_CANCEL, [this](wxCommandEvent&) {
        SearchCtrlFaces->ChangeValue(wxEmptyString);
        FillTree();
    });
    Button_InsertFace->Bind(wxEVT_BUTTON, &MatrixFaceDownloadDialog::OnButton_InsertFaceClick, this);

    spdlog::debug("File cache size: {}", GetCache().size());

    PopulateFacePanel(nullptr);
    ValidateWindow();

    SetMinSize(FromDIP(wxSize(500, 360)));
    wxSize size = FromDIP(wxSize(760, 540));
    size.DecTo(wxDisplay(this).GetClientArea().GetSize());
    SetSize(size);
    Layout();
    SplitterWindow1->SetSashPosition(FromDIP(300));
    CenterOnParent();
    SearchCtrlFaces->SetFocus();
}

bool MatrixFaceDownloadDialog::DlgInit(int width, int height)
{
    _width = width;
    _height = height;

    if (LoadTree())
    {
        ValidateWindow();
        return true;
    }

    return false;
}

pugi::xml_document* MatrixFaceDownloadDialog::GetXMLFromURL(wxURI url, std::string& filename) const
{
    filename = "";
    wxFileName fn = wxFileName(MatrixFaceDownloadDialog::GetCache().GetFile(url.BuildURI().ToStdString(), CACHEFOR::CACHETIME_SESSION));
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

bool MatrixFaceDownloadDialog::LoadTree()
{
    TreeCtrl_Navigator->DeleteAllItems();
    while (_faces.size() > 0)
    {
        delete _faces.front();
        _faces.pop_front();
    }

    while (_categories.size() > 0)
    {
        delete _categories.front();
        _categories.pop_front();
    }

    //const std::string facelink = "http://localhost:3000/xlights/faces/xlights_faces.xml";
    const std::string facelink = "https://raw.githubusercontent.com/xLightsSequencer/xLights/refs/heads/master/download/xlights_faces.xml";

    std::string filename;
    pugi::xml_document* vd = GetXMLFromURL(wxURI(facelink), filename);
    if (vd != nullptr && vd->document_element())
    {
        pugi::xml_node root = vd->document_element();

        for (pugi::xml_node v = root.first_child(); v; v = v.next_sibling())
        {
            if (::Lower(v.name()) == "face")
            {
                _faces.push_back(new MFace(v));
            }
			else if (::Lower(v.name()) == "categories")
			{
                for (pugi::xml_node l = v.first_child(); l; l = l.next_sibling())
                {
                    std::string nn = ::Lower(l.name());
                    if (nn == "category")
                    {
                        _categories.push_back(new MFaceCategory(l, nullptr));
                    }
                }
            }
        }
    }
    if (vd != nullptr)
    {
        delete vd;
    }

    FillTree();

    if (_faces.size() == 0)
    {
        DisplayError("Unable to retrieve any faces", this);
        return false;
    }

    return true;
}

void MatrixFaceDownloadDialog::FillTree()
{
    _filling = true;
    TreeCtrl_Navigator->Freeze();
    TreeCtrl_Navigator->UnselectAll(); // on Windows, deleting a selected item takes the focus from the search box
    TreeCtrl_Navigator->DeleteAllItems();
    AddHierachy(TreeCtrl_Navigator->AddRoot("Faces"), _categories);
    if (!SearchCtrlFaces->IsEmpty())
    {
        TreeCtrl_Navigator->ExpandAll();
    }
    TreeCtrl_Navigator->Thaw();
    _filling = false;

    PopulateFacePanel(nullptr);
    ValidateWindow();
}

bool MatrixFaceDownloadDialog::IsFaceWanted(const MFace* face) const
{
    return (!CheckBox_FilterUnsuitable->IsChecked() || face->IsMinimumSizeOK(_width, _height)) &&
        wxFilterQuery(SearchCtrlFaces->GetValue()).Matches(face->_name);
}

void MatrixFaceDownloadDialog::AddHierachy(wxTreeItemId id, std::list<MFaceCategory*> categories)
{
    for (auto it = categories.begin(); it != categories.end(); ++it)
    {
        wxTreeItemId tid = TreeCtrl_Navigator->AppendItem(id, (*it)->_name, -1, -1, new FCategoryTreeItemData(*it));
        AddHierachy(tid, (*it)->_categories);
        TreeCtrl_Navigator->Expand(tid);
        AddFaces(tid, (*it)->_id);
        if (!TreeCtrl_Navigator->HasChildren(tid))
        {
            TreeCtrl_Navigator->Delete(tid);
        }
    }
}

void MatrixFaceDownloadDialog::AddFaces(wxTreeItemId v, std::string categoryId)
{
    auto faces = GetFaces(categoryId);

    for (auto it = faces.begin(); it != faces.end(); ++it)
    {
		TreeCtrl_Navigator->AppendItem(v, (*it)->_name, -1, -1, new MFaceTreeItemData(*it));
    }
}

MatrixFaceDownloadDialog::~MatrixFaceDownloadDialog()
{
    GetCache().Save();

    // On Windows a tree with items reports a changed selection while it is destroyed, when the data is gone.
    _filling = true;
    TreeCtrl_Navigator->UnselectAll();
    TreeCtrl_Navigator->DeleteAllItems();

    while (_faces.size() > 0)
    {
        delete _faces.front();
        _faces.pop_front();
    }

    while (_categories.size() > 0)
    {
        delete _categories.front();
        _categories.pop_front();
    }
}

MFace* MatrixFaceDownloadDialog::GetSelectedFace() const
{
    const wxTreeItemId selected = TreeCtrl_Navigator->GetSelection();
    auto* data = selected.IsOk() ? dynamic_cast<MFaceTreeItemData*>(TreeCtrl_Navigator->GetItemData(selected)) : nullptr;
    return data == nullptr ? nullptr : data->GetFace();
}

void MatrixFaceDownloadDialog::InsertSelectedFace()
{
    MFace* face = GetSelectedFace();
    if (face == nullptr)
    {
        return;
    }
    {
        wxBusyCursor busy;
        face->DownloadFace();
    }
    if (!FileExists(face->_faceFile))
    {
        wxMessageBox(_("This face could not be downloaded. Try again later or choose another one."), _("Download a Matrix Face"), wxOK | wxICON_WARNING, this);
        return;
    }
    _faceFile = face->_faceFile.GetFullPath();
    _faceName = face->_name;
    EndDialog(wxID_OK);
}

void MatrixFaceDownloadDialog::OnButton_InsertFaceClick(wxCommandEvent& event)
{
    InsertSelectedFace();
}

void MatrixFaceDownloadDialog::OnTreeCtrl_NavigatorItemActivated(wxTreeEvent& event)
{
    ValidateWindow();
    if (Button_InsertFace->IsEnabled())
    {
        InsertSelectedFace();
    }
    else
    {
        event.Skip();
    }
}

void MatrixFaceDownloadDialog::OnTreeCtrl_NavigatorSelectionChanged(wxTreeEvent& event)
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
            std::string type = ((FaceBaseTreeItemData*)tid)->GetType();

            if (type == "Face")
            {
                TreeCtrl_Navigator->SetFocus();
                PopulateFacePanel(((MFaceTreeItemData*)tid)->GetFace());
            }
            else
            {
                PopulateFacePanel(nullptr);
            }
        }
        else
        {
            PopulateFacePanel(nullptr);
        }
    }
    else
    {
        PopulateFacePanel(nullptr);
    }

    ValidateWindow();

    SetCursor(wxCURSOR_DEFAULT);

    busy = false;

    if (startid != TreeCtrl_Navigator->GetSelection())
    {
        // selection changed while we were processing so lets try again
        wxPostEvent(TreeCtrl_Navigator, event);
    }
}

void MatrixFaceDownloadDialog::ValidateWindow()
{
    const MFace* face = GetSelectedFace();
    Button_InsertFace->Enable(face != nullptr && face->_faceLink.BuildURI() != "");
}

void MatrixFaceDownloadDialog::LoadImage(wxGenericStaticBitmap* sb, wxImage* image) const
{
    if (image->GetWidth() == 0 || image->GetHeight() == 0) return;

    sb->SetBitmap(wxBitmap(*image));
    sb->GetParent()->Layout();
}

std::list<MFace*> MatrixFaceDownloadDialog::GetFaces(const std::string& categoryId)
{
    std::list<MFace*> res;

    for (auto it = _faces.begin(); it != _faces.end(); ++it)
    {
        if ((*it)->InCategory(categoryId) && IsFaceWanted(*it))
        {
            res.push_back(*it);
        }
    }

    return res;
}

void MatrixFaceDownloadDialog::PopulateFacePanel(MFace* face)
{
    wxLogNull logNo; //kludge: avoid log dialog
    StaticText_Hint->Show(face == nullptr);
    if (face == nullptr)
    {
        const bool nothingFound = !_faces.empty() && TreeCtrl_Navigator->GetCount() <= 1;
        StaticText_Hint->SetLabel(nothingFound ? _("No faces found. Change the search or show faces of every size.") : _("Choose a face to see it here."));
        StaticBitmap_FaceImage->Hide();
        TextCtrl_FaceDetails->Hide();
        Panel1->Layout();
        return;
    }

    face->DownloadImages();
    const bool hasImage = FileExists(face->_imageFile) && _faceImage.LoadFile(face->_imageFile.GetFullPath());
    StaticBitmap_FaceImage->Show(hasImage);
    if (hasImage)
    {
        LoadImage(StaticBitmap_FaceImage, &_faceImage);
    }

    TextCtrl_FaceDetails->Show();
    TextCtrl_FaceDetails->SetValue(face->GetDescription());

    Panel1->Layout();
    Panel1->Refresh();
}

void MatrixFaceDownloadDialog::OnFilterChanged(wxCommandEvent& event)
{
    FillTree();
}
