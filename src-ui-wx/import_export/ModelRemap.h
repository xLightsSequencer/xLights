#ifndef MODELREMAP_H
#define MODELREMAP_H

#include <wx/dialog.h>
#include <wx/string.h>

#include <pugixml.hpp>

#include <map>
#include <string>
#include <vector>

class wxButton;
class wxFilePickerCtrl;
class wxTextCtrl;

class RemapModelProperties
{
    std::string _filename;
    std::string _message;
    bool _ok = false;
    pugi::xml_document _xmodel;
    pugi::xml_node _modelNode;
    std::vector<uint32_t> _data;
    uint32_t _faces = 0;
    uint32_t _states = 0;
    uint32_t _submodels = 0;
    uint32_t _w = 0;
    uint32_t _h = 0;
    uint32_t _d = 0;

    void RemapNodes(pugi::xml_node n, const std::string& attr, const std::map<uint32_t, uint32_t>& mapping);
	void ParseData(const std::string& data);
    void ParseCompressedData(const std::string& data);
    uint32_t GetWidth() const
    {
        return _w;
    }
    uint32_t GetHeight() const
    {
        return _h;
    }
    uint32_t GetDepth() const
    {
        return _d;
    }
    const std::vector<uint32_t>& GetData() const
    {
        return _data;
    }
    pugi::xml_node GetXml()
    {
        return _modelNode;
    }

public:
    RemapModelProperties()
    {}
    virtual ~RemapModelProperties()
    {}
    void Load(const std::string& filename);

    std::string Message() const
    {
        return _message;
    }
    bool IsOk() const
    {
        return _ok;
    }
    void Compare(RemapModelProperties& original);
    void Remap(RemapModelProperties& original);
    bool Save(wxWindow* parent);
    bool ContainsFSSM()
    {
        // if we are asking and it contains none then it really isnt ok.
        if (_faces + _states + _submodels == 0) {
            _ok = false;
            return false;
        }

        return true;
    }
};

class ModelRemap: public wxDialog
{
    RemapModelProperties originalProperties;
    RemapModelProperties newWiringProperties;


public:
    explicit ModelRemap(wxWindow* parent);
    void ValidateWindow();

    wxButton* Button_Generate;
    wxFilePickerCtrl* FilePickerCtrl_NewWiring;
    wxFilePickerCtrl* FilePickerCtrl_Original;
    wxTextCtrl* TextCtrl_Messages;

private:
    void OnButton_GenerateClick(wxCommandEvent& event);
};

#endif
