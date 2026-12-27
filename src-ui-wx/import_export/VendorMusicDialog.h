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
#include "VendorMusicHelpers.h"

class wxButton;
class wxGenericStaticBitmap;
class wxHyperlinkCtrl;
class wxPanel;
class wxSearchCtrl;
class wxSplitterWindow;
class wxStaticText;
class wxTextCtrl;

class VendorMusicDialog: public wxDialog
{
    std::list<MSLVendor*> _vendors;
    std::string _showFolder;
    std::string _hash;
    wxImage _vendorImage;
    bool _filling = false;

    pugi::xml_document* GetXMLFromURL(wxURI url, std::string& filename) const;
    bool LoadTree();
    void FillTree();
    void AddSequenceLyrics(wxTreeItemId v, const std::list<MSLSequenceLyric*>& items, bool typeOnly);
    MSLSequenceLyric* GetSelectedSequenceLyric() const;
    void DownloadSelected();
    void ShowDetails(wxWindow* panel);
    void ValidateWindow();
    void PopulateVendorPanel(MSLVendor* vendor);
    void PopulateSequenceLyricPanel(MSLSequenceLyric* msl);
    void LoadImage(wxGenericStaticBitmap* sb, wxImage* img) const;
    void AddHierachy(wxTreeItemId v, MSLVendor* vendor, std::list<MSLVendorCategory*> categories);

	public:

		VendorMusicDialog(wxWindow* parent);
		virtual ~VendorMusicDialog();
        bool DlgInit(std::string hash, std::string _showFolder);
        static CachedFileDownloader& GetCache();

		wxButton* Button_Download = nullptr;
		wxHyperlinkCtrl* HyperlinkCtrl_Facebook = nullptr;
		wxHyperlinkCtrl* HyperlinkCtrl_MusicLink = nullptr;
		wxHyperlinkCtrl* HyperlinkCtrl_VideoLink = nullptr;
		wxHyperlinkCtrl* HyperlinkCtrl_WebLink = nullptr;
		wxHyperlinkCtrl* HyperlinkCtrl_Website = nullptr;
		wxPanel* Panel1 = nullptr;
		wxPanel* Panel3 = nullptr;
		wxPanel* PanelVendor = nullptr;
		wxPanel* Panel_Item = nullptr;
		wxSearchCtrl* TextCtrl_Search = nullptr;
		wxSplitterWindow* SplitterWindow1 = nullptr;
		wxGenericStaticBitmap* StaticBitmap_VendorImage = nullptr;
		wxStaticText* StaticText_Hint = nullptr;
		wxTextCtrl* TextCtrl_ModelDetails = nullptr;
		wxTextCtrl* TextCtrl_VendorDetails = nullptr;
		wxTreeCtrl* TreeCtrl_Navigator = nullptr;

	private:

		void OnTreeCtrl_NavigatorItemActivated(wxTreeEvent& event);
		void OnTreeCtrl_NavigatorSelectionChanged(wxTreeEvent& event);
};
