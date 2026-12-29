/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "PixelTestDialog.h"

#include <wx/choicdlg.h>
#include <wx/msgdlg.h>
#include <wx/textdlg.h>
#include <wx/settings.h>
#include <wx/display.h>
#include <wx/dataview.h>
#include <wx/confbase.h>
#include <wx/numdlg.h>

//(*InternalHeaders(PixelTestDialog)
#include <wx/intl.h>
#include <wx/string.h>
//*)

#include "models/Model.h"
#include "models/ModelGroup.h"
#include "models/SubModel.h"
#include <log.h>
#include "render/SequenceFile.h"
#include "outputs/TestPreset.h"
#include "outputs/Output.h"
#include "UtilFunctions.h"
#include "shared/utils/wxUtilities.h"
#include "outputs/ControllerSerial.h"
#include "xLightsMain.h"
#include "settings/XLightsConfigAdapter.h"
#include "controllers/ControllerUploadData.h"
#include "controllers/ControllerCaps.h"
#include "layout/ModelPreview.h"
#include "utils/VectorMath.h"

// Test frame rate. Doubles as the engine's frame time, which twinkle uses to
// convert hold durations into frame counts.
static constexpr int TEST_TIMER_INTERVAL_MS = 50;
static constexpr int MODEL_TAB_INDEX = 3;
// Above this, node numbers start off for the model (they get dense) until ticked for it.
static constexpr uint32_t LARGE_MODEL_NODE_COUNT = 1000;

#pragma region TestItems

#pragma region TestItemCommon
class TestItemBase
{
protected:
    std::string _name; // what to display on the tree

    // either range is contiguous start->end or non contiguous ... but it can't be both
    long _absoluteStartChannel;
    long _absoluteEndChannel;
    std::vector<int> _nonContiguousChannels;

    // if contiguous then this is the prior channel returned
    // if non contiguous then this is the offset within the list
    long _lastChannel;
    wxTreeListItem _treeListItem;

public:
    virtual ~TestItemBase() {}
    TestItemBase()
    {
        _name = "";
        _absoluteStartChannel = -1;
        _absoluteEndChannel = -1;
        _lastChannel = -1;
    }
    long GetChannelCount() const
    {
        if (_nonContiguousChannels.size() > 0)
        {
            return _nonContiguousChannels.size();
        }
        else
        {
            return _absoluteEndChannel - _absoluteStartChannel + 1;
        }
    }

    wxCheckBoxState GetState(const ChannelTracker& tracker)
    {
        long offCount = 0;
        long onCount = 0;

        if (_nonContiguousChannels.size() == 0)
        {
            for (long i = _absoluteStartChannel; i <= _absoluteEndChannel; i++)
            {
                if (tracker.IsChannelOn(i))
                {
                    onCount++;
                    if (offCount > 0) break;
                }
                else
                {
                    offCount++;
                    if (onCount > 0) break;
                }
            }
        }
        else
        {
            for (const auto it : _nonContiguousChannels)
            {
                if (tracker.IsChannelOn(it))
                {
                    onCount++;
                    if (offCount > 0) break;
                }
                else
                {
                    offCount++;
                    if (onCount > 0) break;
                }
            }
        }
        if (onCount == 0 && offCount != 0)
        {
            return wxCheckBoxState::wxCHK_UNCHECKED;
        }
        else if (offCount == 0 && onCount != 0)
        {
            return wxCheckBoxState::wxCHK_CHECKED;
        }
        else
        {
            return wxCheckBoxState::wxCHK_UNDETERMINED;
        }
    }

    std::string GetName() const { return _name; }
    void SetTreeListItem(wxTreeListItem tli) { _treeListItem = tli; };
    wxTreeListItem GetTreeListItem() const { return _treeListItem; };
    bool IsContiguous() const { return _nonContiguousChannels.size() == 0; }
    long GetChannelOffset(long ch)
    {
        long fc;
        if (_nonContiguousChannels.size() > 0)
        {
            fc = _nonContiguousChannels.front();
        }
        else
        {
            fc = _absoluteStartChannel;
        }
        return ch - fc + 1;
    }
    long GetFirstChannel()
    {
        if (_nonContiguousChannels.size() > 0)
        {
            _lastChannel = 0;
            return _nonContiguousChannels.front();
        }
        else
        {
            _lastChannel = _absoluteStartChannel;
            return _lastChannel;
        }
    }
    long GetStartChannel() const
    {
        return _nonContiguousChannels.empty() ? _absoluteStartChannel : _nonContiguousChannels.front();
    }
    long GetLastChannel()
    {
        if (_nonContiguousChannels.size() > 0)
        {
            return _nonContiguousChannels.back();
        }
        else
        {
            return _absoluteEndChannel;
        }
    }

    long GetNextChannel()
    {
        if (_lastChannel == -1) return -1;

        if (_nonContiguousChannels.size() > 0)
        {
            _lastChannel++;
            if (_lastChannel >= (long)_nonContiguousChannels.size()) {
                _lastChannel = -1;
                return -1;
            }
            return _nonContiguousChannels[_lastChannel];
        }
        else
        {
            _lastChannel++;
            if (_lastChannel > _absoluteEndChannel)
            {
                _lastChannel = -1;
            }
            return _lastChannel;
        }
    }

    bool ContainsChannel(long ch)
    {
        if (_absoluteStartChannel > 0)
        {
            return (ch >= _absoluteStartChannel && ch <= _absoluteEndChannel);
        }

        for (const auto it : _nonContiguousChannels)
        {
            if (ch == it) return true;
        }
        return false;
    }
    virtual bool IsClickable() const = 0;
    virtual std::string GetType() const = 0;
};

class ChannelTestItem : public TestItemBase
{
    char _colour;
    long _channel;
    bool _channelAvailable;

public:
    virtual ~ChannelTestItem()
    {}
    ChannelTestItem(long channelOffset, long absoluteChannel, char colour, bool channelAvailable) :
        TestItemBase()
    {
        _channelAvailable = channelAvailable;
        _colour = colour;
        _absoluteStartChannel = absoluteChannel;
        _absoluteEndChannel = absoluteChannel;
        _channel = channelOffset;
        _name = "Channel ";
        if (_colour != ' ') {
            _name += "{";
            _name += _colour;
            _name += "} ";
        }
        if (_channel >= 0) {
            _name += "[" + std::string(wxString::Format(wxT("%ld"), _channel)) + "] ";
        }
        _name += "(" + std::string(wxString::Format(wxT("%ld"), _absoluteStartChannel)) + ")";
    }
    virtual bool IsClickable() const override
    {
        return _channelAvailable;
    }
    virtual std::string GetType() const override
    {
        return "Channel";
    }
};

class NodeTestItem : public TestItemBase
{
    long _nodeNumber;
    bool _channelsAvailable;

public:
    virtual ~NodeTestItem()
    {}
    NodeTestItem(long node, long absoluteChannel, int channelspernode, bool channelsAvailable) :
        TestItemBase()
    {
        _channelsAvailable = channelsAvailable;
        _nodeNumber = node;
        _absoluteStartChannel = absoluteChannel;
        _absoluteEndChannel = absoluteChannel + channelspernode - 1;
        _name = "Node {" + std::string(wxString::Format(wxT("%ld"), _nodeNumber)) + "} ";
        _name += "(" + std::string(wxString::Format(wxT("%ld"), _absoluteStartChannel)) + "-" + std::string(wxString::Format(wxT("%ld"), _absoluteEndChannel)) + ")";
    }
    virtual bool IsClickable() const override
    {
        return _channelsAvailable;
    }
    virtual std::string GetType() const override
    {
        return "Node";
    }
};

class NodesTestItem : public TestItemBase{
public:
    virtual ~NodesTestItem()
    {}
    NodesTestItem() :
        TestItemBase()
    {
        _absoluteStartChannel = -1;
        _absoluteEndChannel = -1;
        _name = "Nodes";
    }
    virtual bool IsClickable() const override
    {
        return true;
    }
    virtual std::string GetType() const override
    {
        return "Nodes";
    }
};
#pragma endregion

#pragma region OutputTestItems
class OutputRootTestItem : public TestItemBase
{
public:
    virtual ~OutputRootTestItem() {}
    OutputRootTestItem(long channels) : TestItemBase()
    {
        _absoluteStartChannel = 1;
        _absoluteEndChannel = channels;
        _name = wxString::Format("[%ld-%ld]", _absoluteStartChannel, _absoluteEndChannel).ToStdString();
    }
    virtual bool IsClickable() const override { return _absoluteEndChannel > 0; }
    virtual std::string GetType() const override { return "ControllerRoot"; }
};

class ControllerTestItem : public TestItemBase
{
    bool _inactive; // true if controller has been deactivated
    std::string _type;
    std::string _port;

public:
    virtual ~ControllerTestItem()
    {}
    ControllerTestItem(Controller* controller) :
        TestItemBase()
    {
        _type = controller->GetType();
        _inactive = !controller->IsEnabled();
        _absoluteStartChannel = controller->GetStartChannel();
        _absoluteEndChannel = controller->GetEndChannel();
        _name = controller->GetLongDescription();

        if (dynamic_cast<ControllerSerial*>(controller) != nullptr) {
            _port = dynamic_cast<ControllerSerial*>(controller)->GetPort();
        }
    }
    bool IsOutputable() const
    {
        return !_inactive && _type != "Null" && _port != "NotConnected";
    }
    virtual std::string GetType() const override
    {
        return "Controller";
    }
    virtual bool IsClickable() const override
    {
        return IsOutputable();
    }
};

class OutputTestItem : public TestItemBase
{
    bool _inactive; // true if controller has been deactivated
    std::string _type;
    std::string _port;

public:
    virtual ~OutputTestItem() {}
    OutputTestItem(Output* output) : TestItemBase()
    {
        _type = output->GetType();
        _inactive = !output->IsEnabled();
        _absoluteStartChannel = output->GetStartChannel();
        _absoluteEndChannel = output->GetEndChannel();
        _name = output->GetLongDescription();
        _port = output->GetCommPort();
    }
    bool IsOutputable() const
    {
        return !_inactive && _type != "NULL" && _port != "NotConnected";
    }
    virtual std::string GetType() const override { return "Output"; }
    virtual bool IsClickable() const override { return IsOutputable(); }
};
#pragma endregion

#pragma region ModelTestItems
class SubModelTestItem : public TestItemBase
{
    SubModel* _subModel;
    std::string _modelName;
    std::string _subModelName;
    long _nodes;
    bool _channelsAvailable;

public:
    virtual ~SubModelTestItem()
    {}
    SubModelTestItem(const std::string& name, SubModel* subModel, bool channelsAvailable, bool useLongName) :
        TestItemBase()
    {
        if (useLongName) {
            _subModelName = subModel->GetFullName();
        } else {
            _subModelName = subModel->GetName();
        }
        _subModel = subModel;
        _modelName = subModel->GetParent()->GetName();
        _channelsAvailable = channelsAvailable;

        _nodes = _subModel->GetNodeCount();
        _absoluteStartChannel = _subModel->GetFirstChannel() + 1;
        _absoluteEndChannel = _subModel->GetLastChannel() + 1;

        if (_absoluteEndChannel - _absoluteStartChannel + 1 != _nodes * _subModel->GetChanCountPerNode()) {
            // channels are not contiguous
            for (int i = 0; i < _nodes; i++) {
                // I am not sure this is right
                int32_t sc = _subModel->NodeStartChannel(i);
                for (int j = 0; j < _subModel->GetChanCountPerNode(); j++) {
                    _nonContiguousChannels.push_back(sc + 1 + j);
                }
            }
            _absoluteStartChannel = -1;
            _absoluteEndChannel = -1;
        }

        _name = "";
        if (!_channelsAvailable) {
            _name += "UNAVAILABLE ";
        }
        _name += _subModelName;
        if (_nodes > 0) {
            if (_nodes == 1) {
                _name += " [1]";
            } else {
                _name += " [1-" + std::string(wxString::Format(wxT("%ld"), _nodes)) + "]";
            }
        }
        if (_absoluteStartChannel < 1) {
            // dont add anything
        } else if (_absoluteEndChannel <= _absoluteStartChannel) {
            _name += " (" + std::string(wxString::Format(wxT("%ld"), _absoluteStartChannel)) + ")";
        } else {
            _name += " (" + std::string(wxString::Format(wxT("%ld"), _absoluteStartChannel)) + "-" + std::string(wxString::Format(wxT("%ld"), _absoluteEndChannel)) + ")";
        }
    }
    virtual bool IsClickable() const override
    {
        return _subModel != nullptr && _channelsAvailable;
    }
    virtual std::string GetType() const override
    {
        return "SubModel";
    }
    std::string GetModelName() const
    {
        return _modelName;
    }
};

inline bool SubModelTICompare(const SubModelTestItem* a, const SubModelTestItem* b)
{
    return NumberAwareStringCompare(a->GetName(), b->GetName()) == -1;
}

class ModelTestItem : public TestItemBase
{
    std::string _modelName;
    long _nodes = 0;
    long _nodeOffset = 0;
    bool _channelsAvailable = 0;
    std::list<SubModelTestItem*> _subModels;
    int _channelsPerNode = 0;
    std::string _channelColours;

public:
    virtual ~ModelTestItem()
    {
        while (_subModels.size() > 0) {
            delete _subModels.front();
            _subModels.pop_front();
        }
    }
    // Give up ownership of the submodel items without deleting them. Used when
    // the tree they live in is torn down: on the Models tab each submodel is a
    // tree node that the tree will free, so we must not also free it here.
    void ReleaseSubModels() { _subModels.clear(); }
    ModelTestItem(const std::string& name, const std::string& modelSuffix, ModelManager& modelManager, bool channelsAvailable, int nodes = -1, long startChannel = -1, long endChannel = -1, long nodeOffset = 0) :
        TestItemBase()
    {
        _modelName = name;
        _channelsAvailable = channelsAvailable;
        Model* model = modelManager[_modelName];

        if (model != nullptr) {
            _channelsPerNode = model->GetChanCountPerNode();
            if (_channelsPerNode == 1) {
                _channelColours = wxString(Model::EncodeColour(model->GetNodeMaskColor(0))).ToStdString() + "   ";
            } else if (_channelsPerNode == 4) {
                auto rgb = model->GetRGBOrder();
                auto wrgb = "W" + rgb;
                auto rgbw = rgb + "W";
                auto st = model->GetStringType();
                if (Contains(st, wrgb)) {
                    _channelColours = "W" + rgb + "  ";
                } else {
                    _channelColours = rgb + "W  ";
                }
            } else {
                _channelColours = model->GetRGBOrder() + "   ";
            }

            if (nodes == -1) {
                for (const auto& it : model->GetSubModels()) {
                    _subModels.push_back(new SubModelTestItem(it->GetFullName(), (SubModel*)it, channelsAvailable, false));
                }
                _subModels.sort(SubModelTICompare);
            }

            if (nodes == -1) {
                _nodes = model->GetNodeCount();
                _absoluteStartChannel = model->GetFirstChannel() + 1;
                _absoluteEndChannel = model->GetLastChannel() + 1;
                _nodeOffset = 0;
            } else {
                _nodeOffset = nodeOffset;
                _nodes = nodes;
                _absoluteStartChannel = startChannel;
                _absoluteEndChannel = endChannel;
            }

            if (_absoluteEndChannel - _absoluteStartChannel + 1 != _nodes * model->GetChanCountPerNode()) {
                // channels are not contiguous
                for (long i = 0; i < _nodes; i++) {
                    // I am not sure this is right
                    long sc = model->NodeStartChannel(i + _nodeOffset);
                    for (int j = 0; j < model->GetChanCountPerNode(); j++) {
                        _nonContiguousChannels.push_back(sc + j + 1);
                    }
                }
                _absoluteStartChannel = -1;
                _absoluteEndChannel = -1;
            }

            _name = "";
            if (!_channelsAvailable) {
                _name += "UNAVAILABLE ";
            }
            _name += _modelName;
            if (modelSuffix != "") {
                _name += " : " + modelSuffix;
            }

            if (_nodes > 0) {
                if (_nodes == 1) {
                    _name += " [1]";
                } else {
                    _name += " [1-" + std::string(wxString::Format(wxT("%ld"), _nodes)) + "]";
                }
            }
            if (_absoluteStartChannel < 1) {
                // dont add anything
            } else if (_absoluteEndChannel <= _absoluteStartChannel) {
                _name += " (" + std::string(wxString::Format(wxT("%ld"), _absoluteStartChannel)) + ")";
            } else {
                _name += " (" + std::string(wxString::Format(wxT("%ld"), _absoluteStartChannel)) + "-" + std::string(wxString::Format(wxT("%ld"), _absoluteEndChannel)) + ")";
            }
        } else {
            _channelsAvailable = false;
            _name = "Unknown model '" + _modelName + "'";
            _channelColours = "    ";
        }
    }
    std::list<SubModelTestItem*> GetSubModels() const
    {
        return _subModels;
    }
    char GetModelAbsoluteChannelColour(long ch)
    {
        if (ch < _absoluteStartChannel || ch > _absoluteEndChannel)
            return ' ';

        ch -= _absoluteStartChannel;
        return _channelColours[ch % _channelsPerNode];
    }
    std::string GetModelName() const
    {
        return _modelName;
    }
    long GetNodes() const
    {
        return _nodes;
    }
    int GetChannelsPerNode() const
    {
        return _channelsPerNode;
    }
    bool ContainsChannelRange(long start, long end) const
    {
        if (_nonContiguousChannels.size() == 0) {
            return (_absoluteStartChannel <= end && _absoluteEndChannel >= start);
        } else {
            for (const auto it : _nonContiguousChannels) {
                if (it >= start && it <= end)
                    return true;
            }
            return false;
        }
    }

    long GetNodeAbsoluteChannel(long node) const
    {
        if (_nonContiguousChannels.size() != 0) {
            return _nonContiguousChannels[node * _channelsPerNode];
        } else {
            return _absoluteStartChannel + node * _channelsPerNode;
        }
    }
    virtual bool IsClickable() const override
    {
        return _channelsAvailable;
    }
    virtual std::string GetType() const override
    {
        return "Model";
    }
};

inline bool ModelTICompare(const ModelTestItem* a, const ModelTestItem* b)
{
    return NumberAwareStringCompare(a->GetName(), b->GetName()) == -1;
}
#pragma endregion

#pragma region ModelGroupTestItems
class ModelGroupTestItem;
inline bool ModelGroupTICompare(const ModelGroupTestItem* a, const ModelGroupTestItem* b);

class ModelGroupTestItem : public TestItemBase
{
    std::string _modelGroupName;
    bool _channelsAvailable;
    std::list<ModelTestItem*> _models;
    std::list<ModelGroupTestItem*> _modelGroups;
    std::list<SubModelTestItem*> _subModels;

public:
    virtual ~ModelGroupTestItem()
    {
        while (_models.size() > 0) {
            delete _models.front();
            _models.pop_front();
        }
        // while (_subModels.size() > 0)
        //{
        //     delete _subModels.front();
        //     _subModels.pop_front();
        // }
        // while (_modelGroups.size() > 0)
        //{
        //     delete _modelGroups.front();
        //     _modelGroups.pop_front();
        // }
    }
    // Give up ownership of the member model items without deleting them. Used
    // when the Model Groups tree is torn down: each member model is a tree node
    // the tree will free, so we must not also free it here.
    void ReleaseModels() { _models.clear(); }
    ModelGroupTestItem(const std::string name, ModelManager& modelManager, bool channelsAvailable) :
        TestItemBase()
    {
        _modelGroupName = name;
        _channelsAvailable = channelsAvailable;
        ModelGroup* modelGroup = (ModelGroup*)modelManager[_modelGroupName];

        if (modelGroup != nullptr) {
            // channels are not likely contiguous
            for (const auto& it : modelGroup->Models()) {
                if (it->GetDisplayAs() != DisplayAsType::ModelGroup && it->GetDisplayAs() != DisplayAsType::SubModel) {
                    _models.push_back(new ModelTestItem(it->GetName(), "", modelManager, channelsAvailable));

                    long nodes = it->GetNodeCount();
                    for (int i = 0; i < nodes; i++) {
                        // I am not sure this is right
                        long sc = it->NodeStartChannel(i);
                        for (int j = 0; j < it->GetChanCountPerNode(); j++) {
                            _nonContiguousChannels.push_back(sc + 1 + j);
                        }
                    }
                } else if (it->GetDisplayAs() == DisplayAsType::ModelGroup) {
                    _modelGroups.push_back(new ModelGroupTestItem(it->GetName(), modelManager, channelsAvailable));
                    long ch = _modelGroups.back()->GetFirstChannel();
                    while (ch > 0) {
                        _nonContiguousChannels.push_back(ch);
                        ch = _modelGroups.back()->GetNextChannel();
                    }
                } else {
                    _subModels.push_back(new SubModelTestItem(it->GetFullName(), (SubModel*)it, channelsAvailable, true));
                    long ch = _subModels.back()->GetFirstChannel();
                    while (ch > 0) {
                        _nonContiguousChannels.push_back(ch);
                        ch = _subModels.back()->GetNextChannel();
                    }
                }
            }

            _name = "";
            if (!_channelsAvailable) {
                _name += "UNAVAILABLE ";
            }
            _name += _modelGroupName;
        } else {
            _channelsAvailable = false;
            _name = "Unknown model group '" + _modelGroupName + "'";
        }
    }
    std::list<ModelGroupTestItem*> GetModelGroups() const
    {
        return _modelGroups;
    }
    std::list<SubModelTestItem*> GetSubModels() const
    {
        return _subModels;
    }
    std::list<ModelTestItem*> GetModels() const
    {
        return _models;
    }
    virtual bool IsClickable() const override
    {
        return _channelsAvailable;
    }
    virtual std::string GetType() const override
    {
        return "ModelGroup";
    }
};

inline bool ModelGroupTICompare(const ModelGroupTestItem* a, const ModelGroupTestItem* b)
{
    return NumberAwareStringCompare(a->GetName(), b->GetName()) == -1;
}
#pragma endregion

#pragma region ControllerTestItems

class CPR_SRTestItem : public TestItemBase
{
    bool _channelsAvailable = false;
    std::list<ModelTestItem*> _models;
    std::string _srName;
    char _letter;

public:
    CPR_SRTestItem(char letter, UDControllerPort* pud, ModelManager& modelManager, bool channelsAvailable, int nodes, long startChannel, long endChannel) :
        TestItemBase()
    {
        _letter = letter;
        _srName = "No Remote";
        if (letter != ' ') {
            _srName = "Smart Remote " + wxString(letter);
        }
        _channelsAvailable = channelsAvailable;
        _name = "";
        if (!_channelsAvailable) {
            _name += "UNAVAILABLE ";
        }
        _name += _srName;
        if (_channelsAvailable) {
            _name += wxString::Format(" (%ld-%ld)", startChannel, endChannel);
        }

        _absoluteStartChannel = startChannel;
        _absoluteEndChannel = endChannel;
    }

