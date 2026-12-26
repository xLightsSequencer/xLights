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
#include <wx/srchctrl.h>
#include <wx/treectrl.h>

#include <pugixml.hpp>
#include <wx/filename.h>
#include <list>
#include <string>
#include <unordered_map>
#include <vector>
#include <wx/timer.h>
#include <wx/uri.h>
#include "CachedFileDownloader.h"

class wxAnimationCtrl;
class wxButton;
class wxCheckBox;
class wxGenericStaticBitmap;
class wxHyperlinkCtrl;
class wxPanel;
class wxProgressDialog;
class wxSplitterWindow;
class wxStaticText;
class wxTextCtrl;

// R-VendorCatalog (2026-05-13): data classes moved to
// `src-core/import_export/VendorCatalog.h`. Alias the legacy
// `M*` names so the dialog's existing call sites compile
// unchanged; both clients (this dialog + iPad sheet) parse the
// same XML through that shared core.
#include "import_export/VendorCatalog.h"
using MVendor = vendor_catalog::Vendor;
using MModel = vendor_catalog::Model;
using MModelWiring = vendor_catalog::ModelWiring;
using MVendorCategory = vendor_catalog::Category;

struct DownloadedModelInfo {
    std::string modelFile;
    int widthMM = -1;
    int heightMM = -1;
    int depthMM = -1;
};

class VendorModelDialog: public wxDialog
{
    std::list<MVendor*> _vendors;
    std::string _modelFile;
	std::string _showFolder;
    int _currImage = -1;
    wxImage _vendorImage;
    wxImage _modelImage;
	int _modelWidthMM = -1;
	int _modelHeightMM = -1;
	int _modelDepthMM = -1;
    std::vector<DownloadedModelInfo> _downloadedModels;
    wxTreeItemId _lastSearchItem;
    wxTreeItemId _shownItem; // in the details panel; a search moves it without the focus
    std::vector<wxString> _filterTokens;                          // lower-cased
    // Search index, built once after load: lower-cased text per model
    // (name + wiring names), per category (vendor + category path), and
    // per-category / uncategorised model lists.
    std::unordered_map<const MModel*, wxString> _modelSearchText;
    std::unordered_map<const MVendorCategory*, wxString> _categorySearchText;
    std::unordered_map<const MVendorCategory*, std::vector<MModel*>> _categoryModels;
    std::unordered_map<const MVendor*, std::vector<MModel*>> _uncategorizedModels;
    // The name in the list of vendors, which can differ from the one in the vendor's own file.
    std::unordered_map<const MVendor*, std::string> _listNames;
    wxTimer _filterTimer;
    wxString _insertLabel;
    MVendor* _shownVendor = nullptr;
    bool _initialBuild = true;
    bool _treeRebuilding = false;
    static constexpr int kFilterDebounceMs = 200;

    [[nodiscard]] pugi::xml_document* GetXMLFromURL(wxURI url, std::string& filename, wxProgressDialog* prog, int low, int high, bool keepProgress) const;
    [[nodiscard]] bool LoadTree(wxProgressDialog* prog, int low = 0, int high = 100);
    void BuildModelSearchIndex();
    void RebuildTreeUI();
    int AddHierarchy(wxTreeItemId parent, MVendor* vendor, const std::list<MVendorCategory*>& categories);
    int AddModels(wxTreeItemId parent, const std::vector<MModel*>& models, const wxString& pathTextLower);
    void AppendModelNodes(wxTreeItemId parent, MModel* model);
    [[nodiscard]] bool FilterMatches(const wxString& hayLowerA, const wxString& hayLowerB = wxEmptyString) const;
    void ApplyFilterNow();
    void OnFilterTimer(wxTimerEvent& event);
    void ValidateWindow();
    void PopulateVendorPanel(MVendor* vendor);
    void PopulateModelPanel(MModel* model);
    void PopulateModelPanel(MModelWiring* wiring);
    void PopulateItemPanel(const std::list<std::string>& imageFiles, const std::string& description, const std::string& webpage, const wxString& note);
    void ShowDetails(wxWindow* panel);
    void ShowDownloadFailed();
    void LoadModelImage(const std::list<std::string>& imageFiles, int image);
    void LoadImage(wxGenericStaticBitmap* sb, wxImage* img) const;
    [[nodiscard]] static std::string SuppressList();
    [[nodiscard]] std::string ListName(const MVendor* vendor) const;
    [[nodiscard]] bool IsVendorSuppressed(const MVendor* vendor) const;
    void SuppressVendor(const MVendor* vendor, bool suppress);
	[[nodiscard]] bool DownloadModel(MModelWiring* wiring);
    [[nodiscard]] std::vector<MModelWiring*> GetSelectedWirings();
    void DownloadSelectedModels();
    [[nodiscard]] wxTreeItemId GetFocusedItem() const;
    void UpdatePanelForItem(wxTreeItemId item);
    [[nodiscard]] const std::list<std::string>* ShownImages() const;
    void StepImage(int step);

