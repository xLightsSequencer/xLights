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
#include <wx/treectrl.h>

#include <pugixml.hpp>
#include <wx/image.h>
#include <list>
#include <string>
#include <wx/uri.h>
#include "CachedFileDownloader.h"

class wxButton;
class wxGenericStaticBitmap;
class wxHyperlinkCtrl;
class wxPanel;
class wxProgressDialog;
class wxSearchCtrl;
class wxSplitterWindow;
class wxStaticText;
class MShader;

class ShaderDownloadDialog: public wxDialog
{
    std::list<MShader*> _shaders;
    std::string _shaderFile;
    wxImage _shaderImage;
    bool _filling = false;

    pugi::xml_document* GetXMLFromURL(wxURI url, std::string& filename, wxProgressDialog* prog, int low, int high) const;
    bool LoadTree(wxProgressDialog* prog, int low = 0, int high = 100);
    void FillTree();
    void ValidateWindow();
    void PopulateShaderPanel(MShader* vendor);
    bool DoDownload(const wxTreeItemId& treeitem);

	public:

		ShaderDownloadDialog(wxWindow* parent);
		virtual ~ShaderDownloadDialog();
        std::string GetShaderFile() const { return _shaderFile; }
        bool DlgInit(wxProgressDialog* prog, int low, int high);
        static CachedFileDownloader& GetCache() { return CachedFileDownloader::GetDefaultCache(); }

		wxButton* Button_Download = nullptr;
		wxHyperlinkCtrl* HyperlinkCtrl_Website = nullptr;
		wxPanel* Panel1 = nullptr;
		wxPanel* Panel3 = nullptr;
		wxSearchCtrl* SearchCtrl_Filter = nullptr;
		wxSplitterWindow* SplitterWindow1 = nullptr;
		wxGenericStaticBitmap* StaticBitmap_VendorImage = nullptr;
		wxStaticText* StaticText_Hint = nullptr;
		wxStaticText* StaticText_Name = nullptr;
		wxStaticText* StaticText_Rating = nullptr;
		wxTreeCtrl* TreeCtrl_Navigator = nullptr;

	private:

		void OnTreeCtrl_NavigatorItemActivated(wxTreeEvent& event);
		void OnTreeCtrl_NavigatorSelectionChanged(wxTreeEvent& event);
		void OnButton_DownloadClick(wxCommandEvent& event);
};