    virtual ~CPR_SRTestItem()
    {
    }
    virtual bool IsClickable() const override
    {
        return _channelsAvailable;
    }
    virtual std::string GetType() const override
    {
        return "SR";
    }
    std::list<ModelTestItem*> GetModels() const
    {
        return _models;
    }
    char GetLetter() const
    {
        return _letter;
    }
    void AddModel(ModelTestItem* m)
    {
        _models.push_back(m);
    }
};

class CPR_PortTestItem : public TestItemBase
{
    bool _channelsAvailable = false;
    std::list<CPR_SRTestItem*> _remotes;
    std::string _portName;
    uint16_t _port = 0xFFFF;
    int _pixels{ 0 };

    CPR_SRTestItem* GetSmartRemote(char srl, UDControllerPort* pud, ModelManager& modelManager, bool channelsAvailable)
    {
        for (auto& it : _remotes) {
            if (it->GetLetter() == srl)
                return it;
        }

        // sr does not exist so we need to create it
        int srNodes = 0;
        long srStartChannel = -1;
        long srEndChannel = -1;

        for (const auto& it : pud->GetModels()) {
            int nodes = it->Channels() / it->GetChannelsPerPixel();
            long startChannel = it->GetStartChannel();
            long endChannel = it->GetEndChannel();
            int sr = it->GetSmartRemoteLetter();

            if (sr == srl) {
                srNodes += nodes;
                if (srStartChannel == -1 || startChannel < srStartChannel) {
                    srStartChannel = startChannel;
                }
                if (srEndChannel == -1 || endChannel > srEndChannel) {
                    srEndChannel = endChannel;
                }
            }
        }
        _remotes.push_back(new CPR_SRTestItem(srl, pud, modelManager, channelsAvailable, srNodes, srStartChannel, srEndChannel));

        return _remotes.back();
    }

public:
    CPR_PortTestItem(const std::string name, UDControllerPort* pud, ModelManager& modelManager, bool channelsAvailable) :
        TestItemBase()
    {
        _portName = name;
        _channelsAvailable = channelsAvailable && pud != nullptr && pud->GetFirstModel() != nullptr;
        _name = "";
        if (!_channelsAvailable) {
            _name += "UNAVAILABLE ";
        }
        _name += _portName;
        if (_channelsAvailable) {
            // GetStartChannel/GetEndChannel return int; %ld needs long, and the
            // wx debug format validator traps on the mismatch. Cast to match.
            _name += wxString::Format(" (%ld-%ld)", (long)pud->GetStartChannel(), (long)pud->GetEndChannel());
        }

        _absoluteStartChannel = pud->GetStartChannel();
        _absoluteEndChannel = pud->GetEndChannel();
        _port = pud->GetPort();
        _pixels = pud->Pixels();

        for (const auto& it : pud->GetModels()) {
            int nodes = it->Channels() / it->GetChannelsPerPixel();
            long startChannel = it->GetStartChannel();
            long endChannel = it->GetEndChannel();
            long nodeOffset = (startChannel - it->GetModel()->GetFirstChannel() - 1) / it->GetChannelsPerPixel();
            char srl = it->GetSmartRemoteLetter();

            auto sr = GetSmartRemote(srl, pud, modelManager, _channelsAvailable);

            sr->AddModel(new ModelTestItem(it->GetModel()->GetName(), it->GetName(), modelManager, channelsAvailable, nodes, startChannel, endChannel, nodeOffset));
        }
    }

    virtual ~CPR_PortTestItem(){
    }
    virtual bool IsClickable() const override
    {
        return _channelsAvailable;
    }
    virtual std::string GetType() const override
    {
        return "Port";
    }
    std::list<CPR_SRTestItem*> GetRemotes() const
    {
        return _remotes;
    }
    uint16_t GetPort() const
    {
        return _port;
    }
};

class CPR_ControllerTestItem : public TestItemBase
{
    bool _channelsAvailable = false;
    std::string _controllerName;
    std::list<CPR_PortTestItem*> _ports;
    int _pixelPorts{ 0 };
    int _serialPorts{ 0 };
    UDController* _cud = nullptr; // owned - built for us in PopulateControllerTree

public:
    virtual ~CPR_ControllerTestItem()
    {
        // The port items (and their UDControllerPort* views into _cud) live in
        // child tree nodes, which wxTreeListModelNode::~ destroys before this
        // (parent) node's client data, so it is safe to free _cud here.
        delete _cud;
    }
    CPR_ControllerTestItem(const std::string name, ControllerCaps* caps, UDController* cud, OutputManager& outputManager, ModelManager& modelManager) :
        TestItemBase()
    {
        _cud = cud;
        _controllerName = name;
        Controller* controller = outputManager.GetController(name);

        if (controller != nullptr) {
            if (caps != nullptr) {
                _channelsAvailable = controller->IsActive() && (caps->GetMaxPixelPort() > 0 || caps->GetMaxSerialPort());
                for (auto p = 0; p < caps->GetMaxPixelPort(); p++) {
                    auto pud = cud->GetControllerPixelPort(p + 1);
                    _ports.push_back(new CPR_PortTestItem(wxString::Format("Pixel Port %d", p + 1), pud, modelManager, _channelsAvailable));
                }
                for (auto p = 0; p < caps->GetMaxSerialPort(); p++) {
                    auto pud = cud->GetControllerSerialPort(p + 1);
                    _ports.push_back(new CPR_PortTestItem(caps->GetSerialPortLabel(p + 1), pud, modelManager, _channelsAvailable));
                }
                // adapters plugged into the controller, where models are on them
                for (int p : caps->GetExtraSerialPorts()) {
                    if (cud->HasSerialPort(p) && cud->GetControllerSerialPort(p)->GetModelCount() > 0) {
                        _ports.push_back(new CPR_PortTestItem(caps->GetSerialPortLabel(p), cud->GetControllerSerialPort(p), modelManager, _channelsAvailable));
                    }
                }
                _pixelPorts = caps->GetMaxPixelPort();
                _serialPorts = caps->GetMaxSerialPort();
            } else {
                _channelsAvailable = controller->IsActive() && (cud->GetMaxPixelPort() > 0 || cud->GetMaxSerialPort());
                for (auto p = 0; p < cud->GetMaxPixelPort(); ++p) {
                    auto pud = cud->GetControllerPixelPort(p + 1);
                    _ports.push_back(new CPR_PortTestItem(wxString::Format("Pixel Port %d", p + 1), pud, modelManager, _channelsAvailable));
                }
                for (auto p = 0; p < cud->GetMaxSerialPort(); ++p) {
                    auto pud = cud->GetControllerSerialPort(p + 1);
                    _ports.push_back(new CPR_PortTestItem(wxString::Format("Serial Port %d", p + 1), pud, modelManager, _channelsAvailable));
                }
                _pixelPorts = cud->GetMaxPixelPort();
                _serialPorts = cud->GetMaxSerialPort();
            }

            _name = "";
            if (!_channelsAvailable) {
                _name += "UNAVAILABLE ";
            }
            _name += controller->GetLongDescription();
            _absoluteStartChannel = controller->GetStartChannel();
            _absoluteEndChannel = controller->GetEndChannel();

        } else {
            _channelsAvailable = false;
            _name = "Unknown controller '" + _controllerName + "'";
        }
    }
    std::list<CPR_PortTestItem*> GetPorts() const
    {
        return _ports;
    }
    virtual bool IsClickable() const override
    {
        return _channelsAvailable;
    }
    virtual std::string GetType() const override
    {
        return "Controller";
    }
};

#pragma endregion
#pragma endregion

#pragma region ConstDest
// Test Dialog Methods
const long PixelTestDialog::ID_TREELISTCTRL_Outputs = wxNewId();
const long PixelTestDialog::ID_TREELISTCTRL_ModelGroups = wxNewId();
const long PixelTestDialog::ID_TREELISTCTRL_Models = wxNewId();
const long PixelTestDialog::ID_TREELISTCTRL_Controllers = wxNewId();
const long PixelTestDialog::ID_MNU_TEST_SELECTALL = wxNewId();
const long PixelTestDialog::ID_MNU_TEST_DESELECTALL = wxNewId();
const long PixelTestDialog::ID_MNU_SELECTHIGH = wxNewId();
const long PixelTestDialog::ID_MNU_DESELECTHIGH = wxNewId();
const long PixelTestDialog::ID_MNU_TEST_SELECTN = wxNewId();
const long PixelTestDialog::ID_MNU_TEST_DESELECTN = wxNewId();
const long PixelTestDialog::ID_MNU_TEST_NUMBER = wxNewId();
const long PixelTestDialog::ID_FILTER_DEBOUNCE = wxNewId();

//(*IdInit(PixelTestDialog)
const long PixelTestDialog::ID_BUTTON_Load = wxNewId();
const long PixelTestDialog::ID_BUTTON_Save = wxNewId();
const long PixelTestDialog::ID_PANEL3 = wxNewId();
const long PixelTestDialog::ID_PANEL6 = wxNewId();
const long PixelTestDialog::ID_PANEL7 = wxNewId();
const long PixelTestDialog::ID_STATICTEXT8 = wxNewId();
const long PixelTestDialog::ID_CHOICE1 = wxNewId();
const long PixelTestDialog::ID_PANEL11 = wxNewId();
const long PixelTestDialog::ID_PANEL5 = wxNewId();
const long PixelTestDialog::ID_PANEL4 = wxNewId();
const long PixelTestDialog::ID_NOTEBOOK1 = wxNewId();
const long PixelTestDialog::ID_PANEL1 = wxNewId();
const long PixelTestDialog::ID_CHECKBOX_OutputToLights = wxNewId();
const long PixelTestDialog::ID_CHECKBOX1 = wxNewId();
const long PixelTestDialog::ID_STATICTEXT2 = wxNewId();
const long PixelTestDialog::ID_RADIOBUTTON_Standard_Off = wxNewId();
const long PixelTestDialog::ID_RADIOBUTTON_Standard_Chase = wxNewId();
const long PixelTestDialog::ID_RADIOBUTTON_Standard_Chase13 = wxNewId();
const long PixelTestDialog::ID_RADIOBUTTON_Standard_Chase14 = wxNewId();
const long PixelTestDialog::ID_RADIOBUTTON_Standard_Chase15 = wxNewId();
const long PixelTestDialog::ID_RADIOBUTTON_Standard_Alternate = wxNewId();
const long PixelTestDialog::ID_RADIOBUTTON_Standard_Twinke5 = wxNewId();
const long PixelTestDialog::ID_RADIOBUTTON_Standard_Twinkle10 = wxNewId();
const long PixelTestDialog::ID_RADIOBUTTON_Standard_Twinkle25 = wxNewId();
const long PixelTestDialog::ID_RADIOBUTTON_Standard_Twinkle50 = wxNewId();
const long PixelTestDialog::ID_RADIOBUTTON_Standard_Shimmer = wxNewId();
const long PixelTestDialog::ID_RADIOBUTTON_Standard_Background = wxNewId();
const long PixelTestDialog::ID_STATICTEXT3 = wxNewId();
const long PixelTestDialog::ID_SLIDER_Standard_Background = wxNewId();
const long PixelTestDialog::ID_STATICTEXT4 = wxNewId();
const long PixelTestDialog::ID_SLIDER_Standard_Highlight = wxNewId();
const long PixelTestDialog::ID_PANEL8 = wxNewId();
const long PixelTestDialog::ID_STATICTEXT5 = wxNewId();
const long PixelTestDialog::ID_RADIOBUTTON_RGB_Off = wxNewId();
const long PixelTestDialog::ID_RADIOBUTTON_RGB_Chase = wxNewId();
const long PixelTestDialog::ID_RADIOBUTTON_RGB_Chase13 = wxNewId();
const long PixelTestDialog::ID_RADIOBUTTON_RGB_Chase14 = wxNewId();
const long PixelTestDialog::ID_RADIOBUTTON_RGB_Chase15 = wxNewId();
const long PixelTestDialog::ID_RADIOBUTTON_RGB_Alternate = wxNewId();
const long PixelTestDialog::ID_RADIOBUTTON_RGB_Twinkle5 = wxNewId();
const long PixelTestDialog::ID_RADIOBUTTON_RGB_Twinkle10 = wxNewId();
const long PixelTestDialog::ID_RADIOBUTTON_RGB_Twinkle25 = wxNewId();
const long PixelTestDialog::ID_RADIOBUTTON_RGB_Twinkle50 = wxNewId();
const long PixelTestDialog::ID_RADIOBUTTON_RGB_Shimmer = wxNewId();
const long PixelTestDialog::ID_RADIOBUTTON_RGB_Background = wxNewId();
const long PixelTestDialog::ID_SLIDER1 = wxNewId();
const long PixelTestDialog::ID_SLIDER2 = wxNewId();
const long PixelTestDialog::ID_SLIDER3 = wxNewId();
const long PixelTestDialog::ID_SLIDER4 = wxNewId();
const long PixelTestDialog::ID_SLIDER5 = wxNewId();
const long PixelTestDialog::ID_SLIDER6 = wxNewId();
const long PixelTestDialog::ID_PANEL9 = wxNewId();
const long PixelTestDialog::ID_STATICTEXT6 = wxNewId();
const long PixelTestDialog::ID_RADIOBUTTON_RGBCycle_Off = wxNewId();
const long PixelTestDialog::ID_RADIOBUTTON_RGBCycle_ABC = wxNewId();
const long PixelTestDialog::ID_RADIOBUTTON_RGBCycle_ABCAll = wxNewId();
const long PixelTestDialog::ID_RADIOBUTTON_RGBCycle_ABCAllNone = wxNewId();
const long PixelTestDialog::ID_RADIOBUTTON_RGBCycle_MixedColors = wxNewId();
const long PixelTestDialog::ID_RADIOBUTTON_RGBCycle_RGBW = wxNewId();
const long PixelTestDialog::ID_CHECKBOX2 = wxNewId();
const long PixelTestDialog::ID_PANEL10 = wxNewId();
const long PixelTestDialog::ID_STATICTEXT9 = wxNewId();
const long PixelTestDialog::ID_RADIOBUTTON_CONTROLLER_OFF = wxNewId();
const long PixelTestDialog::ID_RADIOBUTTON_CONTROLLER_CYCLEPORTS = wxNewId();
const long PixelTestDialog::ID_RADIOBUTTON_CONTROLLER_PIXELCOUNT = wxNewId();
const long PixelTestDialog::ID_PANEL12 = wxNewId();
const long PixelTestDialog::ID_NOTEBOOK2 = wxNewId();
const long PixelTestDialog::ID_STATICTEXT1 = wxNewId();
const long PixelTestDialog::ID_SLIDER_Speed = wxNewId();
const long PixelTestDialog::ID_PANEL2 = wxNewId();
const long PixelTestDialog::ID_SPLITTERWINDOW1 = wxNewId();
const long PixelTestDialog::ID_STATICTEXT7 = wxNewId();
const long PixelTestDialog::ID_TIMER1 = wxNewId();
//*)

BEGIN_EVENT_TABLE(PixelTestDialog,wxDialog)
	//(*EventTable(PixelTestDialog)
	//*)
END_EVENT_TABLE()

// Constructor