	public:

		VendorModelDialog(wxWindow* parent, const std::string& showFolder);
		virtual ~VendorModelDialog();
        [[nodiscard]] std::string GetModelFile() const { return _modelFile; }
        [[nodiscard]] int GetModelWidthMM() const { return _modelWidthMM; }
		[[nodiscard]] int GetModelHeightMM() const { return _modelHeightMM; }
		[[nodiscard]] int GetModelDepthMM() const { return _modelDepthMM; }
        [[nodiscard]] const std::vector<DownloadedModelInfo>& GetDownloadedModels() const { return _downloadedModels; }
        [[nodiscard]] bool DlgInit(wxProgressDialog* prog, int low, int high);
        [[nodiscard]] bool FindModelFile(const std::string &vendor, const std::string &model);
        [[nodiscard]] static CachedFileDownloader& GetCache() {
            return CachedFileDownloader::GetDefaultCache();
        }

		wxAnimationCtrl* AnimationCtrl1 = nullptr;
		wxButton* Button_InsertModel = nullptr;
		wxButton* Button_Next = nullptr;
		wxButton* Button_Prior = nullptr;
		wxCheckBox* CheckBox_DontDownload = nullptr;
		wxHyperlinkCtrl* HyperlinkCtrl_Facebook = nullptr;
		wxHyperlinkCtrl* HyperlinkCtrl_ModelWebLink = nullptr;
		wxHyperlinkCtrl* HyperlinkCtrl_Website = nullptr;
		wxPanel* ItemImagePanel = nullptr;
		wxPanel* Panel1 = nullptr;
		wxPanel* Panel3 = nullptr;
		wxPanel* PanelVendor = nullptr;
		wxPanel* Panel_Item = nullptr;
		wxSearchCtrl* TextCtrl_Search = nullptr;
		wxSplitterWindow* SplitterWindow1 = nullptr;
		wxGenericStaticBitmap* StaticBitmap_ModelImage = nullptr;
		wxGenericStaticBitmap* StaticBitmap_VendorImage = nullptr;
		wxStaticText* StaticText_Disclaimer = nullptr;
		wxStaticText* StaticText_Hint = nullptr;
		wxStaticText* StaticText_Note = nullptr;
		wxTextCtrl* TextCtrl_ModelDetails = nullptr;
		wxTextCtrl* TextCtrl_VendorDetails = nullptr;
		wxTreeCtrl* TreeCtrl_Navigator = nullptr;

	private:

		void OnButton_NextClick(wxCommandEvent& event);
		void OnButton_PriorClick(wxCommandEvent& event);
		void OnButton_InsertModelClick(wxCommandEvent& event);
		void OnTreeCtrl_NavigatorItemActivated(wxTreeEvent& event);
		void OnTreeCtrl_NavigatorSelectionChanged(wxTreeEvent& event);
		void OnResize(wxSizeEvent& event);
		void OnCheckBox_DontDownloadClick(wxCommandEvent& event);
		void OnTextCtrl_SearchText(wxCommandEvent& event);
		void OnTextCtrl_SearchTextEnter(wxCommandEvent& event);
		void OnButton_SearchClick(wxCommandEvent& event);
		void OnSearchCancelClick(wxCommandEvent& event);
};
