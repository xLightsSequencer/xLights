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

#include <wx/button.h>
#include <wx/checkbox.h>
#include <wx/dialog.h>
#include <wx/html/htmlwin.h>

#include <memory>
#include <pugixml.hpp>

//#define USE_WEBVIEW_FOR_TOD

class TipOfDayThread;
struct TipOfDayLink;
class TODTracker;
class xlCachedHtmlWindow;

#ifdef USE_WEBVIEW_FOR_TOD
class wxWebView;
#endif

class TipOfTheDayDialog: public wxDialog
{
    TipOfDayThread* _thread = nullptr;
    std::shared_ptr<TipOfDayLink> _link;
    
    const std::string &GetTODXMLFile() const { return todFileLocation; }
    enum class TipResult { None, Shown, LoadFailed };
    TipResult GetTODAtLevel(pugi::xml_document& doc, TODTracker& tracker, const std::string& level, bool force);
    std::string todFileLocation;
    enum class NoTipReason { Downloading, Unavailable, AllSeen };
    NoTipReason _noTipReason = NoTipReason::Downloading;
    bool _downloadEnded = false;
    
	public:

		TipOfTheDayDialog(const std::string& url = "", wxWindow* parent = nullptr);
		virtual ~TipOfTheDayDialog();
        void SetTODXMLFile(const std::string &f) { todFileLocation = f; _downloadEnded = true; }
        bool DoTipOfDay(bool force);
        // Says why DoTipOfDay had nothing to show.
        void ShowNoTip();
        void PrepTipOfDay(wxWindow* notify);
        void ClearVisited();

		wxButton* Button_Next;
		wxButton* CloseButton;
		wxCheckBox* ShowTipsCheckbox;
		xlCachedHtmlWindow* HtmlWindow1;

    
#ifdef USE_WEBVIEW_FOR_TOD
        wxWebView* webView = nullptr;
#endif

	protected:

		bool IsLevelGreaterOrEqualTo(const std::string& act, const std::string& min);
        std::string BuildURL(const std::string& url) const;
        bool LoadURL(const std::string& url);

	private:

		void OnButton_NextClick(wxCommandEvent& event);
		void OnShowTipsCheckboxClick(wxCommandEvent& event);
};