PixelTestDialog::PixelTestDialog(xLightsFrame* parent, OutputManager* outputManager, wxFileName networkFile, ModelManager* modelManager, wxWindowID id) :
    mPointSize(PIXEL_SIZE_ON_DIALOGS)
{
    _lastModel = nullptr;
    _outputManager = outputManager;
    _networkFile = networkFile;
    _modelManager = modelManager;
    _checkChannelList = false;
    _cascading = false;

    //(*Initialize(PixelTestDialog)
    wxBoxSizer* BoxSizer1;
    wxBoxSizer* BoxSizer2;
    wxBoxSizer* BoxSizer3;
    wxBoxSizer* BoxSizer4;
    wxFlexGridSizer* FlexGridSizer10;
    wxFlexGridSizer* FlexGridSizer11;
    wxFlexGridSizer* FlexGridSizer12;
    wxFlexGridSizer* FlexGridSizer13;
    wxFlexGridSizer* FlexGridSizer14;
    wxFlexGridSizer* FlexGridSizer15;
    wxFlexGridSizer* FlexGridSizer16;
    wxFlexGridSizer* FlexGridSizer17;
    wxFlexGridSizer* FlexGridSizer1;
    wxFlexGridSizer* FlexGridSizer2;
    wxFlexGridSizer* FlexGridSizer3;
    wxFlexGridSizer* FlexGridSizer44;
    wxFlexGridSizer* FlexGridSizer4;
    wxFlexGridSizer* FlexGridSizer5;
    wxFlexGridSizer* FlexGridSizer6;
    wxFlexGridSizer* FlexGridSizer7;
    wxFlexGridSizer* FlexGridSizer8;
    wxFlexGridSizer* FlexGridSizer9;
    wxStaticBoxSizer* StaticBoxSizer1;
    wxStaticBoxSizer* StaticBoxSizer2;

    Create(parent, wxID_ANY, _("Test Lights"), wxDefaultPosition, wxDefaultSize, wxDEFAULT_DIALOG_STYLE|wxRESIZE_BORDER|wxMAXIMIZE_BOX, _T("wxID_ANY"));
    SetClientSize(wxDefaultSize);
    FlexGridSizer1 = new wxFlexGridSizer(2, 1, 0, 0);
    FlexGridSizer1->AddGrowableCol(0);
    FlexGridSizer1->AddGrowableRow(0);
    SplitterWindow1 = new wxSplitterWindow(this, ID_SPLITTERWINDOW1, wxDefaultPosition, wxDefaultSize, wxSP_3D|wxSP_LIVE_UPDATE, _T("ID_SPLITTERWINDOW1"));
    SplitterWindow1->SetSashGravity(0.5);
    Panel1 = new wxPanel(SplitterWindow1, ID_PANEL1, wxPoint(95,46), wxDefaultSize, wxTAB_TRAVERSAL, _T("ID_PANEL1"));
    FlexGridSizer2 = new wxFlexGridSizer(0, 1, 0, 0);
    FlexGridSizer2->AddGrowableCol(0);
    FlexGridSizer2->AddGrowableRow(0);
    Notebook1 = new wxNotebook(Panel1, ID_NOTEBOOK1, wxDefaultPosition, wxDefaultSize, 0, _T("ID_NOTEBOOK1"));
    Notebook1->SetMinSize(wxDLG_UNIT(Panel1,wxSize(200,200)));
    Panel_Outputs = new wxPanel(Notebook1, ID_PANEL3, wxDefaultPosition, wxDefaultSize, wxTAB_TRAVERSAL, _T("ID_PANEL3"));
    FlexGridSizer_Outputs = new wxFlexGridSizer(0, 1, 0, 0);
    FlexGridSizer_Outputs->AddGrowableCol(0);
    FlexGridSizer4 = new wxFlexGridSizer(0, 2, 0, 0);
    Button_Load = new wxButton(Panel_Outputs, ID_BUTTON_Load, _("Load Selection..."), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_BUTTON_Load"));
    FlexGridSizer4->Add(Button_Load, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 2);
    Button_Save = new wxButton(Panel_Outputs, ID_BUTTON_Save, _("Save Selection..."), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_BUTTON_Save"));
    FlexGridSizer4->Add(Button_Save, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
    FlexGridSizer_Outputs->Add(FlexGridSizer4, 1, wxALL|wxEXPAND, 5);
    Panel_Outputs->SetSizer(FlexGridSizer_Outputs);
    Panel_ModelGroups = new wxPanel(Notebook1, ID_PANEL6, wxDefaultPosition, wxDefaultSize, wxTAB_TRAVERSAL, _T("ID_PANEL6"));
    FlexGridSizer_ModelGroups = new wxFlexGridSizer(0, 1, 0, 0);
    FlexGridSizer_ModelGroups->AddGrowableCol(0);
    FlexGridSizer_ModelGroups->AddGrowableRow(0);
    Panel_ModelGroups->SetSizer(FlexGridSizer_ModelGroups);
    Panel_Models = new wxPanel(Notebook1, ID_PANEL7, wxDefaultPosition, wxDefaultSize, wxTAB_TRAVERSAL, _T("ID_PANEL7"));
    FlexGridSizer_Models = new wxFlexGridSizer(0, 1, 0, 0);
    FlexGridSizer_Models->AddGrowableCol(0);
    FlexGridSizer_Models->AddGrowableRow(0);
    Panel_Models->SetSizer(FlexGridSizer_Models);
    Panel_Model = new wxPanel(Notebook1, ID_PANEL5, wxPoint(210,20), wxDefaultSize, wxTAB_TRAVERSAL, _T("ID_PANEL5"));
    FlexGridSizer15 = new wxFlexGridSizer(2, 1, 0, 0);
    FlexGridSizer15->AddGrowableCol(0);
    FlexGridSizer15->AddGrowableRow(1);
    FlexGridSizer16 = new wxFlexGridSizer(0, 2, 0, 0);
    FlexGridSizer16->AddGrowableCol(1);
    StaticText7 = new wxStaticText(Panel_Model, ID_STATICTEXT8, _("Model:"), wxDefaultPosition, wxDefaultSize, 0, _T("ID_STATICTEXT8"));
    FlexGridSizer16->Add(StaticText7, 1, wxALL|wxEXPAND, 5);
    Choice_VisualModel = new wxChoice(Panel_Model, ID_CHOICE1, wxDefaultPosition, wxDefaultSize, 0, 0, 0, wxDefaultValidator, _T("ID_CHOICE1"));
    FlexGridSizer16->Add(Choice_VisualModel, 1, wxALL|wxEXPAND, 5);
    FlexGridSizer15->Add(FlexGridSizer16, 1, wxALL|wxEXPAND, 5);
    FlexGridSizer44 = new wxFlexGridSizer(1, 1, 0, 0);
    FlexGridSizer44->AddGrowableCol(0);
    FlexGridSizer44->AddGrowableRow(0);
    Panel_VisualModel = new wxPanel(Panel_Model, ID_PANEL11, wxDefaultPosition, wxDefaultSize, wxTAB_TRAVERSAL, _T("ID_PANEL11"));
    FlexGridSizer_VisualModelSizer = new wxFlexGridSizer(0, 1, 0, 0);
    FlexGridSizer_VisualModelSizer->AddGrowableCol(0);
    FlexGridSizer_VisualModelSizer->AddGrowableRow(0);
    Panel_VisualModel->SetSizer(FlexGridSizer_VisualModelSizer);
    FlexGridSizer44->Add(Panel_VisualModel, 1, wxALL|wxEXPAND, 5);
    FlexGridSizer15->Add(FlexGridSizer44, 1, wxALL|wxEXPAND, 5);
    Panel_Model->SetSizer(FlexGridSizer15);
    Panel_Controllers = new wxPanel(Notebook1, ID_PANEL4, wxDefaultPosition, wxDefaultSize, wxTAB_TRAVERSAL, _T("ID_PANEL4"));
    FlexGridSizer_Controllers = new wxFlexGridSizer(0, 1, 0, 0);
    FlexGridSizer_Controllers->AddGrowableCol(0);
    FlexGridSizer_Controllers->AddGrowableRow(0);
    Panel_Controllers->SetSizer(FlexGridSizer_Controllers);
    Notebook1->AddPage(Panel_Outputs, _("Outputs"), false);
    Notebook1->AddPage(Panel_ModelGroups, _("Model Groups"), false);
    Notebook1->AddPage(Panel_Models, _("Models"), false);
    Notebook1->AddPage(Panel_Model, _("Pick on Model"), false);
    Notebook1->AddPage(Panel_Controllers, _("Controllers"), false);
    FlexGridSizer2->Add(Notebook1, 1, wxALL|wxEXPAND, 5);
    Panel1->SetSizer(FlexGridSizer2);
    Panel2 = new wxPanel(SplitterWindow1, ID_PANEL2, wxDefaultPosition, wxDefaultSize, wxTAB_TRAVERSAL, _T("ID_PANEL2"));
    FlexGridSizer3 = new wxFlexGridSizer(0, 1, 0, 0);
    FlexGridSizer3->AddGrowableCol(0);
    FlexGridSizer3->AddGrowableRow(1);
    FlexGridSizer14 = new wxFlexGridSizer(0, 1, 0, 0);
    CheckBox_OutputToLights = new wxCheckBox(Panel2, ID_CHECKBOX_OutputToLights, _("Output to lights"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_CHECKBOX_OutputToLights"));
    CheckBox_OutputToLights->SetValue(false);
    FlexGridSizer14->Add(CheckBox_OutputToLights, 1, wxALL|wxEXPAND, 2);
    CheckBox_SuppressUnusedOutputs = new wxCheckBox(Panel2, ID_CHECKBOX1, _("Don\'t send data to unused outputs"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_CHECKBOX1"));
    CheckBox_SuppressUnusedOutputs->SetValue(false);
    FlexGridSizer14->Add(CheckBox_SuppressUnusedOutputs, 1, wxALL|wxEXPAND, 2);
    FlexGridSizer3->Add(FlexGridSizer14, 1, wxALL|wxEXPAND, 5);
    Notebook2 = new wxNotebook(Panel2, ID_NOTEBOOK2, wxDefaultPosition, wxDefaultSize, 0, _T("ID_NOTEBOOK2"));
    PanelStandard = new wxScrolledWindow(Notebook2, ID_PANEL8, wxDefaultPosition, wxDefaultSize, wxTAB_TRAVERSAL|wxVSCROLL|wxHSCROLL, _T("ID_PANEL8"));
    FlexGridSizer6 = new wxFlexGridSizer(1, 4, 0, 0);
    FlexGridSizer6->AddGrowableCol(3);
    FlexGridSizer6->AddGrowableRow(0);
    FlexGridSizer7 = new wxFlexGridSizer(0, 1, 0, 0);
    FlexGridSizer7->AddGrowableCol(0);
    StaticText2 = new wxStaticText(PanelStandard, ID_STATICTEXT2, _("Function"), wxDefaultPosition, wxDefaultSize, 0, _T("ID_STATICTEXT2"));
    FlexGridSizer7->Add(StaticText2, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 2);
    RadioButton_Standard_Off = new wxRadioButton(PanelStandard, ID_RADIOBUTTON_Standard_Off, _("Off"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_RADIOBUTTON_Standard_Off"));
    FlexGridSizer7->Add(RadioButton_Standard_Off, 1, wxALL|wxEXPAND, 5);
    RadioButton_Standard_Chase = new wxRadioButton(PanelStandard, ID_RADIOBUTTON_Standard_Chase, _("Chase"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_RADIOBUTTON_Standard_Chase"));
    FlexGridSizer7->Add(RadioButton_Standard_Chase, 1, wxALL|wxEXPAND, 5);
    RadioButton_Standard_Chase13 = new wxRadioButton(PanelStandard, ID_RADIOBUTTON_Standard_Chase13, _("Chase 1/3"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_RADIOBUTTON_Standard_Chase13"));
    FlexGridSizer7->Add(RadioButton_Standard_Chase13, 1, wxALL|wxEXPAND, 5);
    RadioButton_Standard_Chase14 = new wxRadioButton(PanelStandard, ID_RADIOBUTTON_Standard_Chase14, _("Chase 1/4"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_RADIOBUTTON_Standard_Chase14"));
    FlexGridSizer7->Add(RadioButton_Standard_Chase14, 1, wxALL|wxEXPAND, 5);
    RadioButton_Standard_Chase15 = new wxRadioButton(PanelStandard, ID_RADIOBUTTON_Standard_Chase15, _("Chase 1/5"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_RADIOBUTTON_Standard_Chase15"));
    FlexGridSizer7->Add(RadioButton_Standard_Chase15, 1, wxALL|wxEXPAND, 5);
    RadioButton_Standard_Alternate = new wxRadioButton(PanelStandard, ID_RADIOBUTTON_Standard_Alternate, _("Alternate"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_RADIOBUTTON_Standard_Alternate"));
    FlexGridSizer7->Add(RadioButton_Standard_Alternate, 1, wxALL|wxEXPAND, 5);
    RadioButton_Standard_Twinkle5 = new wxRadioButton(PanelStandard, ID_RADIOBUTTON_Standard_Twinke5, _("Twinkle 5%"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_RADIOBUTTON_Standard_Twinke5"));
    FlexGridSizer7->Add(RadioButton_Standard_Twinkle5, 1, wxALL|wxEXPAND, 5);
    RadioButton_Standard_Twinkle10 = new wxRadioButton(PanelStandard, ID_RADIOBUTTON_Standard_Twinkle10, _("Twinkle 10%"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_RADIOBUTTON_Standard_Twinkle10"));
    FlexGridSizer7->Add(RadioButton_Standard_Twinkle10, 1, wxALL|wxEXPAND, 5);
    RadioButton_Standard_Twinkle25 = new wxRadioButton(PanelStandard, ID_RADIOBUTTON_Standard_Twinkle25, _("Twinkle 25%"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_RADIOBUTTON_Standard_Twinkle25"));
    FlexGridSizer7->Add(RadioButton_Standard_Twinkle25, 1, wxALL|wxEXPAND, 5);
    RadioButton_Standard_Twinkle50 = new wxRadioButton(PanelStandard, ID_RADIOBUTTON_Standard_Twinkle50, _("Twinkle 50%"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_RADIOBUTTON_Standard_Twinkle50"));
    FlexGridSizer7->Add(RadioButton_Standard_Twinkle50, 1, wxALL|wxEXPAND, 5);
    RadioButton_Standard_Shimmer = new wxRadioButton(PanelStandard, ID_RADIOBUTTON_Standard_Shimmer, _("Shimmer"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_RADIOBUTTON_Standard_Shimmer"));
    FlexGridSizer7->Add(RadioButton_Standard_Shimmer, 1, wxALL|wxEXPAND, 5);
    RadioButton_Standard_Background = new wxRadioButton(PanelStandard, ID_RADIOBUTTON_Standard_Background, _("Background Only"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_RADIOBUTTON_Standard_Background"));
    FlexGridSizer7->Add(RadioButton_Standard_Background, 1, wxALL|wxEXPAND, 5);
    FlexGridSizer6->Add(FlexGridSizer7, 1, wxALL|wxEXPAND, 2);
    FlexGridSizer6->Add(-1,-1,1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 2);
    BoxSizer1 = new wxBoxSizer(wxHORIZONTAL);
    FlexGridSizer8 = new wxFlexGridSizer(2, 1, 0, 0);
    FlexGridSizer8->AddGrowableCol(0);
    FlexGridSizer8->AddGrowableRow(1);
    StaticText3 = new wxStaticText(PanelStandard, ID_STATICTEXT3, _("Background\nIntensity"), wxDefaultPosition, wxDefaultSize, 0, _T("ID_STATICTEXT3"));
    FlexGridSizer8->Add(StaticText3, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 2);
    Slider_Standard_Background = new wxSlider(PanelStandard, ID_SLIDER_Standard_Background, 0, 0, 255, wxDefaultPosition, wxDefaultSize, wxSL_VERTICAL|wxSL_LABELS|wxSL_INVERSE|wxBORDER_SIMPLE, wxDefaultValidator, _T("ID_SLIDER_Standard_Background"));
    FlexGridSizer8->Add(Slider_Standard_Background, 1, wxALL|wxEXPAND, 5);
    BoxSizer1->Add(FlexGridSizer8, 1, wxALL|wxEXPAND, 5);
    FlexGridSizer9 = new wxFlexGridSizer(2, 1, 0, 0);
    FlexGridSizer9->AddGrowableCol(0);
    FlexGridSizer9->AddGrowableRow(1);
    StaticText4 = new wxStaticText(PanelStandard, ID_STATICTEXT4, _("Highlight\nIntensity"), wxDefaultPosition, wxDefaultSize, 0, _T("ID_STATICTEXT4"));
    FlexGridSizer9->Add(StaticText4, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 2);
    Slider_Standard_Highlight = new wxSlider(PanelStandard, ID_SLIDER_Standard_Highlight, 255, 0, 255, wxDefaultPosition, wxDefaultSize, wxSL_VERTICAL|wxSL_LABELS|wxSL_INVERSE|wxBORDER_SIMPLE, wxDefaultValidator, _T("ID_SLIDER_Standard_Highlight"));
    FlexGridSizer9->Add(Slider_Standard_Highlight, 1, wxALL|wxEXPAND, 5);
    BoxSizer1->Add(FlexGridSizer9, 1, wxALL|wxEXPAND, 5);
    FlexGridSizer6->Add(BoxSizer1, 1, wxALL|wxEXPAND, 2);
    FlexGridSizer6->Add(-1,-1,1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
    PanelStandard->SetSizer(FlexGridSizer6);
    PanelRGB = new wxScrolledWindow(Notebook2, ID_PANEL9, wxDefaultPosition, wxDefaultSize, wxTAB_TRAVERSAL|wxVSCROLL|wxHSCROLL, _T("ID_PANEL9"));
    FlexGridSizer10 = new wxFlexGridSizer(1, 4, 0, 0);
    FlexGridSizer10->AddGrowableCol(3);
    FlexGridSizer10->AddGrowableRow(0);
    FlexGridSizer11 = new wxFlexGridSizer(0, 1, 0, 0);
    FlexGridSizer11->AddGrowableCol(0);
    StaticText5 = new wxStaticText(PanelRGB, ID_STATICTEXT5, _("Function"), wxDefaultPosition, wxDefaultSize, 0, _T("ID_STATICTEXT5"));
    FlexGridSizer11->Add(StaticText5, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 2);
    RadioButton_RGB_Off = new wxRadioButton(PanelRGB, ID_RADIOBUTTON_RGB_Off, _("Off"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_RADIOBUTTON_RGB_Off"));
    FlexGridSizer11->Add(RadioButton_RGB_Off, 1, wxALL|wxEXPAND, 5);
    RadioButton_RGB_Chase = new wxRadioButton(PanelRGB, ID_RADIOBUTTON_RGB_Chase, _("Chase"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_RADIOBUTTON_RGB_Chase"));
    FlexGridSizer11->Add(RadioButton_RGB_Chase, 1, wxALL|wxEXPAND, 5);
    RadioButton_RGB_Chase13 = new wxRadioButton(PanelRGB, ID_RADIOBUTTON_RGB_Chase13, _("Chase 1/3"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_RADIOBUTTON_RGB_Chase13"));
    FlexGridSizer11->Add(RadioButton_RGB_Chase13, 1, wxALL|wxEXPAND, 5);
    RadioButton_RGB_Chase14 = new wxRadioButton(PanelRGB, ID_RADIOBUTTON_RGB_Chase14, _("Chase 1/4"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_RADIOBUTTON_RGB_Chase14"));
    FlexGridSizer11->Add(RadioButton_RGB_Chase14, 1, wxALL|wxEXPAND, 5);
    RadioButton_RGB_Chase15 = new wxRadioButton(PanelRGB, ID_RADIOBUTTON_RGB_Chase15, _("Chase 1/5"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_RADIOBUTTON_RGB_Chase15"));
    FlexGridSizer11->Add(RadioButton_RGB_Chase15, 1, wxALL|wxEXPAND, 5);
    RadioButton_RGB_Alternate = new wxRadioButton(PanelRGB, ID_RADIOBUTTON_RGB_Alternate, _("Alternate"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_RADIOBUTTON_RGB_Alternate"));
    FlexGridSizer11->Add(RadioButton_RGB_Alternate, 1, wxALL|wxEXPAND, 5);
    RadioButton_RGB_Twinkle5 = new wxRadioButton(PanelRGB, ID_RADIOBUTTON_RGB_Twinkle5, _("Twinkle 5%"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_RADIOBUTTON_RGB_Twinkle5"));
    FlexGridSizer11->Add(RadioButton_RGB_Twinkle5, 1, wxALL|wxEXPAND, 5);
    RadioButton_RGB_Twinkle10 = new wxRadioButton(PanelRGB, ID_RADIOBUTTON_RGB_Twinkle10, _("Twinkle 10%"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_RADIOBUTTON_RGB_Twinkle10"));
    FlexGridSizer11->Add(RadioButton_RGB_Twinkle10, 1, wxALL|wxEXPAND, 5);
    RadioButton_RGB_Twinkle25 = new wxRadioButton(PanelRGB, ID_RADIOBUTTON_RGB_Twinkle25, _("Twinkle 25%"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_RADIOBUTTON_RGB_Twinkle25"));
    FlexGridSizer11->Add(RadioButton_RGB_Twinkle25, 1, wxALL|wxEXPAND, 5);
    RadioButton_RGB_Twinkle50 = new wxRadioButton(PanelRGB, ID_RADIOBUTTON_RGB_Twinkle50, _("Twinkle 50%"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_RADIOBUTTON_RGB_Twinkle50"));
    FlexGridSizer11->Add(RadioButton_RGB_Twinkle50, 1, wxALL|wxEXPAND, 5);
    RadioButton_RGB_Shimmer = new wxRadioButton(PanelRGB, ID_RADIOBUTTON_RGB_Shimmer, _("Shimmer"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_RADIOBUTTON_RGB_Shimmer"));
    FlexGridSizer11->Add(RadioButton_RGB_Shimmer, 1, wxALL|wxEXPAND, 5);
    RadioButton_RGB_Background = new wxRadioButton(PanelRGB, ID_RADIOBUTTON_RGB_Background, _("Background Only"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_RADIOBUTTON_RGB_Background"));
    FlexGridSizer11->Add(RadioButton_RGB_Background, 1, wxALL|wxEXPAND, 5);
    FlexGridSizer10->Add(FlexGridSizer11, 1, wxALL|wxEXPAND, 2);
    FlexGridSizer10->Add(-1,-1,1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
    BoxSizer2 = new wxBoxSizer(wxVERTICAL);
    BoxSizer3 = new wxBoxSizer(wxHORIZONTAL);
    StaticBoxSizer1 = new wxStaticBoxSizer(wxHORIZONTAL, PanelRGB, _("Background Color"));
    Slider_RGB_BG_R = new wxSlider(PanelRGB, ID_SLIDER1, 0, 0, 255, wxDefaultPosition, wxDefaultSize, wxSL_VERTICAL|wxSL_LABELS|wxSL_INVERSE, wxDefaultValidator, _T("ID_SLIDER1"));
    StaticBoxSizer1->Add(Slider_RGB_BG_R, 1, wxALL|wxEXPAND, 5);
    Slider_RGB_BG_G = new wxSlider(PanelRGB, ID_SLIDER2, 0, 0, 255, wxDefaultPosition, wxDefaultSize, wxSL_VERTICAL|wxSL_LABELS|wxSL_INVERSE, wxDefaultValidator, _T("ID_SLIDER2"));
    StaticBoxSizer1->Add(Slider_RGB_BG_G, 1, wxALL|wxEXPAND, 5);
    Slider_RGB_BG_B = new wxSlider(PanelRGB, ID_SLIDER3, 0, 0, 255, wxDefaultPosition, wxDefaultSize, wxSL_VERTICAL|wxSL_LABELS|wxSL_INVERSE, wxDefaultValidator, _T("ID_SLIDER3"));
    StaticBoxSizer1->Add(Slider_RGB_BG_B, 1, wxALL|wxEXPAND, 5);
    BoxSizer3->Add(StaticBoxSizer1, 1, wxALL|wxEXPAND, 5);
    BoxSizer2->Add(BoxSizer3, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
    BoxSizer4 = new wxBoxSizer(wxHORIZONTAL);
    StaticBoxSizer2 = new wxStaticBoxSizer(wxHORIZONTAL, PanelRGB, _("Highlight Color"));
    Slider_RGB_H_R = new wxSlider(PanelRGB, ID_SLIDER4, 255, 0, 255, wxDefaultPosition, wxDefaultSize, wxSL_VERTICAL|wxSL_LABELS|wxSL_INVERSE, wxDefaultValidator, _T("ID_SLIDER4"));
    StaticBoxSizer2->Add(Slider_RGB_H_R, 1, wxALL|wxEXPAND, 5);
    Slider_RGB_H_G = new wxSlider(PanelRGB, ID_SLIDER5, 255, 0, 255, wxDefaultPosition, wxDefaultSize, wxSL_VERTICAL|wxSL_LABELS|wxSL_INVERSE, wxDefaultValidator, _T("ID_SLIDER5"));
    StaticBoxSizer2->Add(Slider_RGB_H_G, 1, wxALL|wxEXPAND, 5);
    Slider_RGB_H_B = new wxSlider(PanelRGB, ID_SLIDER6, 255, 0, 255, wxDefaultPosition, wxDefaultSize, wxSL_VERTICAL|wxSL_LABELS|wxSL_INVERSE, wxDefaultValidator, _T("ID_SLIDER6"));
    StaticBoxSizer2->Add(Slider_RGB_H_B, 1, wxALL|wxEXPAND, 5);
    BoxSizer4->Add(StaticBoxSizer2, 1, wxALL|wxEXPAND, 5);
    BoxSizer2->Add(BoxSizer4, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
    FlexGridSizer10->Add(BoxSizer2, 1, wxALL|wxEXPAND, 5);
    PanelRGB->SetSizer(FlexGridSizer10);
    PanelRGBCycle = new wxScrolledWindow(Notebook2, ID_PANEL10, wxDefaultPosition, wxDefaultSize, wxTAB_TRAVERSAL|wxVSCROLL|wxHSCROLL, _T("ID_PANEL10"));
    FlexGridSizer12 = new wxFlexGridSizer(0, 2, 0, 0);
    FlexGridSizer12->AddGrowableRow(0);
    FlexGridSizer13 = new wxFlexGridSizer(0, 1, 0, 0);
    StaticText6 = new wxStaticText(PanelRGBCycle, ID_STATICTEXT6, _("Function"), wxDefaultPosition, wxDefaultSize, 0, _T("ID_STATICTEXT6"));
    FlexGridSizer13->Add(StaticText6, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
    RadioButton_RGBCycle_Off = new wxRadioButton(PanelRGBCycle, ID_RADIOBUTTON_RGBCycle_Off, _("Off"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_RADIOBUTTON_RGBCycle_Off"));
    FlexGridSizer13->Add(RadioButton_RGBCycle_Off, 1, wxALL|wxEXPAND, 5);
    RadioButton_RGBCycle_ABC = new wxRadioButton(PanelRGBCycle, ID_RADIOBUTTON_RGBCycle_ABC, _("A-B-C"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_RADIOBUTTON_RGBCycle_ABC"));
    FlexGridSizer13->Add(RadioButton_RGBCycle_ABC, 1, wxALL|wxEXPAND, 5);
    RadioButton_RGBCycle_ABCAll = new wxRadioButton(PanelRGBCycle, ID_RADIOBUTTON_RGBCycle_ABCAll, _("A-B-C-All"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_RADIOBUTTON_RGBCycle_ABCAll"));
    FlexGridSizer13->Add(RadioButton_RGBCycle_ABCAll, 1, wxALL|wxEXPAND, 5);
    RadioButton_RGBCycle_ABCAllNone = new wxRadioButton(PanelRGBCycle, ID_RADIOBUTTON_RGBCycle_ABCAllNone, _("A-B-C-All-None"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_RADIOBUTTON_RGBCycle_ABCAllNone"));
    FlexGridSizer13->Add(RadioButton_RGBCycle_ABCAllNone, 1, wxALL|wxEXPAND, 5);
    RadioButton_RGBCycle_MixedColors = new wxRadioButton(PanelRGBCycle, ID_RADIOBUTTON_RGBCycle_MixedColors, _("Mixed Colors"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_RADIOBUTTON_RGBCycle_MixedColors"));
    FlexGridSizer13->Add(RadioButton_RGBCycle_MixedColors, 1, wxALL|wxEXPAND, 5);
    RadioButton_RGBCycle_RGBW = new wxRadioButton(PanelRGBCycle, ID_RADIOBUTTON_RGBCycle_RGBW, _("R-G-B-W"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_RADIOBUTTON_RGBCycle_RGBW"));
    FlexGridSizer13->Add(RadioButton_RGBCycle_RGBW, 1, wxALL|wxEXPAND, 5);
    CheckBox_Tag50th = new wxCheckBox(PanelRGBCycle, ID_CHECKBOX2, _("Tag every 50th node white @ 50%"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_CHECKBOX2"));
    CheckBox_Tag50th->SetValue(false);
    CheckBox_Tag50th->SetToolTip(_("This is really only useful if you are testing a single model"));
    FlexGridSizer13->Add(CheckBox_Tag50th, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
    FlexGridSizer12->Add(FlexGridSizer13, 1, wxALL|wxEXPAND, 5);
    PanelRGBCycle->SetSizer(FlexGridSizer12);

    FlexGridSizer12->Fit(PanelRGBCycle);
    FlexGridSizer12->SetSizeHints(PanelRGBCycle);
    PanelController = new wxScrolledWindow(Notebook2, ID_PANEL12, wxDefaultPosition, wxDefaultSize, wxTAB_TRAVERSAL|wxVSCROLL|wxHSCROLL, _T("ID_PANEL12"));
    FlexGridSizer17 = new wxFlexGridSizer(0, 1, 0, 0);
    StaticText8 = new wxStaticText(PanelController, ID_STATICTEXT9, _("Function"), wxDefaultPosition, wxDefaultSize, 0, _T("ID_STATICTEXT9"));
    FlexGridSizer17->Add(StaticText8, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
    RadioButton_Controller_Off = new wxRadioButton(PanelController, ID_RADIOBUTTON_CONTROLLER_OFF, _("Off"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_RADIOBUTTON_CONTROLLER_OFF"));
    FlexGridSizer17->Add(RadioButton_Controller_Off, 1, wxALL|wxALIGN_LEFT|wxALIGN_CENTER_VERTICAL, 5);
    RadioButton_Controller_CyclePorts = new wxRadioButton(PanelController, ID_RADIOBUTTON_CONTROLLER_CYCLEPORTS, _("Port Cycle"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_RADIOBUTTON_CONTROLLER_CYCLEPORTS"));
    FlexGridSizer17->Add(RadioButton_Controller_CyclePorts, 1, wxALL|wxALIGN_LEFT|wxALIGN_CENTER_VERTICAL, 5);
    RadioButton_Controller_PixelCount = new wxRadioButton(PanelController, ID_RADIOBUTTON_CONTROLLER_PIXELCOUNT, _("10 Pixel Blocks"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_RADIOBUTTON_CONTROLLER_PIXELCOUNT"));
    FlexGridSizer17->Add(RadioButton_Controller_PixelCount, 1, wxALL|wxALIGN_LEFT|wxALIGN_CENTER_VERTICAL, 5);
    PanelController->SetSizer(FlexGridSizer17);
    FlexGridSizer17->Fit(PanelController);
    FlexGridSizer17->SetSizeHints(PanelController);

    Notebook2->AddPage(PanelStandard, _("Standard"), false);
    Notebook2->AddPage(PanelRGB, _("RGB"), false);
    Notebook2->AddPage(PanelRGBCycle, _("RGB Cycle"), false);
    Notebook2->AddPage(PanelController, _("Controller"), false);
    FlexGridSizer3->Add(Notebook2, 1, wxALL|wxEXPAND, 5);
    FlexGridSizer5 = new wxFlexGridSizer(0, 2, 0, 0);
    FlexGridSizer5->AddGrowableCol(1);
    StaticText1 = new wxStaticText(Panel2, ID_STATICTEXT1, _("Speed"), wxDefaultPosition, wxDefaultSize, 0, _T("ID_STATICTEXT1"));
    FlexGridSizer5->Add(StaticText1, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
    Slider_Speed = new wxSlider(Panel2, ID_SLIDER_Speed, 50, 0, 100, wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_SLIDER_Speed"));
    FlexGridSizer5->Add(Slider_Speed, 1, wxALL|wxEXPAND, 2);
    FlexGridSizer3->Add(FlexGridSizer5, 1, wxALL|wxEXPAND, 5);
    Panel2->SetSizer(FlexGridSizer3);
    SplitterWindow1->SplitVertically(Panel1, Panel2);
    FlexGridSizer1->Add(SplitterWindow1, 1, wxALL|wxEXPAND, 2);
    StatusBar1 = new wxStaticText(this, ID_STATICTEXT7, wxEmptyString, wxDefaultPosition, wxDefaultSize, wxBORDER_DOUBLE, _T("ID_STATICTEXT7"));
    FlexGridSizer1->Add(StatusBar1, 1, wxALL|wxEXPAND, 2);
    SetSizer(FlexGridSizer1);
    Timer1.SetOwner(this, ID_TIMER1);
    Timer1.SetName("PixelTestTimer");
    FlexGridSizer1->SetSizeHints(this);

    Connect(ID_BUTTON_Load, wxEVT_COMMAND_BUTTON_CLICKED, (wxObjectEventFunction)&PixelTestDialog::OnButton_LoadClick);
    Connect(ID_BUTTON_Save, wxEVT_COMMAND_BUTTON_CLICKED, (wxObjectEventFunction)&PixelTestDialog::OnButton_SaveClick);
    Connect(ID_CHOICE1, wxEVT_COMMAND_CHOICE_SELECTED, (wxObjectEventFunction)&PixelTestDialog::OnChoice_VisualModelSelect);
    Connect(ID_NOTEBOOK1, wxEVT_COMMAND_NOTEBOOK_PAGE_CHANGED, (wxObjectEventFunction)&PixelTestDialog::OnNotebook1PageChanged);
    Connect(ID_CHECKBOX_OutputToLights, wxEVT_COMMAND_CHECKBOX_CLICKED, (wxObjectEventFunction)&PixelTestDialog::OnCheckBox_OutputToLightsClick);
    Connect(ID_CHECKBOX1, wxEVT_COMMAND_CHECKBOX_CLICKED, (wxObjectEventFunction)&PixelTestDialog::OnCheckBox_SuppressUnusedOutputsClick);
    Connect(ID_CHECKBOX2, wxEVT_COMMAND_CHECKBOX_CLICKED, (wxObjectEventFunction)&PixelTestDialog::OnCheckBox_Tag50thClick);
    Connect(ID_TIMER1, wxEVT_TIMER, (wxObjectEventFunction)&PixelTestDialog::OnTimer1Trigger);
    Connect(wxID_ANY, wxEVT_CLOSE_WINDOW, (wxObjectEventFunction)&PixelTestDialog::OnClose);
    //*)

    SetSize(wxSystemSettings::GetMetric(wxSYS_SCREEN_X) * 3 / 4, wxSystemSettings::GetMetric(wxSYS_SCREEN_Y) * 3 / 4);

    SplitterWindow1->SetMinimumPaneSize(FromDIP(100));
    // Small enough to leave Close on the screen; the test pages scroll when they don't fit.
    SplitterWindow1->SetMinSize(FromDIP(wxSize(600, 380)));
    Notebook2->SetMinSize(FromDIP(wxSize(200, 200)));
    for (auto* page : { PanelStandard, PanelRGB, PanelRGBCycle, PanelController }) {
        page->SetScrollRate(FromDIP(10), FromDIP(10));
    }
    for (auto* label : { StaticText2, StaticText5, StaticText6, StaticText8 }) {
        wxSizerItem* item = label->GetContainingSizer()->GetItem(label);
        item->SetFlag(wxALL | wxALIGN_LEFT);
        item->SetBorder(5);
    }

    auto labelSlider = [this](wxSlider* slider, const wxString& text) {
        wxSizer* sizer = slider->GetContainingSizer();
        size_t index = 0;
        while (sizer->GetItem(index)->GetWindow() != slider) {
            ++index;
        }
        sizer->Detach(slider);
        auto* label = new wxStaticText(PanelRGB, wxID_ANY, text);
        label->MoveBeforeInTabOrder(slider);
        auto* column = new wxBoxSizer(wxVERTICAL);
        column->Add(label, 0, wxALIGN_CENTER_HORIZONTAL);
        slider->SetMinSize(wxSize(-1, FromDIP(100)));
        column->Add(slider, 1, wxEXPAND);
        sizer->Insert(index, column, 1, wxALL | wxEXPAND, FromDIP(5));
    };
    for (auto* slider : { Slider_RGB_BG_R, Slider_RGB_H_R }) {
        labelSlider(slider, _("Red"));
    }
    for (auto* slider : { Slider_RGB_BG_G, Slider_RGB_H_G }) {
        labelSlider(slider, _("Green"));
    }
    for (auto* slider : { Slider_RGB_BG_B, Slider_RGB_H_B }) {
        labelSlider(slider, _("Blue"));
    }

    // Closing has to go through OnClose, which stops the output and saves the settings.
    auto* closeButton = new wxButton(this, wxID_CANCEL, _("Close"));
    closeButton->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { Close(); });
    GetSizer()->Detach(StatusBar1);
    auto* bottomRow = new wxBoxSizer(wxHORIZONTAL);
    bottomRow->Add(StatusBar1, 1, wxALIGN_CENTER_VERTICAL);
    bottomRow->Add(closeButton, 0, wxLEFT | wxALIGN_CENTER_VERTICAL, FromDIP(10));
    GetSizer()->Add(bottomRow, 0, wxALL | wxEXPAND, FromDIP(5));
    GetSizer()->SetSizeHints(this);

    TreeListCtrl_Outputs = new wxTreeListCtrl(Panel_Outputs, ID_TREELISTCTRL_Outputs, wxPoint(0, 0), Panel_Outputs->GetSize(), wxTR_FULL_ROW_HIGHLIGHT | wxTR_DEFAULT_STYLE | wxTL_CHECKBOX | wxTL_USER_3STATE, _T("ID_TREELISTCTRL_Outputs"));
    FlexGridSizer_Outputs->Add(TreeListCtrl_Outputs, 1, wxALL | wxEXPAND, 5);
    FlexGridSizer_Outputs->AddGrowableRow(1);
    TreeListCtrl_Outputs->AppendColumn(L"Select channels ...", FromDIP(500));
    FlexGridSizer_Outputs->Layout();
    TreeListCtrl_Models = new wxTreeListCtrl(Panel_Models, ID_TREELISTCTRL_Models, wxPoint(0, 0), Panel_Models->GetSize(), wxTR_FULL_ROW_HIGHLIGHT | wxTR_DEFAULT_STYLE | wxTL_CHECKBOX | wxTL_USER_3STATE, _T("ID_TREELISTCTRL_Models"));
    FlexGridSizer_Models->Add(TreeListCtrl_Models, 1, wxALL | wxEXPAND, 5);
    TreeListCtrl_Models->AppendColumn(L"Select channels ...", FromDIP(500));
    FlexGridSizer_Models->Layout();
    TreeListCtrl_ModelGroups = new wxTreeListCtrl(Panel_ModelGroups, ID_TREELISTCTRL_ModelGroups, wxPoint(0, 0), Panel_ModelGroups->GetSize(), wxTR_FULL_ROW_HIGHLIGHT | wxTR_DEFAULT_STYLE | wxTL_CHECKBOX | wxTL_USER_3STATE, _T("ID_TREELISTCTRL_ModelGroups"));
    FlexGridSizer_ModelGroups->Add(TreeListCtrl_ModelGroups, 1, wxALL | wxEXPAND, 5);
    TreeListCtrl_ModelGroups->AppendColumn(L"Select channels ...", FromDIP(500));
    FlexGridSizer_ModelGroups->Layout();
    TreeListCtrl_Controllers = new wxTreeListCtrl(Panel_Controllers, ID_TREELISTCTRL_Controllers, wxPoint(0, 0), Panel_Controllers->GetSize(), wxTR_FULL_ROW_HIGHLIGHT | wxTR_DEFAULT_STYLE | wxTL_CHECKBOX | wxTL_USER_3STATE, _T("ID_TREELISTCTRL_Controllers"));
    FlexGridSizer_Controllers->Add(TreeListCtrl_Controllers, 1, wxALL | wxEXPAND, 5);
    TreeListCtrl_Controllers->AppendColumn(L"Select channels ...", FromDIP(500));
    FlexGridSizer_Controllers->Layout();

    // Live name-filter box above each tree. Debounced so a burst of keystrokes
    // triggers a single rebuild of the affected tree.
    _filterDebounceTimer.SetOwner(this, ID_FILTER_DEBOUNCE);
    Bind(wxEVT_TIMER, [this](wxTimerEvent&) {
        wxTreeListCtrl* t = _pendingFilterTree;
        _pendingFilterTree = nullptr;
        if (t != nullptr) RebuildTree(t);
    }, ID_FILTER_DEBOUNCE);
    AddTreeFilter(Panel_Outputs, FlexGridSizer_Outputs, SearchCtrl_Outputs, TreeListCtrl_Outputs);
    AddTreeFilter(Panel_ModelGroups, FlexGridSizer_ModelGroups, SearchCtrl_ModelGroups, TreeListCtrl_ModelGroups);
    AddTreeFilter(Panel_Models, FlexGridSizer_Models, SearchCtrl_Models, TreeListCtrl_Models);
    AddTreeFilter(Panel_Controllers, FlexGridSizer_Controllers, SearchCtrl_Controllers, TreeListCtrl_Controllers);

    // The "Pick on Model" tab picks a single model from a dropdown, which can't be
    // typed into. Add a filter box on the row above it that narrows the
    // dropdown's entries (reaching the wxSmith-owned sizer via the control so
    // we don't have to touch the generated code / .wxs).
    if (wxSizer* modelSizer = Choice_VisualModel->GetContainingSizer()) {
        SearchCtrl_VisualModel = new wxSearchCtrl(Panel_Model, wxID_ANY, wxEmptyString, wxDefaultPosition, wxDefaultSize, wxTE_PROCESS_ENTER);
        SearchCtrl_VisualModel->ShowSearchButton(true);
        SearchCtrl_VisualModel->ShowCancelButton(true);
        SearchCtrl_VisualModel->SetDescriptiveText(_("Filter by name..."));
        modelSizer->Insert(0, new wxStaticText(Panel_Model, wxID_ANY, _("Filter:")), 1, wxALL | wxALIGN_CENTER_VERTICAL, 5);
        modelSizer->GetItem(StaticText7)->SetFlag(wxALL | wxALIGN_CENTER_VERTICAL);
        modelSizer->Insert(1, SearchCtrl_VisualModel, 1, wxALL | wxEXPAND, 5);
        modelSizer->Layout();
        SearchCtrl_VisualModel->Bind(wxEVT_TEXT, [this](wxCommandEvent& event) {
            ApplyVisualModelFilter();
            event.Skip();
        });
    }

    // add checkbox events
    Connect(ID_TREELISTCTRL_Outputs, wxEVT_COMMAND_CHECKLISTBOX_TOGGLED, (wxObjectEventFunction)&PixelTestDialog::OnTreeListCtrlCheckboxtoggled);
    Connect(ID_TREELISTCTRL_Outputs, wxEVT_COMMAND_TREELIST_ITEM_CHECKED, (wxObjectEventFunction)&PixelTestDialog::OnTreeListCtrlCheckboxtoggled);
    Connect(ID_TREELISTCTRL_Outputs, wxEVT_COMMAND_TREELIST_SELECTION_CHANGED, (wxObjectEventFunction)&PixelTestDialog::OnTreeListCtrlItemSelected);
    Connect(ID_TREELISTCTRL_Outputs, wxEVT_COMMAND_TREELIST_ITEM_EXPANDING, (wxObjectEventFunction)&PixelTestDialog::OnTreeListCtrlItemExpanding);
    Connect(ID_TREELISTCTRL_Outputs, wxEVT_TREELIST_ITEM_CONTEXT_MENU, (wxObjectEventFunction)&PixelTestDialog::OnContextMenu);
    Connect(ID_TREELISTCTRL_ModelGroups, wxEVT_COMMAND_CHECKLISTBOX_TOGGLED, (wxObjectEventFunction)&PixelTestDialog::OnTreeListCtrlCheckboxtoggled);
    Connect(ID_TREELISTCTRL_ModelGroups, wxEVT_COMMAND_TREELIST_ITEM_CHECKED, (wxObjectEventFunction)&PixelTestDialog::OnTreeListCtrlCheckboxtoggled);
    Connect(ID_TREELISTCTRL_ModelGroups, wxEVT_COMMAND_TREELIST_SELECTION_CHANGED, (wxObjectEventFunction)&PixelTestDialog::OnTreeListCtrlItemSelected);
    Connect(ID_TREELISTCTRL_ModelGroups, wxEVT_COMMAND_TREELIST_ITEM_EXPANDING, (wxObjectEventFunction)&PixelTestDialog::OnTreeListCtrlItemExpanding);
    Connect(ID_TREELISTCTRL_ModelGroups, wxEVT_TREELIST_ITEM_CONTEXT_MENU, (wxObjectEventFunction)&PixelTestDialog::OnContextMenu);
    Connect(ID_TREELISTCTRL_Models, wxEVT_COMMAND_CHECKLISTBOX_TOGGLED, (wxObjectEventFunction)&PixelTestDialog::OnTreeListCtrlCheckboxtoggled);
    Connect(ID_TREELISTCTRL_Models, wxEVT_COMMAND_TREELIST_ITEM_CHECKED, (wxObjectEventFunction)&PixelTestDialog::OnTreeListCtrlCheckboxtoggled);
    Connect(ID_TREELISTCTRL_Models, wxEVT_COMMAND_TREELIST_SELECTION_CHANGED, (wxObjectEventFunction)&PixelTestDialog::OnTreeListCtrlItemSelected);
    Connect(ID_TREELISTCTRL_Models, wxEVT_COMMAND_TREELIST_ITEM_EXPANDING, (wxObjectEventFunction)&PixelTestDialog::OnTreeListCtrlItemExpanding);
    Connect(ID_TREELISTCTRL_Models, wxEVT_TREELIST_ITEM_CONTEXT_MENU, (wxObjectEventFunction)&PixelTestDialog::OnContextMenu);
    Connect(ID_TREELISTCTRL_Controllers, wxEVT_COMMAND_CHECKLISTBOX_TOGGLED, (wxObjectEventFunction)&PixelTestDialog::OnTreeListCtrlCheckboxtoggled);
    Connect(ID_TREELISTCTRL_Controllers, wxEVT_COMMAND_TREELIST_ITEM_CHECKED, (wxObjectEventFunction)&PixelTestDialog::OnTreeListCtrlCheckboxtoggled);
    Connect(ID_TREELISTCTRL_Controllers, wxEVT_COMMAND_TREELIST_SELECTION_CHANGED, (wxObjectEventFunction)&PixelTestDialog::OnTreeListCtrlItemSelected);
    Connect(ID_TREELISTCTRL_Controllers, wxEVT_COMMAND_TREELIST_ITEM_EXPANDING, (wxObjectEventFunction)&PixelTestDialog::OnTreeListCtrlItemExpanding);
    Connect(ID_TREELISTCTRL_Controllers, wxEVT_TREELIST_ITEM_CONTEXT_MENU, (wxObjectEventFunction)&PixelTestDialog::OnContextMenu);
#ifdef __WXOSX__
    Connect(ID_TREELISTCTRL_Outputs, wxEVT_COMMAND_TREELIST_ITEM_ACTIVATED, (wxObjectEventFunction)&PixelTestDialog::OnTreeListCtrlItemActivated);
    Connect(ID_TREELISTCTRL_ModelGroups, wxEVT_COMMAND_TREELIST_ITEM_ACTIVATED, (wxObjectEventFunction)&PixelTestDialog::OnTreeListCtrlItemActivated);
    Connect(ID_TREELISTCTRL_Models, wxEVT_COMMAND_TREELIST_ITEM_ACTIVATED, (wxObjectEventFunction)&PixelTestDialog::OnTreeListCtrlItemActivated);
    Connect(ID_TREELISTCTRL_Controllers, wxEVT_COMMAND_TREELIST_ITEM_ACTIVATED, (wxObjectEventFunction)&PixelTestDialog::OnTreeListCtrlItemActivated);
#endif

    BuildModelLookup(_modelManager);
    PopulateOutputTree(_outputManager);
    PopulateModelTree(_modelManager);
    PopulateVisualModelTree(_modelManager);
    CreateRightPreview();
    PopulateModelGroupTree(_modelManager);
    PopulateControllerTree(_outputManager, _modelManager);
    DeactivateNotClickableModels(TreeListCtrl_Outputs);
    DeactivateNotClickableModels(TreeListCtrl_Models);
    DeactivateNotClickableModels(TreeListCtrl_ModelGroups);
    DeactivateNotClickableModels(TreeListCtrl_Controllers);

    auto* config = GetXLightsConfig();
    DeserialiseSettings(config->Read("xLightsTestSettings"));

    SetSuspend(CheckBox_SuppressUnusedOutputs->GetValue());

    _starttime = wxDateTime::UNow();

    CheckBox_OutputToLights->SetValue(true);

    wxSize initial = FromDIP(wxSize(1200, 800));
    initial.DecTo(wxDisplay(this).GetClientArea().GetSize());
    SetSize(initial);
    wxPoint loc(-1, -1);
    wxSize sz;
    LoadWindowPosition("xLightsTestDialogPosition", sz, loc);
    if (loc.x != -1) {
        if (sz.GetWidth() < 400)
            sz.SetWidth(400);
        if (sz.GetHeight() < 300)
            sz.SetHeight(300);
        SetPosition(loc);
        SetSize(sz);
        Layout();
    }
    EnsureWindowIsOnScreen(this);

    if (GetConfigBool("OutputActive", false)) {
        DisplayWarning("Another process seems to be outputting to lights right now. This may not generate the result expected.", this);
    }

    UpdateRightPreviewVisibility();
    Timer1.Start(TEST_TIMER_INTERVAL_MS, wxTIMER_CONTINUOUS);
}

void PixelTestDialog::CreateRightPreview()
{
    _rightPreview = new ModelPreview(Panel2);
    _rightPreview->SetMinSize(FromDIP(wxSize(150, 100)));
    // The preview and the test pages share the spare height.
    if (auto* sizer = dynamic_cast<wxFlexGridSizer*>(Notebook2->GetContainingSizer())) {
        sizer->RemoveGrowableRow(1);
        sizer->Insert(1, _rightPreview, 1, wxALL | wxEXPAND, 5);
        sizer->AddGrowableRow(1, 2);
        sizer->AddGrowableRow(2, 3);
    }

    _rightPreview->Connect(wxEVT_LEFT_DOWN, (wxObjectEventFunction)&PixelTestDialog::OnPreviewLeftDown, nullptr, this);
    _rightPreview->Connect(wxEVT_LEFT_UP, (wxObjectEventFunction)&PixelTestDialog::OnPreviewLeftUp, nullptr, this);
    _rightPreview->Connect(wxEVT_MOTION, (wxObjectEventFunction)&PixelTestDialog::OnPreviewMouseMove, nullptr, this);
    _rightPreview->Connect(wxEVT_LEAVE_WINDOW, (wxObjectEventFunction)&PixelTestDialog::OnPreviewMouseLeave, nullptr, this);
    _rightPreview->Connect(wxEVT_LEFT_DCLICK, (wxObjectEventFunction)&PixelTestDialog::OnPreviewLeftDClick, nullptr, this);

    CheckBox_NodeNumbers = new wxCheckBox(Panel2, wxID_ANY, _("Node numbers"));
    _showNodeNumbers = GetConfigBool("PixelTestShowNodeNumbers", true);
    CheckBox_NodeNumbers->SetValue(_showNodeNumbers);
    if (wxSizer* sizer = CheckBox_SuppressUnusedOutputs->GetContainingSizer()) {
        sizer->Add(CheckBox_NodeNumbers, 1, wxALL | wxEXPAND, 2);
    }
    CheckBox_NodeNumbers->Bind(wxEVT_CHECKBOX, [this](wxCommandEvent&) {
        const bool show = CheckBox_NodeNumbers->GetValue();
        Model* m = VisiblePreviewModel();
        if (m != nullptr && m->GetNodeCount() > LARGE_MODEL_NODE_COUNT) {
            if (show) {
                _largeModelsWithNumbers.insert(m->GetName());
            } else {
                _largeModelsWithNumbers.erase(m->GetName());
            }
        } else {
            _showNodeNumbers = show;
            SetConfigBool("PixelTestShowNodeNumbers", show);
        }
        RefreshVisiblePreview();
    });
    Panel2->Layout();
}

// Destructor

PixelTestDialog::~PixelTestDialog()
{
    _filterDebounceTimer.Stop(); // no rebuild after the trees are torn down

    SetSuspend(false);

    // Free all the TestItemBase objects by clearing each tree once (the tree's
    // node destructors delete the client data; ReleaseDualOwnership first hands
    // the two double-owned relationships to the tree so nothing is freed twice).
    TeardownTree(TreeListCtrl_Outputs);
    TeardownTree(TreeListCtrl_ModelGroups);
    TeardownTree(TreeListCtrl_Models);
    TeardownTree(TreeListCtrl_Controllers);

    // need to delete the TreeController.
    Panel_Outputs->RemoveChild(TreeListCtrl_Outputs);
    Panel_Models->RemoveChild(TreeListCtrl_Models);
    Panel_ModelGroups->RemoveChild(TreeListCtrl_ModelGroups);
    Panel_Controllers->RemoveChild(TreeListCtrl_Controllers);

    SaveWindowPosition("xLightsTestDialogPosition", this);

    //(*Destroy(PixelTestDialog)
    //*)
}
#pragma endregion

void PixelTestDialog::DumpSelected()
{
    _channelTracker.Dump();
}

bool PixelTestDialog::AreChannelsAvailable(ModelGroup* modelGroup)
{
    for (const auto& it : modelGroup->Models()) {
        if (!AreChannelsAvailable(it)) {
            return false;
        }
    }

    return true;
}

bool PixelTestDialog::AreChannelsAvailable(Model* model)
{
    int32_t sc = model->GetFirstChannel() + 1;
    int32_t ec = model->GetLastChannel() + 1;
    int32_t current = sc;

    while (current <= ec) {
        int32_t offset;
        auto c = _outputManager->GetController(current, offset);

        if (c == nullptr || c->GetType() == "NULL")
            return false;
        current += c->GetChannels();
    }

    return true;
}

void PixelTestDialog::EnsureControllerUploaded(long absoluteChannel)
{
    if (absoluteChannel <= 0) return;
    if (!CheckBox_OutputToLights->IsChecked()) return;

    int32_t startChannel = 0;
    Controller* ctrl = _outputManager->GetController(absoluteChannel, startChannel);
    if (ctrl == nullptr) return;
    if (!ctrl->IsActive()) return;
    if (_uploadedControllers.count(ctrl->GetName())) return;

    // Re-resolve hostname and open outputs first so GetResolvedIP() is fresh for the upload.
    // Don't mark as done on failure — allow retry on the next selection event.
    if (!_outputManager->StartControllerOutputs(ctrl)) {
        xLightsFrame* f = (xLightsFrame*)GetParent();
        f->SetStatusText(ctrl->GetName() + " - Failed to open output");
        return;
    }

    _uploadedControllers.insert(ctrl->GetName());

    if (ctrl->IsAutoUpload() && ctrl->SupportsAutoUpload()) {
        xLightsFrame* f = (xLightsFrame*)GetParent();
        f->UploadControllerForImmediateOutput(ctrl);
    }
}

void PixelTestDialog::EnsureCheckedControllersUploaded()
{
    long controllerStart = 0;
    long controllerEnd = -1;
    for (long ch : GetCheckedItems()) {
        if (ch >= controllerStart && ch <= controllerEnd) continue;

        int32_t startChannel = 0;
        Controller* ctrl = _outputManager->GetController(ch, startChannel);
        if (ctrl == nullptr) continue;

        controllerStart = ctrl->GetStartChannel();
        controllerEnd = ctrl->GetEndChannel();
        EnsureControllerUploaded(ch);
    }
}

std::list<std::string> PixelTestDialog::GetModelsOnChannels(int start, int end)
{
    std::list<std::string> res;

    for (const auto& it : *_modelManager) {
        Model* m = it.second;
        if (m->GetDisplayAs() != DisplayAsType::ModelGroup) {
            int st = m->GetFirstChannel() + 1;
            int en = m->GetLastChannel() + 1;
            if (start <= en && end >= st) {
                res.push_back(it.first);
            }
        }
    }

    return res;
}

std::string PixelTestDialog::ModelNameForTreeItem(wxTreeListCtrl* tree, wxTreeListItem item)
{
    if (tree == nullptr || !item.IsOk()) return "";
    TestItemBase* selected = (TestItemBase*)tree->GetItemData(item);
    for (wxTreeListItem i = item; i.IsOk() && i != tree->GetRootItem(); i = tree->GetItemParent(i)) {
        TestItemBase* tib = (TestItemBase*)tree->GetItemData(i);
        if (tib == nullptr) continue;
        const std::string type = tib->GetType();
        if (type == "Model") return ((ModelTestItem*)tib)->GetModelName();
        if (type == "SubModel") return ((SubModelTestItem*)tib)->GetModelName();
        if (type == "ModelGroup" || type == "ControllerRoot") return "";
    }
    if (selected == nullptr) return "";
    const long ch = selected->GetStartChannel();
    if (ch < 1) return "";
    auto models = GetModelsOnChannels(ch, ch);
    return models.empty() ? "" : models.front();
}

// Populate the tree functions

#pragma region OutputTab
void PixelTestDialog::AddOutput(wxTreeListItem root, Output* output)
{
    OutputTestItem* oti = new OutputTestItem(output);

    wxTreeListItem c = TreeListCtrl_Outputs->AppendItem(root, oti->GetName(), -1, -1, (wxClientData*)oti);
    oti->SetTreeListItem(c);
    if (oti->IsClickable()) {
        TreeListCtrl_Outputs->AppendItem(c, "Dummy");
    }
}

wxTreeListItem PixelTestDialog::AddController(wxTreeListItem root, Controller* controller)
{
    ControllerTestItem* cti = new ControllerTestItem(controller);

    wxTreeListItem c = TreeListCtrl_Outputs->AppendItem(root, cti->GetName(), -1, -1, (wxClientData*)cti);
    cti->SetTreeListItem(c);
    // if (cti->IsClickable())
    // {
    //     TreeListCtrl_Outputs->AppendItem(c, "Dummy");
    // }
    return c;
}

void PixelTestDialog::PopulateOutputTree(OutputManager* outputManager)
{
    OutputRootTestItem* root = new OutputRootTestItem(outputManager->GetTotalChannels());
    wxTreeListItem r = TreeListCtrl_Outputs->AppendItem(TreeListCtrl_Outputs->GetRootItem(), root->GetName(), -1, -1, (wxClientData*)root);
    root->SetTreeListItem(r);

    for (const auto& c : outputManager->GetControllers()) {
        auto cti = AddController(r, c);
        for (const auto& o : c->GetOutputs()) {
            AddOutput(cti, o);
        }
        TreeListCtrl_Outputs->Expand(cti);
    }

    TreeListCtrl_Outputs->Expand(r);
}
#pragma endregion

#pragma region ModelGroupTab
void PixelTestDialog::AddModelGroup(wxTreeListItem parent, Model* m)
{
    ModelGroupTestItem* modelgroupcontroller = new ModelGroupTestItem(m->GetName(), *_modelManager, AreChannelsAvailable(m));
    wxTreeListItem modelgroupitem = TreeListCtrl_ModelGroups->AppendItem(parent, modelgroupcontroller->GetName(), -1, -1, (wxClientData*)modelgroupcontroller);
    modelgroupcontroller->SetTreeListItem(modelgroupitem);

    if (modelgroupcontroller->IsClickable()) {
        auto models = modelgroupcontroller->GetModels();
        for (const auto& it2 : models) {
            wxTreeListItem modelitem = TreeListCtrl_ModelGroups->AppendItem(modelgroupitem, it2->GetName(), -1, -1, (wxClientData*)it2);
            it2->SetTreeListItem(modelitem);
        }

        auto submodels = modelgroupcontroller->GetSubModels();
        for (const auto& it2 : submodels) {
            wxTreeListItem submodelitem = TreeListCtrl_ModelGroups->AppendItem(modelgroupitem, it2->GetName(), -1, -1, (wxClientData*)it2);
            it2->SetTreeListItem(submodelitem);
        }

        auto groups = modelgroupcontroller->GetModelGroups();
        for (const auto& it : groups) {
            AddModelGroup(modelgroupitem, it);
        }
    }
}

void PixelTestDialog::AddModelGroup(wxTreeListItem parent, ModelGroupTestItem* mgti)
{
    wxTreeListItem modelgroupitem = TreeListCtrl_ModelGroups->AppendItem(parent, mgti->GetName(), -1, -1, (wxClientData*)mgti);
    mgti->SetTreeListItem(modelgroupitem);

    if (mgti->IsClickable()) {
        auto models = mgti->GetModels();
        for (const auto& it2 : models) {
            wxTreeListItem modelitem = TreeListCtrl_ModelGroups->AppendItem(modelgroupitem, it2->GetName(), -1, -1, (wxClientData*)it2);
            it2->SetTreeListItem(modelitem);
        }

        auto submodels = mgti->GetSubModels();
        for (const auto& it2 : submodels) {
            wxTreeListItem submodelitem = TreeListCtrl_ModelGroups->AppendItem(modelgroupitem, it2->GetName(), -1, -1, (wxClientData*)it2);
            it2->SetTreeListItem(submodelitem);
        }

        auto groups = mgti->GetModelGroups();
        for (const auto& it : groups) {
            AddModelGroup(modelgroupitem, it);
        }
    }
}

void PixelTestDialog::PopulateModelGroupTree(ModelManager* modelManager)
{
    for (const auto& it : *_modelManager) {
        Model* m = it.second;

        if (m->GetDisplayAs() == DisplayAsType::ModelGroup) {
            // we found a model group
            AddModelGroup(TreeListCtrl_ModelGroups->GetRootItem(), m);
        }
    }
}
#pragma endregion

#pragma region ControllerTab
void PixelTestDialog::PopulateControllerTree(OutputManager* outputManager, ModelManager* modelManager)
{
    std::list<std::string> controllerNames;
    for (const auto& it : outputManager->GetControllers()) {
        controllerNames.push_back(it->GetName());
    }
    controllerNames.sort(stdlistNumberAwareStringCompare);

    for (const auto& it : controllerNames) {
        Controller* c = outputManager->GetController(it);
        if (c == nullptr) {
            continue;
        }
        auto caps = c->GetControllerCaps();
        auto cud = new UDController(c, outputManager, modelManager, false);
        if (!cud->IsValid()) {
            delete cud; // nothing takes ownership on the invalid path
        } else {
            // we found a controller
            CPR_ControllerTestItem* cti = new CPR_ControllerTestItem(it, caps, cud, *outputManager, *modelManager);
            wxTreeListItem item = TreeListCtrl_Controllers->AppendItem(TreeListCtrl_Controllers->GetRootItem(), cti->GetName(), -1, -1, (wxClientData*)cti);
            cti->SetTreeListItem(item);

            if (cti->GetPorts().size() > 0) {
                for (const auto& it : cti->GetPorts()) {
                    wxTreeListItem portitem = TreeListCtrl_Controllers->AppendItem(item, it->GetName(), -1, -1, (wxClientData*)it);
                    it->SetTreeListItem(portitem);
                    if (it->GetRemotes().size() > 0) {
                        if (it->GetRemotes().size() == 1 && it->GetRemotes().front()->GetLetter() == ' ') {
                            auto models = it->GetRemotes().front()->GetModels();
                            for (const auto& it2 : models) {
                                wxTreeListItem modelitem = TreeListCtrl_Controllers->AppendItem(portitem, it2->GetName(), -1, -1, (wxClientData*)it2);
                                it2->SetTreeListItem(modelitem);
                                if (it2->GetChannelCount() > 0) {
                                    TreeListCtrl_Controllers->AppendItem(modelitem, "Dummy");
                                }
                            }
                        } else {
                            for (const auto& it2 : it->GetRemotes()) {
                                wxTreeListItem sritem = TreeListCtrl_Controllers->AppendItem(portitem, it2->GetName(), -1, -1, (wxClientData*)it2);
                                it2->SetTreeListItem(sritem);
                                auto models = it2->GetModels();
                                for (const auto& it3 : models) {
                                    wxTreeListItem modelitem = TreeListCtrl_Controllers->AppendItem(sritem, it3->GetName(), -1, -1, (wxClientData*)it3);
                                    it3->SetTreeListItem(modelitem);
                                    if (it3->GetChannelCount() > 0) {
                                        TreeListCtrl_Controllers->AppendItem(modelitem, "Dummy");
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
#pragma endregion

#pragma region VisualModelTab
void PixelTestDialog::PopulateVisualModelTree(ModelManager* modelManager)
{
    _modelPreview = new ModelPreview(Panel_VisualModel);
    _modelPreview->SetMinSize(FromDIP(wxSize(150, 150)));
    FlexGridSizer_VisualModelSizer->Add(_modelPreview, 1, wxALL | wxEXPAND, 0);
    FlexGridSizer_VisualModelSizer->Fit(Panel_VisualModel);
    FlexGridSizer_VisualModelSizer->SetSizeHints(Panel_VisualModel);

    _modelPreview->Connect(wxEVT_LEFT_DOWN, (wxObjectEventFunction)&PixelTestDialog::OnPreviewLeftDown, nullptr, this);
    _modelPreview->Connect(wxEVT_LEFT_UP, (wxObjectEventFunction)&PixelTestDialog::OnPreviewLeftUp, nullptr, this);
    _modelPreview->Connect(wxEVT_MOTION, (wxObjectEventFunction)&PixelTestDialog::OnPreviewMouseMove, nullptr, this);
    _modelPreview->Connect(wxEVT_LEAVE_WINDOW, (wxObjectEventFunction)&PixelTestDialog::OnPreviewMouseLeave, nullptr, this);
    _modelPreview->Connect(wxEVT_LEFT_DCLICK, (wxObjectEventFunction)&PixelTestDialog::OnPreviewLeftDClick, nullptr, this);

    std::list<std::string> modelNames;
    for (const auto& it : *_modelManager) {
        Model* m = it.second;

        if (m->GetDisplayAs() != DisplayAsType::ModelGroup) {
            modelNames.push_back(m->GetName());
        }
    }
    modelNames.sort(stdlistNumberAwareStringCompare);

    // Keep the full, sorted name list so the filter box can rebuild the
    // dropdown's contents without re-querying the model manager.
    _visualModelNames.assign(modelNames.begin(), modelNames.end());

    Choice_VisualModel->Clear();
    for (const auto& it : _visualModelNames) {
        Choice_VisualModel->AppendString(it);
    }
    if (Choice_VisualModel->GetCount() > 0) {
        Choice_VisualModel->SetSelection(0);
        SelectVisualModel(_visualModelNames.front());
    }
}

void PixelTestDialog::ApplyVisualModelFilter()
{
    if (Choice_VisualModel == nullptr || SearchCtrl_VisualModel == nullptr) return;

    const wxFilterQuery filterQuery(SearchCtrl_VisualModel->GetValue());
    const wxString prevSel = Choice_VisualModel->GetStringSelection();

    Choice_VisualModel->Clear();
    int keepIdx = -1;
    for (const auto& name : _visualModelNames) {
        if (filterQuery.IsEmpty() || filterQuery.Matches(wxString::FromUTF8(name))) {
            if (wxString::FromUTF8(name) == prevSel) {
                keepIdx = (int)Choice_VisualModel->GetCount(); // still visible - preserve it
            }
            Choice_VisualModel->AppendString(name);
        }
    }

    if (Choice_VisualModel->GetCount() == 0) {
        return; // nothing matches - leave the preview showing the last model
    }

    const int selIdx = (keepIdx >= 0) ? keepIdx : 0;
    Choice_VisualModel->SetSelection(selIdx);

    // Only re-render the preview when the resolved selection actually changed,
    // so typing doesn't thrash the (relatively expensive) model preview.
    const wxString newSel = Choice_VisualModel->GetStringSelection();
    if (newSel != prevSel) {
        SelectVisualModel(newSel.ToStdString());
    }
}

void PixelTestDialog::SelectVisualModel(const std::string& model)
{
    Model* m = _modelManager->GetModel(model);
    if (m != nullptr) {
        EnsureControllerUploaded(m->GetFirstChannel() + 1);
    }
    _modelPreview->SetModel(m);

    LightModelFromTracker(m);
    if (VisiblePreview() == _modelPreview) SyncNodeNumbersCheckbox();
    RenderPreview(_modelPreview);
}

Model* PixelTestDialog::PreviewModel(ModelPreview* preview)
{
    if (preview == nullptr) return nullptr;
    if (preview == _rightPreview) {
        return _rightPreviewModel.empty() ? nullptr : _modelManager->GetModel(_rightPreviewModel);
    }
    return _modelManager->GetModel(Choice_VisualModel->GetStringSelection());
}

bool PixelTestDialog::IsNodeLit(Model* m, int node)
{
    auto n = m->GetNode(node);
    if (n == nullptr) return false;
    for (uint8_t c = 0; c < m->GetChanCountPerNode(); ++c) {
        if (_channelTracker.IsChannelOn(n->ActChan + c + 1)) return true;
    }
    return false;
}

void PixelTestDialog::LightModelFromTracker(Model* m)
{
    if (m == nullptr) return;
    const xlColor off(xlDARK_GREY);
    const xlColor on(xlWHITE);
    const int nn = m->GetNodeCount();
    for (int node = 0; node < nn; node++) {
        m->SetNodeColor(node, IsNodeLit(m, node) ? on : off);
    }
}

ModelPreview* PixelTestDialog::VisiblePreview()
{
    return (_rightPreview != nullptr && _rightPreview->IsShown()) ? _rightPreview : _modelPreview;
}

Model* PixelTestDialog::VisiblePreviewModel()
{
    return PreviewModel(VisiblePreview());
}

bool PixelTestDialog::ShowNodeNumbersFor(Model* m) const
{
    if (m == nullptr) return false;
    if (m->GetNodeCount() > LARGE_MODEL_NODE_COUNT) {
        return _largeModelsWithNumbers.count(m->GetName()) > 0;
    }
    return _showNodeNumbers;
}

void PixelTestDialog::SyncNodeNumbersCheckbox()
{
    if (CheckBox_NodeNumbers == nullptr) return;
    Model* m = VisiblePreviewModel();
    CheckBox_NodeNumbers->SetValue(m != nullptr ? ShowNodeNumbersFor(m) : _showNodeNumbers);
}

void PixelTestDialog::RefreshVisiblePreview()
{
    ModelPreview* p = VisiblePreview();
    LightModelFromTracker(PreviewModel(p));
    SyncNodeNumbersCheckbox();
    RenderPreview(p);
}

void PixelTestDialog::ChannelsChanged()
{
    _checkChannelList = true;
    if (_previewRefreshPending) return;
    _previewRefreshPending = true;
    CallAfter([this]() {
        _previewRefreshPending = false;
        RefreshVisiblePreview();
    });
}

void PixelTestDialog::SetRightPreviewModel(const std::string& name)
{
    if (_rightPreview == nullptr) return;
    _rightPreviewModel = name;
    Model* m = PreviewModel(_rightPreview);
    if (m == nullptr) _rightPreviewModel.clear();
    _rightPreview->SetModel(m);
    LightModelFromTracker(m);
    if (_rightPreview->IsShown()) SyncNodeNumbersCheckbox();
    RenderPreview(_rightPreview);
}

void PixelTestDialog::UpdateRightPreviewVisibility()
{
    if (_rightPreview == nullptr) return;
    const bool show = Notebook1->GetSelection() != MODEL_TAB_INDEX;
    if (_rightPreview->IsShown() != show) {
        _rightPreview->Show(show);
        Panel2->Layout();
    }
    if (show) {
        RefreshVisiblePreview();
    }
}

void PixelTestDialog::OnPreviewLeftUp(wxMouseEvent& event)
{
    ModelPreview* preview = (ModelPreview*)event.GetEventObject();
    if (m_creating_bound_rect) {
        glm::vec3 ray_origin;
        glm::vec3 ray_direction;
        GetMouseLocation(preview, event.GetX(), event.GetY(), ray_origin, ray_direction);
        m_bound_end_x = ray_origin.x;
        m_bound_end_y = ray_origin.y;

        m_creating_bound_rect = false;
        SelectAllInBoundingRect(preview, event.ShiftDown());

        if (preview->HasCapture()) preview->ReleaseMouse();
    }
}

void PixelTestDialog::OnPreviewMouseLeave(wxMouseEvent& event)
{
    RenderPreview((ModelPreview*)event.GetEventObject());
}

void PixelTestDialog::OnPreviewLeftDown(wxMouseEvent& event)
{
    ModelPreview* preview = (ModelPreview*)event.GetEventObject();
    m_creating_bound_rect = true;
    glm::vec3 ray_origin;
    glm::vec3 ray_direction;
    GetMouseLocation(preview, event.GetX(), event.GetY(), ray_origin, ray_direction);
    m_bound_start_x = ray_origin.x;
    m_bound_start_y = ray_origin.y;
    m_bound_end_x = m_bound_start_x;
    m_bound_end_y = m_bound_start_y;

    // Capture the mouse; this will keep it selecting even if the
    //  user temporarily leaves the preview area...
    preview->CaptureMouse();
}

void PixelTestDialog::OnPreviewLeftDClick(wxMouseEvent& event)
{
    ModelPreview* preview = (ModelPreview*)event.GetEventObject();
    Model* model = PreviewModel(preview);
    if (model != nullptr) {
        glm::vec3 ray_origin;
        glm::vec3 ray_direction;
        GetMouseLocation(preview, event.GetX(), event.GetY(), ray_origin, ray_direction);
        int x = ray_origin.x;
        int y = ray_origin.y;

        wxString stNode = model->GetNodeNear(preview, xlPoint(x, y), false);
        if (stNode.IsEmpty())
            return;

        auto node = wxAtoi(stNode) - 1;
        auto n = model->GetNode(node);

        if (n != nullptr) {
            if (IsNodeLit(model, node)) {
                _channelTracker.RemoveRange(n->ActChan + 1, n->ActChan + model->GetChanCountPerNode());
            }
            else {
                EnsureControllerUploaded(n->ActChan + 1);
                _channelTracker.AddRange(n->ActChan + 1, n->ActChan + model->GetChanCountPerNode());
            }
            LightModelFromTracker(model);
            RenderPreview(preview);
            ChannelsChanged();
        }
    }
}

void PixelTestDialog::OnPreviewMouseMove(wxMouseEvent& event)
{
    event.ResumePropagation(1);
    event.Skip();
    if (m_creating_bound_rect) {
        ModelPreview* preview = (ModelPreview*)event.GetEventObject();
        glm::vec3 ray_origin;
        glm::vec3 ray_direction;
        GetMouseLocation(preview, event.GetX(), event.GetY(), ray_origin, ray_direction);
        m_bound_end_x = ray_origin.x;
        m_bound_end_y = ray_origin.y;
        RenderPreview(preview);
    }
}

void PixelTestDialog::RenderPreview(ModelPreview* preview)
{
    if (preview == nullptr)
        return;
    // Canvas shown/hidden with the tabs can miss its size event, so the model gets fitted to a stale size.
    const wxSize sz = preview->GetSize();
    if (sz.x > 0 && sz.y > 0 && (sz.x != preview->getWidth() || sz.y != preview->getHeight())) {
        wxSizeEvent evt(sz, preview->GetId());
        evt.SetEventObject(preview);
        preview->GetEventHandler()->ProcessEvent(evt);
    }
    if (!preview->StartDrawing(mPointSize))
        return;

    Model* model = PreviewModel(preview);
    if (model != nullptr) {
        if (m_creating_bound_rect && preview->HasCapture()) {
            preview->AddBoundingBoxToAccumulator(m_bound_start_x, m_bound_start_y, m_bound_end_x, m_bound_end_y);
        }
        model->DisplayEffectOnWindow(preview, mPointSize);
        if (CheckBox_NodeNumbers != nullptr && ShowNodeNumbersFor(model)) {
            std::vector<bool> lit(model->GetNodeCount());
            for (size_t n = 0; n < lit.size(); ++n) {
                lit[n] = IsNodeLit(model, (int)n);
            }
            preview->DrawNodeNumbers(model, lit);
        }
    }
    preview->EndDrawing();
}

void PixelTestDialog::GetMouseLocation(ModelPreview* preview, int x, int y, glm::vec3& ray_origin, glm::vec3& ray_direction)
{
    // Trim the mouse location to the preview area
    //   (It can go outside this area if the button is down and the mouse
    //    has been captured.)
    x = std::max(x, 0);
    y = std::max(y, 0);
    x = std::min(x, preview->getWidth());
    y = std::min(y, preview->getHeight());

    VectorMath::ScreenPosToWorldRay(
        x, preview->getHeight() - y,
        preview->getWidth(), preview->getHeight(),
        preview->GetProjViewMatrix(),
        ray_origin,
        ray_direction);
}

void PixelTestDialog::SelectAllInBoundingRect(ModelPreview* preview, bool shiftDwn)
{
    Model* model = PreviewModel(preview);
    if (model != nullptr) {
        std::vector<int> nodes = model->GetNodesInBoundingBox(preview, xlPoint(m_bound_start_x, m_bound_start_y), xlPoint(m_bound_end_x, m_bound_end_y));
        if (nodes.size() == 0) {
            RenderPreview(preview);
            return;
        }

        for (auto const& n : nodes) {
            auto nn = model->GetNode(n-1);
            if (nn != nullptr) {
                if (shiftDwn) {
                    _channelTracker.RemoveRange(nn->ActChan + 1, nn->ActChan + model->GetChanCountPerNode());
                } else {
                    EnsureControllerUploaded(nn->ActChan + 1);
                    _channelTracker.AddRange(nn->ActChan + 1, nn->ActChan + model->GetChanCountPerNode());
                }
            }
        }

        LightModelFromTracker(model);
        RenderPreview(preview);
        ChannelsChanged();
    }
}
#pragma endregion

#pragma region ModelTab
void PixelTestDialog::BuildModelLookup(ModelManager* modelManager)
{
    _lastModel = nullptr;
    _models.clear();
    std::list<std::string> modelNames;
    for (const auto& it : *modelManager) {
        if (it.second->GetDisplayAs() != DisplayAsType::ModelGroup) {
            modelNames.push_back(it.second->GetName());
        }
    }
    modelNames.sort(stdlistNumberAwareStringCompare);
    for (const auto& it : modelNames) {
        Model* m = modelManager->GetModel(it);
        if (m != nullptr) {
            _models.push_back(std::make_unique<ModelTestItem>(m->GetName(), "", *modelManager, AreChannelsAvailable(m)));
        }
    }
}

void PixelTestDialog::PopulateModelTree(ModelManager* modelManager)
{
    std::list<std::string> modelNames;
    for (const auto& it : *_modelManager) {
        Model* m = it.second;

        if (m->GetDisplayAs() != DisplayAsType::ModelGroup) {
            modelNames.push_back(m->GetName());
        }
    }
    modelNames.sort(stdlistNumberAwareStringCompare);

    for (const auto& it : modelNames) {
        Model* m = modelManager->GetModel(it);

        if (m != nullptr && m->GetDisplayAs() != DisplayAsType::ModelGroup) {
            // we found a model
            ModelTestItem* modelcontroller = new ModelTestItem(m->GetName(), "", *modelManager, AreChannelsAvailable(m));
            wxTreeListItem modelitem = TreeListCtrl_Models->AppendItem(TreeListCtrl_Models->GetRootItem(), modelcontroller->GetName(), -1, -1, (wxClientData*)modelcontroller);
            modelcontroller->SetTreeListItem(modelitem);
            if (modelcontroller->IsClickable()) {
                auto submodels = modelcontroller->GetSubModels();
                if (submodels.size() > 0) {
                    for (const auto& it2 : submodels) {
                        wxTreeListItem submodelitem = TreeListCtrl_Models->AppendItem(modelitem, it2->GetName(), -1, -1, (wxClientData*)it2);
                        it2->SetTreeListItem(submodelitem);
                    }
                    NodesTestItem* nti = new NodesTestItem();
                    wxTreeListItem nodesitem = TreeListCtrl_Models->AppendItem(modelitem, nti->GetName(), -1, -1, (wxClientData*)nti);
                    nti->SetTreeListItem(nodesitem);
                    TreeListCtrl_Models->AppendItem(nodesitem, "Dummy");
                } else {
                    TreeListCtrl_Models->AppendItem(modelitem, "Dummy");
                }
            }
        } else {
            wxASSERT(false);
        }
    }
}

wxSearchCtrl* PixelTestDialog::FilterCtrlForTree(wxTreeListCtrl* tree) const
{
    if (tree == TreeListCtrl_Outputs) return SearchCtrl_Outputs;
    if (tree == TreeListCtrl_ModelGroups) return SearchCtrl_ModelGroups;
    if (tree == TreeListCtrl_Models) return SearchCtrl_Models;
    if (tree == TreeListCtrl_Controllers) return SearchCtrl_Controllers;
    return nullptr;
}

void PixelTestDialog::AddTreeFilter(wxPanel* panel, wxFlexGridSizer* sizer, wxSearchCtrl*& ctrl, wxTreeListCtrl* tree)
{
    ctrl = new wxSearchCtrl(panel, wxID_ANY, wxEmptyString, wxDefaultPosition, wxDefaultSize, wxTE_PROCESS_ENTER);
    ctrl->ShowSearchButton(true);
    ctrl->ShowCancelButton(true);
    ctrl->SetDescriptiveText(_("Filter by name..."));

    // Insert the box immediately above its tree and move the growable row down
    // one so the tree keeps all the extra height (the search box stays fixed).
    int treeIdx = -1;
    for (size_t i = 0; i < sizer->GetItemCount(); ++i) {
        wxSizerItem* si = sizer->GetItem(i);
        if (si != nullptr && si->GetWindow() == tree) {
            treeIdx = (int)i;
            break;
        }
    }
    if (treeIdx < 0) treeIdx = 0;

    sizer->Insert(treeIdx, ctrl, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, 5);
    sizer->RemoveGrowableRow(treeIdx); // the tree's old row (guaranteed growable)
    sizer->AddGrowableRow(treeIdx + 1);
    sizer->Layout();

    // wxEVT_TEXT covers typing and the cancel button's clear. Debounce so a
    // fast typist triggers one rebuild, not one per character.
    ctrl->Bind(wxEVT_TEXT, [this, tree](wxCommandEvent& event) {
        _pendingFilterTree = tree;
        _filterDebounceTimer.StartOnce(250);
        event.Skip();
    });
}

void PixelTestDialog::RebuildTree(wxTreeListCtrl* tree)
{
    if (tree == nullptr) return;

    wxSearchCtrl* ctrl = FilterCtrlForTree(tree);
    const wxFilterQuery filterQuery((ctrl != nullptr) ? ctrl->GetValue() : wxString());

    tree->Freeze();

    // Tear down exactly like the destructor does (selections survive because
    // they live in _channelTracker, not in the tree items), then repopulate
    // from scratch through the same routines the constructor uses.
    TeardownTree(tree);

    if (tree == TreeListCtrl_Outputs) {
        PopulateOutputTree(_outputManager);
    } else if (tree == TreeListCtrl_ModelGroups) {
        PopulateModelGroupTree(_modelManager);
    } else if (tree == TreeListCtrl_Models) {
        PopulateModelTree(_modelManager);
    } else if (tree == TreeListCtrl_Controllers) {
        PopulateControllerTree(_outputManager, _modelManager);
    }
    DeactivateNotClickableModels(tree);

    if (!filterQuery.IsEmpty()) {
        PruneTree(tree, tree->GetRootItem(), filterQuery);
        ExpandFiltered(tree, tree->GetRootItem());
    }

    // Re-derive check state from the tracker so previously selected channels
    // still show checked on the rebuilt items.
    SetCheckBoxItemFromTracker(tree, tree->GetRootItem(), wxCheckBoxState::wxCHK_UNCHECKED);

    tree->Thaw();
    tree->Refresh();
}

bool PixelTestDialog::PruneTree(wxTreeListCtrl* tree, const wxTreeListItem& item, const wxFilterQuery& filterQuery)
{
    // Returns true if item (or any descendant) matches and should be kept.
    TestItemBase* tc = (TestItemBase*)tree->GetItemData(item);
    const bool isRoot = !item.IsOk() || (item == tree->GetRootItem());

    if (!isRoot && tc != nullptr) {
        // A matching item keeps its entire subtree intact (e.g. a matching
        // controller keeps all of its ports/models).
        if (filterQuery.Matches(tree->GetItemText(item))) {
            return true;
        }
    }

    bool anyKept = false;
    wxTreeListItem child = tree->GetFirstChild(item);
    while (child.IsOk()) {
        wxTreeListItem next = tree->GetNextSibling(child);
        // Lazy "Dummy" placeholders carry no name; they can't match on their
        // own, but must not be deleted here or the branch loses its expander.
        if (tree->GetItemText(child) == "Dummy") {
            // leave it; if the parent ends up pruned it goes with it
        } else if (PruneTree(tree, child, filterQuery)) {
            anyKept = true;
        } else {
            // Free this pruned subtree once: release the dual-owned children to
            // the tree, then DeleteItem lets the node destructors free them.
            ReleaseDualOwnership(tree, child);
            tree->DeleteItem(child);
        }
        child = next;
    }

    return isRoot ? true : anyKept;
}

void PixelTestDialog::ExpandFiltered(wxTreeListCtrl* tree, const wxTreeListItem& item)
{
    // Reveal structural matches (controller -> port -> model, group -> model)
    // without forcing the lazy node/channel fill that model/nodes items do.
    wxTreeListItem child = tree->GetFirstChild(item);
    while (child.IsOk()) {
        if (tree->GetItemText(child) != "Dummy") {
            wxTreeListItem gc = tree->GetFirstChild(child);
            TestItemBase* tc = (TestItemBase*)tree->GetItemData(child);
            const std::string type = (tc != nullptr) ? tc->GetType() : "";
            const bool lazy = gc.IsOk() && tree->GetItemText(gc) == "Dummy";
            const bool heavy = (type == "Model" || type == "Nodes" || type == "Node" ||
                                type == "SubModel" || type == "Channel");
            if (gc.IsOk() && !lazy && !heavy) {
                tree->Expand(child);
                ExpandFiltered(tree, child);
            }
        }
        child = tree->GetNextSibling(child);
    }
}
#pragma endregion

#pragma region GenericTreeEvents
void PixelTestDialog::CascadeSelected(wxTreeListCtrl* tree, const wxTreeListItem& item, wxCheckBoxState state)
{
    tree->CheckItemRecursively(item, state);
}

void PixelTestDialog::ReleaseDualOwnership(wxTreeListCtrl* tree, const wxTreeListItem& item)
{
    for (wxTreeListItem i = tree->GetFirstChild(item); i.IsOk(); i = tree->GetNextSibling(i)) {
        ReleaseDualOwnership(tree, i);
    }

    TestItemBase* tc = (TestItemBase*)tree->GetItemData(item);
    if (tc == nullptr) return;

    // wxTreeListModelNode::~ deletes its client data, so the tree frees every
    // node's TestItemBase. The only objects with a second owner are:
    //   - Models tab: each model's submodels (ModelTestItem::_subModels)
    //   - Model Groups tab: each group's member models (ModelGroupTestItem::_models)
    // Release those here so the parent's destructor won't double-free what the
    // tree is about to free. (These match the old delete-time exceptions.)
    if (tree == TreeListCtrl_Models && tc->GetType() == "Model") {
        static_cast<ModelTestItem*>(tc)->ReleaseSubModels();
    } else if (tree == TreeListCtrl_ModelGroups && tc->GetType() == "ModelGroup") {
        static_cast<ModelGroupTestItem*>(tc)->ReleaseModels();
    }
}

void PixelTestDialog::TeardownTree(wxTreeListCtrl* tree)
{
    ReleaseDualOwnership(tree, tree->GetRootItem());
    tree->DeleteAllItems(); // the node destructors free every TestItemBase once
    // The filter's debounce timer can rebuild a tree inside the context menu's
    // (or Select Many's) nested event loop, after _rcItem was captured.
    if (tree == _rcTree) {
        _rcItem = wxTreeListItem();
    }
}

void PixelTestDialog::DeactivateNotClickableModels(wxTreeListCtrl* tree)
{
    wxTreeListItem i = tree->GetFirstChild(tree->GetRootItem());
    while (i != nullptr) {
        TestItemBase* tc = (TestItemBase*)tree->GetItemData(i);
        if (!tc->IsClickable()) {
            tree->SetItemText(i, tc->GetName());
        }
        i = tree->GetNextSibling(i);
    }
}

void PixelTestDialog::SetTreeTooltip(wxTreeListCtrl* tree, wxTreeListItem& item)
{
    if (tree == TreeListCtrl_Outputs) {
        TestItemBase* tib = (TestItemBase*)tree->GetItemData(item);
        if (tib != nullptr) {
            if (tib->GetType() == "Controller" || tib->GetType() == "Channel") {
                std::string tt = "";
                for (const auto& it : _models) {
                    if (it->ContainsChannelRange(tib->GetFirstChannel(), tib->GetLastChannel())) {
                        if (tt != "") {
                            tt += "\n";
                        }
                        tt = tt + it->GetModelName();
                    }
                }
                if (tt != "") {
                    if (tib->GetFirstChannel() == tib->GetLastChannel()) {
                        tt = "[" + std::string(wxString::Format(wxT("%ld"), tib->GetFirstChannel())) + "] maps to\n" + tt;
                    } else {
                        tt = "[" + std::string(wxString::Format(wxT("%ld"), tib->GetFirstChannel())) + "-" + std::string(wxString::Format(wxT("%ld"), tib->GetLastChannel())) + "] maps to\n" + tt;
                    }
#ifdef __WXOSX__
                    tree->SetToolTip(tt);
#else
                    tree->GetView()->SetToolTip(tt);
#endif
                } else {
#ifdef __WXOSX__
                    tree->UnsetToolTip();
#else
                    tree->GetView()->UnsetToolTip();
#endif
                }
            }
        } else {
#ifdef __WXOSX__
            tree->UnsetToolTip();
#else
            tree->GetView()->UnsetToolTip();
#endif
        }
    } else {
#ifdef __WXOSX__
        tree->UnsetToolTip();
#else
        tree->GetView()->UnsetToolTip();
#endif
    }
}

void PixelTestDialog::OnTreeListCtrlItemSelected(wxTreeListEvent& event)
{
    wxTreeListCtrl* tree = (wxTreeListCtrl*)event.GetEventObject();
    wxTreeListItem item = event.GetItem();
    SetTreeTooltip(tree, item);
    SetRightPreviewModel(ModelNameForTreeItem(tree, item));
}

void PixelTestDialog::AddChannel(wxTreeListCtrl* tree, wxTreeListItem parent, long absoluteChannel, long relativeChannel, char colour)
{
    ChannelTestItem* cti = new ChannelTestItem(relativeChannel, absoluteChannel, colour, true);
    wxTreeListItem c = tree->AppendItem(parent, cti->GetName(), -1, -1, (wxClientData*)cti);
    tree->CheckItem(c, cti->GetState(_channelTracker));
    cti->SetTreeListItem(c);
}

void PixelTestDialog::AddNode(wxTreeListCtrl* tree, wxTreeListItem parent, ModelTestItem* model, long node)
{
    NodeTestItem* nti = new NodeTestItem(node + 1, model->GetNodeAbsoluteChannel(node), model->GetChannelsPerNode(), true);
    wxTreeListItem c = tree->AppendItem(parent, nti->GetName(), -1, -1, (wxClientData*)nti);
    tree->CheckItem(c, nti->GetState(_channelTracker));
    nti->SetTreeListItem(c);

    if (model->GetChannelsPerNode() > 1) {
        tree->AppendItem(c, "Dummy");
    }
}

void PixelTestDialog::OnTreeListCtrlItemExpanding(wxTreeListEvent& event)
{
    wxTreeListItem item = event.GetItem();
    wxTreeListCtrl* tree = (wxTreeListCtrl*)event.GetEventObject();

    if (tree->GetItemText(tree->GetFirstChild(item)) == "Dummy") {
        if (tree == TreeListCtrl_Outputs) {
            ControllerTestItem* controller = (ControllerTestItem*)tree->GetItemData(item);
            long ch = controller->GetFirstChannel();
            while (ch > 0) {
                long offset = controller->GetChannelOffset(ch);
                char c = GetChannelColour(ch);
                AddChannel(tree, item, ch, offset, c);
                ch = controller->GetNextChannel();
            }
        } else if (tree == TreeListCtrl_ModelGroups) {
        } else if (tree == TreeListCtrl_Models || tree == TreeListCtrl_Controllers) {
            TestItemBase* tib = (TestItemBase*)tree->GetItemData(item);
            if (tib->GetType() == "Nodes" || tib->GetType() == "Model") {
                ModelTestItem* mti = nullptr;

                if (tib->GetType() == "Nodes") {
                    mti = (ModelTestItem*)tree->GetItemData(TreeListCtrl_Models->GetItemParent(item));
                } else {
                    mti = (ModelTestItem*)tree->GetItemData(item);
                }
                long nodes = mti->GetNodes();
                for (int i = 0; i < nodes; i++) {
                    AddNode(tree, item, mti, i);
                }
            } else if (tib->GetType() == "Node") {
                NodeTestItem* node = (NodeTestItem*)tree->GetItemData(item);
                long ch = node->GetFirstChannel();
                while (ch > 0) {
                    long offset = node->GetChannelOffset(ch);
                    char c = GetChannelColour(ch);
                    AddChannel(tree, item, ch, offset, c);
                    ch = node->GetNextChannel();
                }
            }
        }

        tree->DeleteItem(tree->GetFirstChild(item));
    }
}

void PixelTestDialog::OnTreeListCtrlItemActivated(wxTreeListEvent& event)
{
    // On Mac, the checkboxes aren't working, we'll fake it with the double click activations
    wxTreeListItem item = event.GetItem();
    wxTreeListCtrl* tree = (wxTreeListCtrl*)event.GetEventObject();
    wxCheckBoxState checked = tree->GetCheckedState(item);
    if (checked != wxCHK_CHECKED) {
        tree->CheckItem(item, wxCHK_CHECKED);
    } else {
        tree->CheckItem(item, wxCHK_UNCHECKED);
    }
    OnTreeListCtrlCheckboxtoggled(event);

    SetTreeTooltip(tree, item);
}

void PixelTestDialog::OnContextMenu(wxTreeListEvent& event)
{
    _rcItem = event.GetItem();
    _rcTree = (wxTreeListCtrl*)event.GetEventObject();
    wxMenu mnuContext;
    mnuContext.Append(ID_MNU_TEST_SELECTALL, "Select All");
    mnuContext.Append(ID_MNU_TEST_DESELECTALL, "Deselect All");
    mnuContext.Append(ID_MNU_SELECTHIGH, "Select Highlighted");
    mnuContext.Append(ID_MNU_DESELECTHIGH, "Deselect Highlighted");
    mnuContext.Append(ID_MNU_TEST_SELECTN, "Select Many");
    mnuContext.Append(ID_MNU_TEST_DESELECTN, "Deselect Many");
    if (_rcTree == TreeListCtrl_Controllers)
        mnuContext.Append(ID_MNU_TEST_NUMBER, "Number");

    mnuContext.Connect(wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&PixelTestDialog::OnListPopup, nullptr, this);
    PopupMenu(&mnuContext);
}

void PixelTestDialog::OnListPopup(wxCommandEvent& event)
{
    wxTreeListCtrl* tree = _rcTree;
    wxTreeListItem selected = _rcItem;
    wxTreeListItem root = tree->GetFirstChild(tree->GetRootItem());
    long id = event.GetId();
    if (id == ID_MNU_TEST_SELECTALL) {
        wxTreeListItem curr = root;
        while (curr.IsOk()) {
            TestItemBase* tc = (TestItemBase*)tree->GetItemData(curr);
            if (tc != nullptr) {
                if (tc->IsContiguous()) {
                    _channelTracker.AddRange(tc->GetFirstChannel(), tc->GetLastChannel());
                } else {
                    long ch = tc->GetFirstChannel();
                    while (ch != -1) {
                        _channelTracker.AddRange(ch, ch);
                        ch = tc->GetNextChannel();
                    }
                }
            }
            curr = tree->GetNextSibling(curr);
        }

        tree->CheckItem(tree->GetRootItem(), wxCHK_CHECKED);
        CascadeSelected(tree, tree->GetRootItem(), wxCHK_CHECKED);
    } else if (id == ID_MNU_TEST_DESELECTALL) {
        wxTreeListItem curr = root;
        while (curr.IsOk()) {
            TestItemBase* tc = (TestItemBase*)tree->GetItemData(curr);
            if (tc != nullptr) {
                if (tc->IsContiguous()) {
                    _channelTracker.RemoveRange(tc->GetFirstChannel(), tc->GetLastChannel());
                } else {
                    long ch = tc->GetFirstChannel();
                    while (ch != -1) {
                        _channelTracker.RemoveRange(ch, ch);
                        ch = tc->GetNextChannel();
                    }
                }
            }
            curr = tree->GetNextSibling(curr);
        }
        tree->CheckItem(tree->GetRootItem(), wxCHK_UNCHECKED);
        CascadeSelected(tree, tree->GetRootItem(), wxCHK_UNCHECKED);
    } else if (id == ID_MNU_SELECTHIGH) {
        wxTreeListItems selections;
        tree->GetSelections(selections);
        if (selections.size() > 1) {
            for (int i = 0; i < (int)selections.size(); i++) {
                TestItemBase* tc = (TestItemBase*)tree->GetItemData(selections[i]);
                if (tree->GetCheckedState(selections[i]) == wxCHK_UNCHECKED && tc->IsClickable()) {
                    // check the items
                    tree->CheckItem(selections[i], wxCheckBoxState::wxCHK_CHECKED);
                    if (tc->IsContiguous()) {
                        _channelTracker.AddRange(tc->GetFirstChannel(), tc->GetLastChannel());
                    } else {
                        long ch = tc->GetFirstChannel();
                        while (ch != -1) {
                            _channelTracker.AddRange(ch, ch);
                            ch = tc->GetNextChannel();
                        }
                    }
                    CascadeSelected(tree, selections[i], wxCheckBoxState::wxCHK_CHECKED);
                }
            }
        }
        ChannelsChanged();
    } else if (id == ID_MNU_DESELECTHIGH) {
        wxTreeListItems selections;
        tree->GetSelections(selections);
        if (selections.size() > 1) {
            for (int i = 0; i < (int)selections.size(); i++) {
                TestItemBase* tc = (TestItemBase*)tree->GetItemData(selections[i]);
                if (tree->GetCheckedState(selections[i]) == wxCHK_CHECKED) {
                    // uncheck the items
                    tree->CheckItem(selections[i], wxCheckBoxState::wxCHK_UNCHECKED);
                    if (tc->IsContiguous()) {
                        _channelTracker.RemoveRange(tc->GetFirstChannel(), tc->GetLastChannel());
                    } else {
                        long ch = tc->GetFirstChannel();
                        while (ch != -1) {
                            _channelTracker.RemoveRange(ch, ch);
                            ch = tc->GetNextChannel();
                        }
                    }
                    CascadeSelected(tree, selections[i], wxCheckBoxState::wxCHK_UNCHECKED);
                }
            }
        }
        ChannelsChanged();
    } else if (id == ID_MNU_TEST_SELECTN) {
        if (selected.IsOk()) {
            wxNumberEntryDialog dlg(this, "Number to select", "", "", 2, 1, 1000);
            if (dlg.ShowModal() == wxID_OK) {
                int count = dlg.GetValue();
                selected = _rcItem; // invalidated if the tree was rebuilt while the dialog was up

                while (count > 0 && selected.IsOk()) {
                    TestItemBase* tc = (TestItemBase*)tree->GetItemData(selected);
                    if (tc->IsContiguous()) {
                        _channelTracker.AddRange(tc->GetFirstChannel(), tc->GetLastChannel());
                    } else {
                        long ch = tc->GetFirstChannel();
                        while (ch != -1) {
                            _channelTracker.AddRange(ch, ch);
                            ch = tc->GetNextChannel();
                        }
                    }

                    tree->CheckItem(selected, wxCHK_CHECKED);

                    RollUpAll(tree, selected);

                    selected = tree->GetNextSibling(selected);
                    count--;
                }
            }
        }
    } else if (id == ID_MNU_TEST_DESELECTN) {
        if (selected.IsOk()) {
            wxNumberEntryDialog dlg(this, "Number to deselect", "", "", 2, 1, 1000);
            if (dlg.ShowModal() == wxID_OK) {
                int count = dlg.GetValue();
                selected = _rcItem; // invalidated if the tree was rebuilt while the dialog was up

                while (count > 0 && selected.IsOk()) {
                    TestItemBase* tc = (TestItemBase*)tree->GetItemData(selected);
                    if (tc->IsContiguous()) {
                        _channelTracker.RemoveRange(tc->GetFirstChannel(), tc->GetLastChannel());
                    } else {
                        long ch = tc->GetFirstChannel();
                        while (ch != -1) {
                            _channelTracker.RemoveRange(ch, ch);
                            ch = tc->GetNextChannel();
                        }
                    }

                    tree->CheckItem(selected, wxCHK_UNCHECKED);

                    RollUpAll(tree, selected);

                    selected = tree->GetNextSibling(selected);
                    count--;
                }
            }
        }
    } else if (id == ID_MNU_TEST_NUMBER) {
        if (selected.IsOk()) {
            TestItemBase* tc = (TestItemBase*)tree->GetItemData(selected);

            if (tc->IsClickable()) {
                if (tc->GetType() == "Controller") {
                    // controller
                    for (auto p = tree->GetFirstChild(selected); p != nullptr; p = tree->GetNextSibling(p)) {
                        tc = (TestItemBase*)tree->GetItemData(p);
                        uint16_t port = ((CPR_PortTestItem*)tc)->GetPort();
                        uint16_t pixel = 0;
                        for (auto srporm = tree->GetFirstChild(p); srporm != nullptr; srporm = tree->GetNextSibling(srporm)) {
                            tc = (TestItemBase*)tree->GetItemData(srporm);
                            if (tc->GetType() == "SR") {
                                for (auto m = tree->GetFirstChild(srporm); m != nullptr; m = tree->GetNextSibling(m)) {
                                    for (auto px = tree->GetFirstChild(m); px != nullptr; px = tree->GetNextSibling(px)) {
                                        tc = (TestItemBase*)tree->GetItemData(px);
                                        if (tc != nullptr) {
                                            if (pixel < port) {
                                                tree->CheckItem(px, wxCHK_CHECKED);
                                                _channelTracker.AddRange(tc->GetFirstChannel(), tc->GetLastChannel());
                                                RollUpAll(tree, px);
                                            } else {
                                                tree->CheckItem(px, wxCHK_UNCHECKED);
                                                _channelTracker.RemoveRange(tc->GetFirstChannel(), tc->GetLastChannel());
                                                RollUpAll(tree, px);
                                            }
                                            ++pixel;
                                        } else {
                                            ModelTestItem* tm = (ModelTestItem*)tree->GetItemData(m);
                                            if (pixel < port) {
                                                tree->CheckItem(px, wxCHK_CHECKED);
                                                auto ep = std::min(tm->GetLastChannel(), tm->GetFirstChannel() + (port - pixel) * tm->GetChannelsPerNode() - 1);
                                                _channelTracker.AddRange(tm->GetFirstChannel(), ep);
                                                if (ep != tm->GetLastChannel()) {
                                                    _channelTracker.RemoveRange(ep + 1, tm->GetLastChannel());
                                                }
                                                pixel += (ep - tm->GetFirstChannel() + 1) / tm->GetChannelsPerNode();
                                                RollUpAll(tree, px);
                                            }
                                        }
                                    }
                                }
                            } else {
                                for (auto px = tree->GetFirstChild(srporm); px != nullptr; px = tree->GetNextSibling(px)) {
                                    tc = (TestItemBase*)tree->GetItemData(px);
                                    if (tc != nullptr) {
                                        if (pixel < port) {
                                            tree->CheckItem(px, wxCHK_CHECKED);
                                            _channelTracker.AddRange(tc->GetFirstChannel(), tc->GetLastChannel());
                                            RollUpAll(tree, px);
                                        } else {
                                            tree->CheckItem(px, wxCHK_UNCHECKED);
                                            _channelTracker.RemoveRange(tc->GetFirstChannel(), tc->GetLastChannel());
                                            RollUpAll(tree, px);
                                        }
                                        ++pixel;
                                    } else {
                                        ModelTestItem* tm = (ModelTestItem*)tree->GetItemData(srporm);
                                        if (pixel < port) {
                                            tree->CheckItem(px, wxCHK_CHECKED);
                                            auto ep = std::min(tm->GetLastChannel(), tm->GetFirstChannel() + (port - pixel) * tm->GetChannelsPerNode() - 1);
                                            _channelTracker.AddRange(tm->GetFirstChannel(), ep);
                                            if (ep != tm->GetLastChannel()) {
                                                _channelTracker.RemoveRange(ep + 1, tm->GetLastChannel());
                                            }
                                            pixel += (ep - tm->GetFirstChannel() + 1) / tm->GetChannelsPerNode();
                                            RollUpAll(tree, px);
                                        }
                                    }
                                }
                            }
                        }
                    }
                } else {
                    // port / Node
                    // move up to the port
                    while (tc != nullptr && tc->GetType() != "Port") {
                        selected = tree->GetItemParent(selected);
                        tc = (TestItemBase*)tree->GetItemData(selected);
                    }
                    uint16_t port = ((CPR_PortTestItem*)tc)->GetPort();
                    uint16_t pixel = 0;

                    for (auto srporm = tree->GetFirstChild(selected); srporm != nullptr; srporm = tree->GetNextSibling(srporm)) {
                        tc = (TestItemBase*)tree->GetItemData(srporm);
                        if (tc->GetType() == "SR") {
                            for (auto m = tree->GetFirstChild(srporm); m != nullptr; m = tree->GetNextSibling(m)) {
                                for (auto px = tree->GetFirstChild(m); px != nullptr; px = tree->GetNextSibling(px)) {
                                    tc = (TestItemBase*)tree->GetItemData(px);
                                    if (tc != nullptr) {
                                        if (pixel < port) {
                                            tree->CheckItem(px, wxCHK_CHECKED);
                                            _channelTracker.AddRange(tc->GetFirstChannel(), tc->GetLastChannel());
                                            RollUpAll(tree, px);
                                        } else {
                                            tree->CheckItem(px, wxCHK_UNCHECKED);
                                            _channelTracker.RemoveRange(tc->GetFirstChannel(), tc->GetLastChannel());
                                            RollUpAll(tree, px);
                                        }
                                        ++pixel;
                                    } else {
                                        ModelTestItem* tm = (ModelTestItem*)tree->GetItemData(m);
                                        if (pixel < port) {
                                            tree->CheckItem(px, wxCHK_CHECKED);
                                            auto ep = std::min(tm->GetLastChannel(), tm->GetFirstChannel() + (port - pixel) * tm->GetChannelsPerNode() - 1);
                                            _channelTracker.AddRange(tm->GetFirstChannel(), ep);
                                            if (ep != tm->GetLastChannel()) {
                                                _channelTracker.RemoveRange(ep + 1, tm->GetLastChannel());
                                            }
                                            pixel += (ep - tm->GetFirstChannel() + 1) / tm->GetChannelsPerNode();
                                            RollUpAll(tree, px);
                                        }
                                    }
                                }
                            }
                        } else {
                            for (auto px = tree->GetFirstChild(srporm); px != nullptr; px = tree->GetNextSibling(px)) {
                                tc = (TestItemBase*)tree->GetItemData(px);
                                if (tc != nullptr) {
                                    if (pixel < port) {
                                        tree->CheckItem(px, wxCHK_CHECKED);
                                        _channelTracker.AddRange(tc->GetFirstChannel(), tc->GetLastChannel());
                                        RollUpAll(tree, px);
                                    } else {
                                        tree->CheckItem(px, wxCHK_UNCHECKED);
                                        _channelTracker.RemoveRange(tc->GetFirstChannel(), tc->GetLastChannel());
                                        RollUpAll(tree, px);
                                    }
                                    ++pixel;
                                } else {
                                    ModelTestItem* tm = (ModelTestItem*)tree->GetItemData(srporm);
                                    if (pixel < port) {
                                        tree->CheckItem(px, wxCHK_CHECKED);
                                        auto ep = std::min(tm->GetLastChannel(), tm->GetFirstChannel() + (port - pixel) * tm->GetChannelsPerNode() - 1);
                                        _channelTracker.AddRange(tm->GetFirstChannel(), ep);
                                        if (ep != tm->GetLastChannel()) {
                                            _channelTracker.RemoveRange(ep + 1, tm->GetLastChannel());
                                        }
                                        pixel += (ep - tm->GetFirstChannel() + 1) / tm->GetChannelsPerNode();
                                        RollUpAll(tree, px);
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }
    ChannelsChanged();

    if (id == ID_MNU_TEST_SELECTALL || id == ID_MNU_SELECTHIGH || id == ID_MNU_TEST_SELECTN || id == ID_MNU_TEST_NUMBER) {
        EnsureCheckedControllersUploaded();
    }
}

void PixelTestDialog::OnTreeListCtrlCheckboxtoggled(wxTreeListEvent& event)
{
    wxTreeListItem item = event.GetItem();
    wxTreeListCtrl* tree = (wxTreeListCtrl*)event.GetEventObject();

    TestItemBase* tc = (TestItemBase*)tree->GetItemData(item);

    // You cannot check these items
    if (!tc->IsClickable()) {
        tree->CheckItem(item, wxCHK_UNCHECKED);
        wxBell();
        return;
    }

    wxCheckBoxState checked = tree->GetCheckedState(item);
    if (checked == wxCheckBoxState::wxCHK_UNDETERMINED) {
        wxCheckBoxState state = event.GetOldCheckedState() == wxCHK_CHECKED ? wxCHK_UNCHECKED : wxCHK_CHECKED;
        tree->CheckItem(item, state);
        checked = state;
    }

    if (checked == wxCheckBoxState::wxCHK_CHECKED) {
        if (tc->IsContiguous()) {
            _channelTracker.AddRange(tc->GetFirstChannel(), tc->GetLastChannel());
        } else {
            long ch = tc->GetFirstChannel();
            while (ch != -1) {
                _channelTracker.AddRange(ch, ch);
                ch = tc->GetNextChannel();
            }
        }
        CascadeSelected(tree, item, wxCheckBoxState::wxCHK_CHECKED);
    } else if (checked == wxCheckBoxState::wxCHK_UNCHECKED) {
        if (tc->IsContiguous()) {
            _channelTracker.RemoveRange(tc->GetFirstChannel(), tc->GetLastChannel());
        } else {
            long ch = tc->GetFirstChannel();
            while (ch != -1) {
                _channelTracker.RemoveRange(ch, ch);
                ch = tc->GetNextChannel();
            }
        }
        CascadeSelected(tree, item, wxCheckBoxState::wxCHK_UNCHECKED);
    }

    RollUpAll(tree, item);

    ChannelsChanged();

    bool itemsChecked = checked == wxCheckBoxState::wxCHK_CHECKED;

    // handle multiple selected items
    wxTreeListItems selections;
    tree->GetSelections(selections);
    if (selections.size() > 1) {
        for (int i = 0; i < (int)selections.size(); i++) {
            // dont double process the item that was passed into the event
            if (selections[i] != item) {
                tc = (TestItemBase*)tree->GetItemData(selections[i]);
                if (tree->GetCheckedState(selections[i]) == wxCHK_UNCHECKED) {
                    // check the items
                    tree->CheckItem(selections[i], wxCheckBoxState::wxCHK_CHECKED);
                    itemsChecked = true;
                    if (tc->IsContiguous()) {
                        _channelTracker.AddRange(tc->GetFirstChannel(), tc->GetLastChannel());
                    } else {
                        long ch = tc->GetFirstChannel();
                        while (ch != -1) {
                            _channelTracker.AddRange(ch, ch);
                            ch = tc->GetNextChannel();
                        }
                    }
                    CascadeSelected(tree, selections[i], wxCheckBoxState::wxCHK_CHECKED);
                } else if (tree->GetCheckedState(selections[i]) == wxCHK_CHECKED) {
                    // uncheck the items
                    tree->CheckItem(selections[i], wxCheckBoxState::wxCHK_UNCHECKED);
                    if (tc->IsContiguous()) {
                        _channelTracker.RemoveRange(tc->GetFirstChannel(), tc->GetLastChannel());
                    } else {
                        long ch = tc->GetFirstChannel();
                        while (ch != -1) {
                            _channelTracker.RemoveRange(ch, ch);
                            ch = tc->GetNextChannel();
                        }
                    }
                    CascadeSelected(tree, selections[i], wxCheckBoxState::wxCHK_UNCHECKED);
                }
            }
        }
    }

    ChannelsChanged();

    SetTreeTooltip(tree, item);

    SetCheckBoxItemFromTracker(tree, tree->GetRootItem(), wxCheckBoxState::wxCHK_UNCHECKED);

    RollUpAll(tree, item);

    DumpSelected();

    if (itemsChecked) {
        EnsureCheckedControllersUploaded();
    }
}

void PixelTestDialog::RollUpAll(wxTreeListCtrl* tree, wxTreeListItem start)
{
    tree->UpdateItemParentStateRecursively(start);
}

void PixelTestDialog::Clear(wxTreeListCtrl* tree, wxTreeListItem& item)
{
    tree->CheckItem(item, wxCHK_UNCHECKED);

    wxTreeListItem i = tree->GetFirstChild(item);
    while (i != nullptr) {
        Clear(tree, i);
        i = tree->GetNextSibling(i);
    }
}
#pragma endregion

#pragma region TestPresets
void PixelTestDialog::OnButton_LoadClick(wxCommandEvent& event)
{
    auto presets = _outputManager->GetTestPresets();

    if (presets.size() == 0) {
        DisplayError("No test configurations found", this);
        return;
    }

    // get user selection
    presets.sort();
    wxArrayString PresetNames;
    for (const auto& it : presets) {
        PresetNames.Add(wxString(it.c_str()));
    }
    wxSingleChoiceDialog dialog(this, _("Select test configuration"), _("Load Test Settings"), PresetNames);

    if (dialog.ShowModal() != wxID_OK)
        return;

    wxString name = dialog.GetStringSelection();
    long ChCount = _outputManager->GetTotalChannels();
    TestPreset* preset = _outputManager->GetTestPreset(name.ToStdString());

    if (preset == nullptr)
        return; // this should never happen

    _channelTracker.Clear();

    auto chs = preset->GetChannels();
    for (const auto& c : chs) {
        if (c > 0 && c < ChCount) {
            _channelTracker.AddRange(c, c);
        }
    }

    SetCheckBoxItemFromTracker(TreeListCtrl_Outputs, TreeListCtrl_Outputs->GetRootItem(), wxCheckBoxState::wxCHK_UNCHECKED);

    ChannelsChanged();
    EnsureCheckedControllersUploaded();
}

void PixelTestDialog::OnButton_SaveClick(wxCommandEvent& event)
{
    wxTextEntryDialog NameDialog(this, _("Enter a name for this test configuration"), _("Save Test Settings"));
    if (NameDialog.ShowModal() != wxID_OK)
        return;

    wxString name = NameDialog.GetValue().Trim(true).Trim(false);

    if (name.IsEmpty()) {
        DisplayError("Name cannot be empty", this);
        return;
    } else if (name.Len() > 240) {
        DisplayError("Name is too long", this);
        return;
    } else if (_outputManager->GetTestPreset(name.ToStdString()) != nullptr) {
        if (wxMessageBox(_("Name already exists. Do you want to overwrite it?"), _("Warning"), wxYES_NO) == wxNO) {
            return;
        }
    }

    TestPreset* testPreset = _outputManager->CreateTestPreset(name.ToStdString());

    long start;
    long end;
    _channelTracker.GetFirstRange(start, end);
    while (start > 0) {
        testPreset->AddChannelRange(start, end);
        _channelTracker.GetNextRange(start, end);
    }
    
    spdlog::debug("Saving test preset: {}", (const char*)name.c_str());
    if (!((xLightsFrame*)GetParent())->WriteNetworksFile(this)) {
        return;
    }
    spdlog::debug("   Save done.");
}
#pragma endregion

std::vector<uint32_t> PixelTestDialog::GetCheckedItems()
{
    std::vector<uint32_t> chArray;
    long ch = _channelTracker.GetFirst();
    while (ch > 0) {
        chArray.push_back(ch);
        ch = _channelTracker.GetNext();
    }
    return chArray;
}

std::vector<uint32_t> PixelTestDialog::GetCheckedItems(char col)
{
    std::vector<uint32_t> chArray;
    long ch = _channelTracker.GetFirst();
    while (ch > 0) {
        if (GetChannelColour(ch) == col) {
            chArray.push_back(ch);
        }
        ch = _channelTracker.GetNext();
    }
    return chArray;
}

void PixelTestDialog::OnTimer1Trigger(wxTimerEvent& event)
{
    wxTimeSpan ts = wxDateTime::UNow() - _starttime;
    long curtime = ts.GetMilliseconds().ToLong();
    _outputManager->StartFrame(curtime);
    OnTimer(curtime);
    _outputManager->EndFrame();
}

void PixelTestDialog::TestButtonsOff()
{
    RadioButton_Standard_Off->SetValue(true);
    RadioButton_Standard_Chase->SetValue(false);
    RadioButton_Standard_Chase13->SetValue(false);
    RadioButton_Standard_Chase14->SetValue(false);
    RadioButton_Standard_Chase15->SetValue(false);
    RadioButton_Standard_Alternate->SetValue(false);
    RadioButton_Standard_Twinkle5->SetValue(false);
    RadioButton_Standard_Twinkle10->SetValue(false);
    RadioButton_Standard_Twinkle25->SetValue(false);
    RadioButton_Standard_Twinkle50->SetValue(false);
    RadioButton_Standard_Shimmer->SetValue(false);
    RadioButton_Standard_Background->SetValue(false);

    RadioButton_RGB_Off->SetValue(true);
    RadioButton_RGB_Chase->SetValue(false);
    RadioButton_RGB_Chase13->SetValue(false);
    RadioButton_RGB_Chase14->SetValue(false);
    RadioButton_RGB_Chase15->SetValue(false);
    RadioButton_RGB_Alternate->SetValue(false);
    RadioButton_RGB_Twinkle5->SetValue(false);
    RadioButton_RGB_Twinkle10->SetValue(false);
    RadioButton_RGB_Twinkle25->SetValue(false);
    RadioButton_RGB_Twinkle50->SetValue(false);
    RadioButton_RGB_Shimmer->SetValue(false);
    RadioButton_RGB_Background->SetValue(false);

    RadioButton_RGBCycle_Off->SetValue(true);
    RadioButton_RGBCycle_ABC->SetValue(false);
    RadioButton_RGBCycle_ABCAll->SetValue(false);
    RadioButton_RGBCycle_ABCAllNone->SetValue(false);
    RadioButton_RGBCycle_MixedColors->SetValue(false);
    RadioButton_RGBCycle_RGBW->SetValue(false);

    RadioButton_Controller_Off->SetValue(true);
    RadioButton_Controller_CyclePorts->SetValue(false);
    RadioButton_Controller_PixelCount->SetValue(false);
}

xltest::TestFunction PixelTestDialog::GetTestFunction(int notebookSelection)
{
    _chaseWholeSelection = false;

    switch (notebookSelection) {
    case 0:
        if (RadioButton_Standard_Off->GetValue()) {
            return xltest::TestFunction::OFF;
        } else if (RadioButton_Standard_Chase->GetValue()) {
            _chaseWholeSelection = true;
            return xltest::TestFunction::CHASE;
        } else if (RadioButton_Standard_Chase13->GetValue()) {
            _chaseGrouping = 3;
            return xltest::TestFunction::CHASE;
        } else if (RadioButton_Standard_Chase14->GetValue()) {
            _chaseGrouping = 4;
            return xltest::TestFunction::CHASE;
        } else if (RadioButton_Standard_Chase15->GetValue()) {
            _chaseGrouping = 5;
            return xltest::TestFunction::CHASE;
        } else if (RadioButton_Standard_Alternate->GetValue()) {
            _chaseGrouping = 2;
            return xltest::TestFunction::CHASE;
        } else if (RadioButton_Standard_Twinkle5->GetValue()) {
            _twinkleRatio = 20;
            return xltest::TestFunction::TWINKLE;
        } else if (RadioButton_Standard_Twinkle10->GetValue()) {
            _twinkleRatio = 10;
            return xltest::TestFunction::TWINKLE;
        } else if (RadioButton_Standard_Twinkle25->GetValue()) {
            _twinkleRatio = 4;
            return xltest::TestFunction::TWINKLE;
        } else if (RadioButton_Standard_Twinkle50->GetValue()) {
            _twinkleRatio = 2;
            return xltest::TestFunction::TWINKLE;
        } else if (RadioButton_Standard_Shimmer->GetValue()) {
            return xltest::TestFunction::SHIMMER;
        } else if (RadioButton_Standard_Background->GetValue()) {
            return xltest::TestFunction::DIM;
        }
        break;
    case 1:
        if (RadioButton_RGB_Off->GetValue()) {
            return xltest::TestFunction::OFF;
        } else if (RadioButton_RGB_Chase->GetValue()) {
            _chaseWholeSelection = true;
            return xltest::TestFunction::CHASE;
        } else if (RadioButton_RGB_Chase13->GetValue()) {
            _chaseGrouping = 3;
            return xltest::TestFunction::CHASE;
        } else if (RadioButton_RGB_Chase14->GetValue()) {
            _chaseGrouping = 4;
            return xltest::TestFunction::CHASE;
        } else if (RadioButton_RGB_Chase15->GetValue()) {
            _chaseGrouping = 5;
            return xltest::TestFunction::CHASE;
        } else if (RadioButton_RGB_Alternate->GetValue()) {
            _chaseGrouping = 2;
            return xltest::TestFunction::CHASE;
        } else if (RadioButton_RGB_Twinkle5->GetValue()) {
            _twinkleRatio = 20;
            return xltest::TestFunction::TWINKLE;
        } else if (RadioButton_RGB_Twinkle10->GetValue()) {
            _twinkleRatio = 10;
            return xltest::TestFunction::TWINKLE;
        } else if (RadioButton_RGB_Twinkle25->GetValue()) {
            _twinkleRatio = 4;
            return xltest::TestFunction::TWINKLE;
        } else if (RadioButton_RGB_Twinkle50->GetValue()) {
            _twinkleRatio = 2;
            return xltest::TestFunction::TWINKLE;
        } else if (RadioButton_RGB_Shimmer->GetValue()) {
            return xltest::TestFunction::SHIMMER;
        } else if (RadioButton_RGB_Background->GetValue()) {
            return xltest::TestFunction::DIM;
        }
        break;
    case 2:
        if (RadioButton_RGBCycle_Off->GetValue()) {
            return xltest::TestFunction::OFF;
        } else if (RadioButton_RGBCycle_ABC->GetValue()) {
            _chaseGrouping = 3;
            return xltest::TestFunction::CHASE;
        } else if (RadioButton_RGBCycle_ABCAll->GetValue()) {
            _chaseGrouping = 4;
            return xltest::TestFunction::CHASE;
        } else if (RadioButton_RGBCycle_ABCAllNone->GetValue()) {
            _chaseGrouping = 5;
            return xltest::TestFunction::CHASE;
        } else if (RadioButton_RGBCycle_MixedColors->GetValue()) {
            return xltest::TestFunction::DIM;
        } else if (RadioButton_RGBCycle_RGBW->GetValue()) {
            return xltest::TestFunction::RGBW;
        }
        break;
    case 3:
        if (RadioButton_Controller_Off->GetValue()) {
            return xltest::TestFunction::OFF;
        } else if (RadioButton_Controller_CyclePorts->GetValue()) {
            return xltest::TestFunction::PortCycle;
        } else if (RadioButton_Controller_PixelCount->GetValue()) {
            return xltest::TestFunction::ColorBlocks;
        }
        break;
    }

    return xltest::TestFunction::OFF;
}

xltest::TestParameters PixelTestDialog::BuildTestParameters(int notebookSelection)
{
    xltest::TestParameters params;

    int mode = notebookSelection;
    if (mode < 0) mode = 0;
    if (mode > 3) mode = 3;
    params.mode = static_cast<xltest::TestMode>(mode);

    // Sets _chaseGrouping / _chaseWholeSelection / _twinkleRatio as a side effect.
    params.function = GetTestFunction(notebookSelection);

    params.speed = Slider_Speed->GetValue();
    params.chaseGrouping = _chaseGrouping;
    params.chaseWholeSelection = _chaseWholeSelection;
    params.twinkleRatio = _twinkleRatio;
    params.backgroundIntensity = Slider_Standard_Background->GetValue();
    params.highlightIntensity = Slider_Standard_Highlight->GetValue();
    params.backgroundColor[0] = Slider_RGB_BG_R->GetValue();
    params.backgroundColor[1] = Slider_RGB_BG_G->GetValue();
    params.backgroundColor[2] = Slider_RGB_BG_B->GetValue();
    params.highlightColor[0] = Slider_RGB_H_R->GetValue();
    params.highlightColor[1] = Slider_RGB_H_G->GetValue();
    params.highlightColor[2] = Slider_RGB_H_B->GetValue();
    params.tag50th = CheckBox_Tag50th->GetValue();
    params.frameTimeMS = TEST_TIMER_INTERVAL_MS;

    if (params.mode == xltest::TestMode::Controller) {
        wxTreeListItem i = TreeListCtrl_Controllers->GetFirstChild(TreeListCtrl_Controllers->GetRootItem());
        while (i != nullptr) {
            TestItemBase* tc = (TestItemBase*)TreeListCtrl_Controllers->GetItemData(i);
            if (tc != nullptr && tc->IsClickable() && tc->GetType() == "Controller") {
                CPR_ControllerTestItem* con = (CPR_ControllerTestItem*)tc;
                for (auto* p : con->GetPorts()) {
                    if (!p->IsClickable()) continue;
                    xltest::TestPort port;
                    port.port = p->GetPort();
                    port.firstChannel = p->GetFirstChannel();
                    port.lastChannel = p->GetLastChannel();
                    params.ports.push_back(port);
                }
            }
            i = TreeListCtrl_Controllers->GetNextSibling(i);
        }
    }

    return params;
}

void PixelTestDialog::OnTimer(long curtime)
{
    const int notebookSelection = Notebook2->GetSelection();
    const xltest::TestParameters params = BuildTestParameters(notebookSelection);

    if (notebookSelection != _lastNotebookSelection || params.function != _lastTestFunction) {
        _lastNotebookSelection = notebookSelection;
        _lastTestFunction = params.function;
        _checkChannelList = true;
    }

    if (_checkChannelList) {
        xltest::TestPatternEngine::ApplySuspend(_outputManager, _channelTracker,
                                                CheckBox_SuppressUnusedOutputs->GetValue());
        if (params.function == xltest::TestFunction::RGBW) {
            _testEngine.SetChannels(GetCheckedItems(), GetCheckedItems('R'), GetCheckedItems('G'),
                                    GetCheckedItems('B'), GetCheckedItems('W'));
        } else {
            _testEngine.SetChannels(GetCheckedItems());
        }
        _checkChannelList = false;
    }

    _testEngine.Frame(_outputManager, params, curtime);
    StatusBar1->SetLabelText(_testEngine.GetStatus());
}

char PixelTestDialog::GetChannelColour(long ch)
{
    // assume the channel is from the same model as the last channel ... this saves looking through all the models first
    if (_lastModel != nullptr) {
        char c = _lastModel->GetModelAbsoluteChannelColour(ch);
        if (c != ' ') {
            return c;
        }
    }

    for (const auto& it : _models) {
        char c = it->GetModelAbsoluteChannelColour(ch);
        if (c != ' ') {
            _lastModel = it.get();
            return c;
        }
    }

    return ' ';
}

void PixelTestDialog::OnCheckBox_OutputToLightsClick(wxCommandEvent& event)
{
    if (CheckBox_OutputToLights->IsChecked()) {
        if (GetConfigBool("OutputActive", false)) {
            DisplayWarning("Another process seems to be outputting to lights right now. This may not generate the result expected.", this);
        }

        _uploadedControllers.clear();
        EnsureCheckedControllersUploaded();
        Timer1.Start(TEST_TIMER_INTERVAL_MS, wxTIMER_CONTINUOUS);
    } else {
        Timer1.Stop();
        wxTimerEvent ev(Timer1);
        OnTimer1Trigger(ev);
        _outputManager->StopOutput();
        SetConfigBool("OutputActive", false);
        _uploadedControllers.clear();
    }
}

std::string PixelTestDialog::SerialiseSettings()
{
    int standardFunction = 0;
    if (RadioButton_Standard_Chase->GetValue()) {
        standardFunction = 1;
    } else if (RadioButton_Standard_Chase13->GetValue()) {
        standardFunction = 2;
    } else if (RadioButton_Standard_Chase14->GetValue()) {
        standardFunction = 3;
    } else if (RadioButton_Standard_Chase15->GetValue()) {
        standardFunction = 4;
    } else if (RadioButton_Standard_Alternate->GetValue()) {
        standardFunction = 5;
    } else if (RadioButton_Standard_Twinkle5->GetValue()) {
        standardFunction = 6;
    } else if (RadioButton_Standard_Twinkle10->GetValue()) {
        standardFunction = 7;
    } else if (RadioButton_Standard_Twinkle25->GetValue()) {
        standardFunction = 8;
    } else if (RadioButton_Standard_Twinkle50->GetValue()) {
        standardFunction = 9;
    } else if (RadioButton_Standard_Shimmer->GetValue()) {
        standardFunction = 10;
    } else if (RadioButton_Standard_Background->GetValue()) {
        standardFunction = 11;
    }

    int rgbFunction = 0;
    if (RadioButton_RGB_Chase->GetValue()) {
        rgbFunction = 1;
    } else if (RadioButton_RGB_Chase13->GetValue()) {
        rgbFunction = 2;
    } else if (RadioButton_RGB_Chase14->GetValue()) {
        rgbFunction = 3;
    } else if (RadioButton_RGB_Chase15->GetValue()) {
        rgbFunction = 4;
    } else if (RadioButton_RGB_Alternate->GetValue()) {
        rgbFunction = 5;
    } else if (RadioButton_RGB_Twinkle5->GetValue()) {
        rgbFunction = 6;
    } else if (RadioButton_RGB_Twinkle10->GetValue()) {
        rgbFunction = 7;
    } else if (RadioButton_RGB_Twinkle25->GetValue()) {
        rgbFunction = 8;
    } else if (RadioButton_RGB_Twinkle50->GetValue()) {
        rgbFunction = 9;
    } else if (RadioButton_RGB_Shimmer->GetValue()) {
        rgbFunction = 10;
    } else if (RadioButton_RGB_Background->GetValue()) {
        rgbFunction = 11;
    }

    int rgbCycleFunction = 0;
    if (RadioButton_RGBCycle_ABC->GetValue()) {
        rgbCycleFunction = 1;
    } else if (RadioButton_RGBCycle_ABCAll->GetValue()) {
        rgbCycleFunction = 2;
    } else if (RadioButton_RGBCycle_ABCAllNone->GetValue()) {
        rgbCycleFunction = 3;
    } else if (RadioButton_RGBCycle_MixedColors->GetValue()) {
        rgbCycleFunction = 4;
    } else if (RadioButton_RGBCycle_RGBW->GetValue()) {
        rgbCycleFunction = 5;
    }

    int controllerFunction{ 0 };
    if (RadioButton_Controller_CyclePorts->GetValue()) {
        controllerFunction = 1;
    } else if (RadioButton_Controller_PixelCount->GetValue()) {
        controllerFunction = 2;
    }

    int speed = Slider_Speed->GetValue();

    int standardBackground = Slider_Standard_Background->GetValue();
    int standardHighlight = Slider_Standard_Highlight->GetValue();

    int rgbBackgroundR = Slider_RGB_BG_R->GetValue();
    int rgbBackgroundG = Slider_RGB_BG_G->GetValue();
    int rgbBackgroundB = Slider_RGB_BG_B->GetValue();
    int rgbHighlightR = Slider_RGB_H_R->GetValue();
    int rgbHighlightG = Slider_RGB_H_G->GetValue();
    int rgbHighlightB = Slider_RGB_H_B->GetValue();

    bool suspend = CheckBox_SuppressUnusedOutputs->GetValue();

    int notebookSelection = Notebook2->GetSelection();

    return wxString::Format("%d|%d|%d|%d|%d|%d|%d|%d|%d|%d|%d|%d|%s|%d|%d",
                            speed,
                            standardFunction, standardBackground, standardHighlight,
                            rgbFunction, rgbBackgroundR, rgbBackgroundG, rgbBackgroundB,
                            rgbHighlightR, rgbHighlightG, rgbHighlightB,
                            rgbCycleFunction, suspend ? "T" : "F", notebookSelection, controllerFunction)
        .ToStdString();
}

void PixelTestDialog::DeserialiseSettings(const std::string& settings)
{
    if (settings == "") {
        // set defaults for fresh install
        Notebook2->SetSelection(2); // 2 - RGB Cycle
        RadioButton_RGBCycle_ABC->SetValue(true); // RGB Cycle A-B-C
        return;
    }

    wxArrayString values = wxSplit(settings, '|');

    TestButtonsOff();
    RadioButton_Standard_Off->SetValue(false);
    RadioButton_RGB_Off->SetValue(false);
    RadioButton_RGBCycle_Off->SetValue(false);

    if (values.size() >= 12) {
        Slider_Speed->SetValue(wxAtoi(values[0]));
        switch (wxAtoi(values[1])) {
        case 1:
            RadioButton_Standard_Chase->SetValue(true);
            break;
        case 2:
            RadioButton_Standard_Chase13->SetValue(true);
            break;
        case 3:
            RadioButton_Standard_Chase14->SetValue(true);
            break;
        case 4:
            RadioButton_Standard_Chase15->SetValue(true);
            break;
        case 5:
            RadioButton_Standard_Alternate->SetValue(true);
            break;
        case 6:
            RadioButton_Standard_Twinkle5->SetValue(true);
            break;
        case 7:
            RadioButton_Standard_Twinkle10->SetValue(true);
            break;
        case 8:
            RadioButton_Standard_Twinkle25->SetValue(true);
            break;
        case 9:
            RadioButton_Standard_Twinkle50->SetValue(true);
            break;
        case 10:
            RadioButton_Standard_Shimmer->SetValue(true);
            break;
        case 11:
            RadioButton_Standard_Background->SetValue(true);
            break;
        default:
            RadioButton_Standard_Off->SetValue(true);
            break;
        }
        Slider_Standard_Background->SetValue(wxAtoi(values[2]));
        Slider_Standard_Highlight->SetValue(wxAtoi(values[3]));

        switch (wxAtoi(values[4])) {
        case 1:
            RadioButton_RGB_Chase->SetValue(true);
            break;
        case 2:
            RadioButton_RGB_Chase13->SetValue(true);
            break;
        case 3:
            RadioButton_RGB_Chase14->SetValue(true);
            break;
        case 4:
            RadioButton_RGB_Chase15->SetValue(true);
            break;
        case 5:
            RadioButton_RGB_Alternate->SetValue(true);
            break;
        case 6:
            RadioButton_RGB_Twinkle5->SetValue(true);
            break;
        case 7:
            RadioButton_RGB_Twinkle10->SetValue(true);
            break;
        case 8:
            RadioButton_RGB_Twinkle25->SetValue(true);
            break;
        case 9:
            RadioButton_RGB_Twinkle50->SetValue(true);
            break;
        case 10:
            RadioButton_RGB_Shimmer->SetValue(true);
            break;
        case 11:
            RadioButton_RGB_Background->SetValue(true);
            break;
        default:
            RadioButton_RGB_Off->SetValue(true);
            break;
        }
        Slider_RGB_BG_R->SetValue(wxAtoi(values[5]));
        Slider_RGB_BG_G->SetValue(wxAtoi(values[6]));
        Slider_RGB_BG_B->SetValue(wxAtoi(values[7]));
        Slider_RGB_H_R->SetValue(wxAtoi(values[8]));
        Slider_RGB_H_G->SetValue(wxAtoi(values[9]));
        Slider_RGB_H_B->SetValue(wxAtoi(values[10]));

        switch (wxAtoi(values[11])) {
        case 1:
            RadioButton_RGBCycle_ABC->SetValue(true);
            break;
        case 2:
            RadioButton_RGBCycle_ABCAll->SetValue(true);
            break;
        case 3:
            RadioButton_RGBCycle_ABCAllNone->SetValue(true);
            break;
        case 4:
            RadioButton_RGBCycle_MixedColors->SetValue(true);
            break;
        case 5:
            RadioButton_RGBCycle_RGBW->SetValue(true);
            break;
        default:
            RadioButton_RGBCycle_Off->SetValue(true);
            break;
        }

        if (values.size() >= 13) {
            if (values[12] == "T") {
                CheckBox_SuppressUnusedOutputs->SetValue(true);
            }
        }

        if (values.size() >= 14) {
            switch (wxAtoi(values[13])) {
            case 1: 
                Notebook2->SetSelection(1); // 1 - RGB Chase
                break;
            case 2: 
                Notebook2->SetSelection(2); // 2 - RGB Cycle
                break;
            case 3:
                Notebook2->SetSelection(3); // 3 - Controller
                break;
            default: 
                Notebook2->SetSelection(0); // 0 - Standard
                break;
            }
        }
        if (values.size() >= 15) {
            switch (wxAtoi(values[14])) {
            case 1:
                RadioButton_Controller_CyclePorts->SetValue(true);
                break;
            case 2:
                RadioButton_Controller_PixelCount->SetValue(true);
                break;
            default:
                RadioButton_Controller_Off->SetValue(true);
                break;
            }
        }
    }
}

void PixelTestDialog::OnClose(wxCloseEvent& event)
{
    if (CheckBox_OutputToLights->IsChecked()) {
        Timer1.Stop();
        _outputManager->AllOff();
        _outputManager->StopOutput();
        SetConfigBool("OutputActive", false);
    }

    auto* config = GetXLightsConfig();
    config->Write("xLightsTestSettings", wxString(SerialiseSettings()));

    EndDialog(0);
}

void PixelTestDialog::SetCheckBoxItemFromTracker(wxTreeListCtrl* tree, wxTreeListItem item, wxCheckBoxState parentState)
{
    wxTreeListItem i = tree->GetFirstChild(item);
    while (i != nullptr) {
        if (tree->GetItemText(i) == "Dummy") {
            if (tree->GetCheckedState(i) != parentState) {
                tree->CheckItem(i, parentState);
            }
        } else {
            TestItemBase* tc = (TestItemBase*)tree->GetItemData(i);
            auto state = tc->GetState(_channelTracker);
            if (tree->GetCheckedState(i) != state) {
                tree->CheckItem(i, state);
            }
            SetCheckBoxItemFromTracker(tree, i, tree->GetCheckedState(i));
        }
        i = tree->GetNextSibling(i);
    }
}

void PixelTestDialog::OnCheckBox_SuppressUnusedOutputsClick(wxCommandEvent& event)
{
    SetSuspend(CheckBox_SuppressUnusedOutputs->GetValue());
}

void PixelTestDialog::SetSuspend(bool suspend)
{
    xltest::TestPatternEngine::ApplySuspend(_outputManager, _channelTracker, suspend);
}

void PixelTestDialog::OnNotebook1PageChanged(wxNotebookEvent& event)
{
    // need to go through all items in the tree on the selected page and update them based on channels
    wxTreeListCtrl* tree = (event.GetSelection() == 0 ? TreeListCtrl_Outputs : (event.GetSelection() == 1 ? TreeListCtrl_ModelGroups : (event.GetSelection() == 2 ? TreeListCtrl_Models : (event.GetSelection() == 4 ? TreeListCtrl_Controllers : nullptr))));
    if (tree != nullptr) {
        SetCheckBoxItemFromTracker(tree, tree->GetRootItem(), wxCheckBoxState::wxCHK_UNCHECKED);
        wxTreeListItems selections;
        tree->GetSelections(selections);
        SetRightPreviewModel(selections.empty() ? std::string() : ModelNameForTreeItem(tree, selections.front()));
    }
    else
    {
        LightModelFromTracker(PreviewModel(_modelPreview));
        RenderPreview(_modelPreview);
    }
    UpdateRightPreviewVisibility();
}

void PixelTestDialog::OnCheckBox_Tag50thClick(wxCommandEvent& event)
{
}

void PixelTestDialog::OnChoice_VisualModelSelect(wxCommandEvent& event)
{
    SelectVisualModel(Choice_VisualModel->GetStringSelection().ToStdString());
}
