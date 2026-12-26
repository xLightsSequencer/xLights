#pragma once

/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include <wx/dialog.h>
#include <wx/image.h>
#include <wx/treectrl.h>

#include <pugixml.hpp>
#include <wx/filename.h>
#include <list>
#include <string>
#include <wx/uri.h>
#include "CachedFileDownloader.h"

class MFace;
class MFaceCategory;
class wxButton;
class wxCheckBox;
class wxGenericStaticBitmap;
class wxPanel;
class wxSearchCtrl;
class wxSplitterWindow;
class wxStaticText;
class wxTextCtrl;

class MatrixFaceDownloadDialog: public wxDialog
{
    std::list<MFaceCategory*> _categories;
    std::list<MFace*> _faces;
    std::string _faceFile;
    std::string _faceName;
    wxImage _faceImage;
    int _width = -1;
    int _height = -1;
    bool _filling = false;

    pugi::xml_document* GetXMLFromURL(wxURI url, std::string& filename) const;
    bool LoadTree();
    void FillTree();
    void AddHierachy(wxTreeItemId v, std::list<MFaceCategory*> categories);
    void AddFaces(wxTreeItemId v, std::string categoryId);
    MFace* GetSelectedFace() const;
    void InsertSelectedFace();
    void ValidateWindow();
    void PopulateFacePanel(MFace* face);
    void LoadImage(wxGenericStaticBitmap* sb, wxImage* img) const;
    std::list<MFace*> GetFaces(const std::string& categoryId);
    bool IsFaceWanted(const MFace* face) const;

	public:

		MatrixFaceDownloadDialog(wxWindow* parent);
		virtual ~MatrixFaceDownloadDialog();
        std::string GetFaceFile() const { return _faceFile; }
        std::string GetFaceName() const { return _faceName; }
        bool DlgInit(int width, int height);
        static CachedFileDownloader& GetCache();

		wxButton* Button_InsertFace = nullptr;
		wxCheckBox* CheckBox_FilterUnsuitable = nullptr;
		wxPanel* Panel1 = nullptr;
		wxPanel* Panel3 = nullptr;
		wxSearchCtrl* SearchCtrlFaces = nullptr;
		wxSplitterWindow* SplitterWindow1 = nullptr;
		wxGenericStaticBitmap* StaticBitmap_FaceImage = nullptr;
		wxStaticText* StaticText_Hint = nullptr;
		wxTextCtrl* TextCtrl_FaceDetails = nullptr;
		wxTreeCtrl* TreeCtrl_Navigator = nullptr;

	private:

		void OnTreeCtrl_NavigatorItemActivated(wxTreeEvent& event);
		void OnTreeCtrl_NavigatorSelectionChanged(wxTreeEvent& event);
		void OnButton_InsertFaceClick(wxCommandEvent& event);
		void OnFilterChanged(wxCommandEvent& event);
};
