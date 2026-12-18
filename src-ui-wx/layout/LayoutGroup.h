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

#include <string>

#include <wx/wx.h>
#include <wx/config.h>
#include <wx/menu.h>
#include <pugixml.hpp>

class xLightsFrame;
class Model;
class ModelPreview;
class PreviewPane;

class LayoutGroup : public wxObject
{
    public:
        LayoutGroup(const std::string & name, xLightsFrame* xl);
        virtual ~LayoutGroup();

        const std::string &GetName() const {return mName;}
        void SetName(const std::string & name) {mName = name;}

        // Permanent layout record id (see utils/LayoutObjectId.h).
        const std::string& GetObjectId() const { return mObjectId; }
        void SetObjectId(const std::string& id) { mObjectId = id; }

        void SetBackgroundImage(const std::string &filename);
        const std::string &GetBackgroundImage() const { return mBackgroundImage;}

        void SetBackgroundScaled(bool scaled);
        bool GetBackgroundScaled() const {return mScaleBackgroundImage;}
        // Shows the background SetFromXml read in this group's own preview window.
        void RefreshPreviewBackground();

        void SetBackgroundBrightness(int i, int a);
        int GetBackgroundBrightness() const {return mBackgroundBrightness;}
        int GetBackgroundAlpha() const {return mBackgroundAlpha;}

        void SetPreviewPosition(wxPoint point);
        void SetPreviewSize(wxSize size_);
        int GetPosX() const { return mPosX; }
        int GetPosY() const { return mPosY; }
        int GetPaneWidth() const { return mPaneWidth; }
        int GetPaneHeight() const { return mPaneHeight; }
        void ResetPositions();

        void SetFromXml(pugi::xml_node LayoutGroupNode);

        void SetModels(std::vector<Model*> &models);
        std::vector<Model*> &GetModels() {
            return previewModels;
        }

        ModelPreview* GetModelPreview() {return mModelPreview;}

        bool GetPreviewHidden() {return mPreviewHidden;}
        bool GetPreviewCreated() {return mPreviewCreated;}
        void SetPreviewActive(bool show);
        const long AddToPreviewMenu(wxMenu* preview_menu);
        void RemoveFromPreviewMenu(wxMenu* preview_menu);
        wxMenuItem* GetMenuItem() {return mMenuItemPreview;}
        void ShowPreview(bool show);
        const long GetMenuId() {return id_menu_item;}

    private:
        std::string mName;
        std::string mBackgroundImage;
        bool mScaleBackgroundImage;
        int mBackgroundBrightness;
        int mBackgroundAlpha;
        std::vector<Model*> previewModels;
        bool mPreviewHidden;
        bool mPreviewCreated;
        ModelPreview* mModelPreview;
        xLightsFrame* xlights;
        wxMenuItem* mMenuItemPreview;
        PreviewPane* mPreviewPane;
        const long id_menu_item;
        int mPosX;
        int mPosY;
        int mPaneWidth;
        int mPaneHeight;
        bool ignore_size_and_pos;
        std::string mObjectId;
};
