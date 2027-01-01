/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include <spdlog/fmt/fmt.h>

#include "MatrixModel.h"
#include "ModelScreenLocation.h"
#include "xLightsVersion.h"
#include "UtilFunctions.h"
#include "../graphics/IModelPreview.h"
#include "ModelManager.h"
#include "CustomModel.h"
#include "../XmlSerializer/XmlNodeKeys.h"

#include <algorithm>
#include <numeric>
#include <set>

#include <log.h>

MatrixModel::MatrixModel(const ModelManager &manager) : ModelWithScreenLocation(manager)
{
    DisplayAs = DisplayAsType::Matrix;
}

MatrixModel::~MatrixModel()
{
}

std::list<std::string> MatrixModel::CheckModelSettings()
{
   std::list<std::string> res;

   if (!UsesStartNodes() && !StartsWith(StringType, "Single Color") && _nodesPerString % _strandsPerString != 0)
   {
       res.push_back(fmt::format("    ERR: Model {} strands are not equally sized {} does not divide into string length {} evenly. As a result only {} of {} nodes are initialised.", GetName(), _strandsPerString, _nodesPerString, (int)GetNodeCount(), _numStrings * _nodesPerString));
   }

   res.splice(res.end(), Model::CheckModelSettings());
   return res;
}

int MatrixModel::GetNumStrands() const {
    if (SingleChannel || SingleNode) {
        return _numStrings;
    }
    if (UsesStartNodes()) {
        return _strandCount;
    }
    return _numStrings*_strandsPerString;
}

int MatrixModel::NodesPerString() const
{
    if (SingleNode) {
        return 1;
    }
    if (UsesStartNodes()) {
        int nodes = _indivStartNodes[1] - _indivStartNodes[0];
        int ts = GetSmartTs();
        return ts <= 1 ? nodes : nodes * ts;
    }
    int ts = GetSmartTs();
    if (ts <= 1) {
        return _nodesPerString;
    }
    return _nodesPerString * ts;
}

bool MatrixModel::ChangeStringCount(long count, std::string & message)
{
    if (count == _numStrings) {
        return true;
    }
    if (UsesStartNodes()) {
        SetMatrixPorts((int)count);
        AddASAPWork(OutputModelManager::WORK_RELOAD_MODEL_CHANGE |
                    OutputModelManager::WORK_RELOAD_MODELLIST |
                    OutputModelManager::WORK_CALCULATE_START_CHANNELS |
                    OutputModelManager::WORK_MODELS_REWORK_STARTCHANNELS, "MatrixModel::ChangeStringCount::MatrixStringCount");
        return true;
    }
    auto oldTotalPix = _numStrings * _nodesPerString;
    auto oldTotalStands = _numStrings * _strandsPerString;
    if (oldTotalPix % count != 0) {
        message = "Pixel Count (" + std::to_string(oldTotalPix) + ") is not divisible by " + std::to_string(count);
        return false;
    }
    if (oldTotalStands % count != 0) {
        message = "Stand Count (" + std::to_string(oldTotalStands) + ") is not divisible by " + std::to_string(count);
        return false;
    }

    auto newNodesPerString = oldTotalPix / count;
    auto newStrandsPerString = oldTotalStands / count;

    _numStrings = (int)count;
    _nodesPerString = (int)newNodesPerString;
    _strandsPerString = (int)newStrandsPerString;
    AddASAPWork(OutputModelManager::WORK_RELOAD_MODEL_CHANGE |
                OutputModelManager::WORK_RELOAD_MODELLIST |
                OutputModelManager::WORK_CALCULATE_START_CHANNELS |
                OutputModelManager::WORK_MODELS_REWORK_STARTCHANNELS, "MatrixModel::ChangeStringCount::MatrixStringCount");
    return true;
}

// We do this separately as derived models such as Tree assume BufX/Y is set as if it was not single channel
// This goes back and sets them to more appropriate values.
void MatrixModel::InitSingleChannelModel()
{
    // rework bufX/bufY for singleChannel
    if (SingleNode)
    {
        if (_strandsPerString < 1) _strandsPerString = 1;
        int NumStrands = _numStrings * _strandsPerString;
        int PixelsPerStrand = _nodesPerString / _strandsPerString;
        if (_vMatrix)
        {
            SetBufferSize(SingleNode ? 1 : PixelsPerStrand, SingleNode ? _numStrings : NumStrands);
            int x = 0;
            for (size_t n = 0; n < Nodes.size(); n++) {
                for (auto& c : Nodes[n]->Coords)
                {
                    c.bufX = IsLtoR ? x : NumStrands - x - 1;
                    c.bufY = 0;
                }
                x++;
            }
        }
        else
        {
            SetBufferSize(SingleNode ? _numStrings : NumStrands, SingleNode ? 1 : PixelsPerStrand);
            int y = 0;
            for (size_t n = 0; n < Nodes.size(); n++) {
                for (auto& c : Nodes[n]->Coords)
                {
                    c.bufY = IsLtoR ? y : NumStrands - y - 1;
                    c.bufX = 0;
                }
                y++;
            }
        }
    }
}

bool MatrixModel::SupportsStartNodes() const
{
    return GetDisplayAs() == DisplayAsType::Matrix && !SingleNode;
}

bool MatrixModel::UsesStartNodes() const
{
    return SupportsStartNodes() && _hasIndivNodes && _numStrings > 1 && _strandCount > 0 && _strandPixels > 0 &&
           (int)_indivStartNodes.size() == _numStrings;
}

int MatrixModel::GetMatrixStrands() const
{
    if (UsesStartNodes()) {
        return _strandCount;
    }
    return _numStrings * std::max(1, std::min(_strandsPerString, _nodesPerString));
}

int MatrixModel::GetMatrixStrandPixels() const
{
    if (UsesStartNodes()) {
        return _strandPixels;
    }
    return _nodesPerString / std::max(1, std::min(_strandsPerString, _nodesPerString));
}

int MatrixModel::GetMatrixStartNode(int port) const
{
    if (port <= 0) {
        return 1;
    }
    if (UsesStartNodes()) {
        return port < (int)_indivStartNodes.size() ? _indivStartNodes[port] : 1;
    }
    return port * GetMatrixStrandPixels() * (GetMatrixStrands() / std::max(1, _numStrings)) + 1;
}

void MatrixModel::SetMatrixSize(int width, int height)
{
    width = std::max(1, width);
    height = std::max(1, height);
    ApplyGeometry(_vMatrix ? width : height, _vMatrix ? height : width);
}

void MatrixModel::SetMatrixPorts(int ports)
{
    ports = std::max(1, ports);
    const int strands = GetMatrixStrands();
    const int strandPixels = GetMatrixStrandPixels();
    _numStrings = ports;
    _hasIndivNodes = false;
    _indivStartNodes.clear();
    ApplyGeometry(strands, strandPixels);
}

void MatrixModel::SetMatrixStartNode(int port, int node)
{
    if (!SupportsStartNodes() || port <= 0 || port >= _numStrings) {
        return;
    }
    if (!UsesStartNodes()) {
        _strandCount = GetMatrixStrands();
        _strandPixels = GetMatrixStrandPixels();
        _indivStartNodes.resize(_numStrings);
        for (int i = 0; i < _numStrings; ++i) {
            _indivStartNodes[i] = GetMatrixStartNode(i);
        }
        _hasIndivNodes = true;
    }
    _indivStartNodes[port] = node;
    ClampStartNodes();
    SyncLegacyCounts();
    DropStartNodesIfEven();
}

void MatrixModel::ApplyGeometry(int strands, int strandPixels)
{
    strands = std::max(1, strands);
    strandPixels = std::max(1, strandPixels);
    if (UsesStartNodes()) {
        _strandCount = strands;
        _strandPixels = strandPixels;
        ClampStartNodes();
        SyncLegacyCounts();
        DropStartNodesIfEven();
        return;
    }
    if (strands % _numStrings == 0 || !SupportsStartNodes()) {
        _strandsPerString = std::max(1, strands / _numStrings);
        _nodesPerString = strandPixels * _strandsPerString;
        return;
    }
    _strandCount = strands;
    _strandPixels = strandPixels;
    _hasIndivNodes = true;
    ResetStartNodesEvenly();
    SyncLegacyCounts();
}

// The same number of pixels on every port if that works out, otherwise whole strands.
void MatrixModel::ResetStartNodesEvenly()
{
    const int pixels = _strandCount * _strandPixels;
    const bool equal = CanSplitEqually(pixels, _numStrings);
    _indivStartNodes.resize(_numStrings);
    for (int i = 0; i < _numStrings; ++i) {
        _indivStartNodes[i] = equal ? i * (pixels / _numStrings) + 1
                                    : (int)((long long)i * _strandCount / _numStrings) * _strandPixels + 1;
    }
}

void MatrixModel::ClampStartNodes()
{
    const int total = _strandCount * _strandPixels;
    _indivStartNodes.resize(_numStrings);
    _indivStartNodes[0] = 1;
    for (int i = 1; i < _numStrings; ++i) {
        const int lo = _indivStartNodes[i - 1] + 1;
        const int hi = std::max(lo, total - (_numStrings - 1 - i));
        _indivStartNodes[i] = std::clamp(_indivStartNodes[i], lo, hi);
    }
}

// Older versions only read these, so keep them close to the real size.
void MatrixModel::SyncLegacyCounts()
{
    _strandsPerString = std::max(1, _strandCount / _numStrings);
    _nodesPerString = _strandPixels * _strandsPerString;
}

// An even split on whole strands goes back to the classic layout, where each
// string starts its own zig-zag.
void MatrixModel::DropStartNodesIfEven()
{
    if (_strandCount % _numStrings != 0) {
        return;
    }
    const int perPort = (_strandCount / _numStrings) * _strandPixels;
    for (int i = 0; i < _numStrings; ++i) {
        if (_indivStartNodes[i] != i * perPort + 1) {
            return;
        }
    }
    _hasIndivNodes = false;
    _indivStartNodes.clear();
}

// Lay the whole matrix out as one zig-zag, then hand each node to the port
// whose start node it follows.
void MatrixModel::InitStartNodeMatrix()
{
    const int numStrings = _numStrings;
    const int strandsPerString = _strandsPerString;
    const int nodesPerString = _nodesPerString;
    _numStrings = 1;
    _strandsPerString = _strandCount;
    _nodesPerString = _strandCount * _strandPixels;
    if (_vMatrix) {
        InitVMatrix();
    } else {
        InitHMatrix();
    }
    _numStrings = numStrings;
    _strandsPerString = strandsPerString;
    _nodesPerString = nodesPerString;

    const int chanPerNode = GetNodeChannelCount(StringType);
    int port = 0;
    for (size_t n = 0; n < Nodes.size(); ++n) {
        while (port + 1 < _numStrings && (int)n + 1 >= _indivStartNodes[port + 1]) {
            ++port;
        }
        Nodes[n]->StringNum = port;
        Nodes[n]->ActChan = stringStartChan[port] + ((int)n + 1 - _indivStartNodes[port]) * chanPerNode;
    }
}

bool MatrixModel::CanSplitEqually(int pixels, int ports)
{
    return ports > 0 && pixels % ports == 0;
}

// Whole strands while there are enough to go round.
std::vector<MatrixModel::PortStart> MatrixModel::DefaultPortStarts(int strands, int strandPixels, int ports)
{
    const int unit = ports <= strands ? strandPixels : 1;
    const long long units = ports <= strands ? strands : (long long)strands * strandPixels;
    std::vector<PortStart> starts(std::max(0, ports));
    for (int i = 0; i < ports; ++i) {
        starts[i].pixel = (int)(i * units / ports) * unit + 1;
    }
    return starts;
}

bool MatrixModel::ArePortStartsValid(const std::vector<PortStart>& starts, int pixels)
{
    if (starts.size() > MAX_CUSTOM_MODEL_PORTS) {
        return false;
    }
    std::set<int> used;
    for (const auto& s : starts) {
        if (s.pixel < 1 || s.pixel > pixels || !used.insert(s.pixel).second) {
            return false;
        }
    }
    return used.count(1) == 1;
}

Model* MatrixModel::CreateCustomModel(const std::vector<PortStart>& starts) const
{
    const int strandPixels = GetMatrixStrandPixels();
    const int pixels = GetMatrixStrands() * strandPixels;
    if (!SupportsStartNodes() || !ArePortStartsValid(starts, pixels)) {
        return nullptr;
    }
    auto* custom = dynamic_cast<CustomModel*>(GetModelManager().CreateDefaultModel("Custom", ModelStartChannel));
    if (custom == nullptr) {
        return nullptr;
    }

    std::vector<size_t> order(starts.size());
    std::iota(order.begin(), order.end(), 0);
    std::sort(order.begin(), order.end(), [&](size_t a, size_t b) { return starts[a].pixel < starts[b].pixel; });
    std::vector<int> counts(starts.size());
    for (size_t i = 0; i < order.size(); ++i) {
        const int end = i + 1 < order.size() ? starts[order[i + 1]].pixel : pixels + 1;
        counts[order[i]] = end - starts[order[i]].pixel;
    }
    std::vector<int> startNodes(starts.size(), 1);
    for (size_t i = 1; i < starts.size(); ++i) {
        startNodes[i] = startNodes[i - 1] + counts[i - 1];
    }

    const int width = GetMatrixWidth();
    const int height = GetMatrixHeight();
    std::vector<std::vector<std::vector<int>>> data(1, std::vector<std::vector<int>>(height, std::vector<int>(width, 0)));
    // [first, last] is what earlier ports have left free on the current strand.
    int strand = 0;
    int first = 0;
    int last = strandPixels - 1;
    for (size_t port : order) {
        bool backwards = starts[port].farEnd;
        for (int i = 0; i < counts[port]; ++i) {
            const int along = backwards ? last-- : first++;
            (_vMatrix ? data[0][along][strand] : data[0][strand][along]) = startNodes[port] + i;
            if (first > last) {
                ++strand;
                first = 0;
                last = strandPixels - 1;
                backwards = !backwards;
            }
        }
    }

    custom->SetName(GetName());
    custom->SetStringType(StringType);
    custom->SetPixelSize(GetPixelSize());
    custom->SetLayoutGroup(GetLayoutGroup());
    custom->SetControllerName(GetControllerName());
    custom->SetNumStrings((int)starts.size());
    custom->SetHasIndivStartNodes(starts.size() > 1);
    if (starts.size() > 1) {
        custom->SetIndivStartNodesCount((int)starts.size());
        for (size_t i = 0; i < startNodes.size(); ++i) {
            custom->SetIndivStartNode((int)i, startNodes[i]);
        }
    }
    custom->SetCustomWidth(width);
    custom->SetCustomHeight(height);
    custom->SetCustomDepth(1);
    custom->SetCustomData(data);
    custom->CopyGeometryFrom(*this);
    return custom;
}

// Hand-edited layouts can carry out-of-order start nodes; fix them before the
// per-port start channels are derived from them.
void MatrixModel::SetStringStartChannels(int NumberOfStrings, int StartChannel, int ChannelsPerString)
{
    if (UsesStartNodes()) {
        ClampStartNodes();
    }
    Model::SetStringStartChannels(NumberOfStrings, StartChannel, ChannelsPerString);
}

void MatrixModel::InitModel() {
    if (UsesStartNodes()) {
        InitStartNodeMatrix();
    } else if (_vMatrix) {
        InitVMatrix();
    } else {
        InitHMatrix();
    }
    InitSingleChannelModel();
    screenLocation.RenderDp = 10.0f;  // give the bounding box a little depth
}

// initialize buffer coordinates
// _numStrings=number of strings
// _nodesPerString=pixels per string
// _strandsPerString=strands per string
void MatrixModel::InitVMatrix(int firstExportStrand)
{
    
    int stringnum, segmentnum;
    if (_strandsPerString < 1) _strandsPerString = 1;
    if (_strandsPerString > _nodesPerString) {
        _strandsPerString = _nodesPerString;
    }
    int NumStrands = _numStrings * _strandsPerString;
    int PixelsPerStrand = _nodesPerString / _strandsPerString;
    int PixelsPerString = PixelsPerStrand * _strandsPerString;
    SetBufferSize(ApplyLowDefinition(PixelsPerStrand), ApplyLowDefinition(NumStrands));
    SetNodeCount(_numStrings, PixelsPerString, rgbOrder);
    screenLocation.SetRenderSize(NumStrands, PixelsPerStrand, 2.0f);
    int chanPerNode = GetNodeChannelCount(StringType);

    // create output mapping
    if (SingleNode) {
        int x = 0;
        float sx = 0;
        for (size_t n = 0; n < Nodes.size(); n++) {
            Nodes[n]->ActChan = stringStartChan[n];
            float sy = 0;
            for (auto& c : Nodes[n]->Coords) {
                c.screenX = isBotToTop ? sx : NumStrands - sx - 1;
                c.screenX -= ((float)NumStrands - 1.0) / 2.0;
                c.screenY = sy - ((float)PixelsPerStrand - 1.0) / 2.0 - 0.5;
                c.screenZ = 0;
                sy++;
                if (sy >= PixelsPerStrand) {
                    sy = 0;
                    sx++;
                }
            }

            int y = 0;
            int yincr = 1;
            for (int c = 0; c < PixelsPerString; c++) {
                Nodes[n]->Coords[c].bufX = IsLtoR ? x : NumStrands - x - 1;
                Nodes[n]->Coords[c].bufY = y;
                y += yincr;
                if (y < 0 || y >= PixelsPerStrand) {
                    yincr = -yincr;
                    y += yincr;
                    x++;
                }
            }
        }
        GetModelScreenLocation().SetRenderSize(NumStrands, PixelsPerStrand, GetModelScreenLocation().GetRenderDp());

    } else {
        std::vector<int> strandStartChan;
        strandStartChan.clear();
        strandStartChan.resize(NumStrands);
        for (int x2 = 0; x2 < NumStrands; x2++) {
            stringnum = x2 / _strandsPerString;
            segmentnum = x2 % _strandsPerString;
            strandStartChan[x2] = stringStartChan[stringnum] + segmentnum * PixelsPerStrand * chanPerNode;
        }
        if (firstExportStrand > 0 && firstExportStrand < NumStrands) {
            int offset = strandStartChan[firstExportStrand];
            for (int x2 = 0; x2 < NumStrands; x2++) {
                strandStartChan[x2] = strandStartChan[x2] - offset;
                if (strandStartChan[x2] < 0) {
                    strandStartChan[x2] += (PixelsPerStrand * NumStrands * chanPerNode);
                }
            }
        }

        if (_lowDefFactor == 100 || !SupportsLowDefinitionRender() || !GetModelManager().IsLowDefinitionRender()) {
            for (int x = 0; x < NumStrands; x++) {
                stringnum = x / _strandsPerString;
                segmentnum = x % _strandsPerString;
                for (int y = 0; y < PixelsPerStrand; y++) {
                    int idx = stringnum * PixelsPerString + segmentnum * PixelsPerStrand + y;
                    Nodes[idx]->ActChan = strandStartChan[x] + y * chanPerNode;
                    Nodes[idx]->Coords[0].bufX = IsLtoR ? x : NumStrands - x - 1;
                    Nodes[idx]->StringNum = stringnum;
                    if (HasAlternateNodes()) {
                        if (isBotToTop) {
                            if (y + 1 <= (PixelsPerStrand + 1) / 2) {
                                Nodes[idx]->Coords[0].bufY = y * 2;
                            } else {
                                Nodes[idx]->Coords[0].bufY = ((PixelsPerStrand - (y + 1)) * 2 + 1);
                            }
                        } else {
                            if (y + 1 <= (PixelsPerStrand + 1) / 2) {
                                Nodes[idx]->Coords[0].bufY = (PixelsPerStrand - 1) - (y * 2);
                            } else {
                                Nodes[idx]->Coords[0].bufY = (PixelsPerStrand - 1) - ((PixelsPerStrand - (y + 1)) * 2 + 1);
                            }
                        }
                    } else {
                        if (IsNoZigZag())
                        {
                            Nodes[idx]->Coords[0].bufY = isBotToTop == true ? y : PixelsPerStrand - y - 1;
                        } else {
                            Nodes[idx]->Coords[0].bufY = isBotToTop == (segmentnum % 2 == 0) ? y : PixelsPerStrand - y - 1;
                        }
                    }
                }
            }
            CopyBufCoord2ScreenCoord();
        } else {
            spdlog::debug("Building low definition buffer at {}%", _lowDefFactor);

            int xoffset = NumStrands / 2;
            int yoffset = PixelsPerStrand / 2;

            for (int x = 0; x < NumStrands; x++) {
                stringnum = x / _strandsPerString;
                segmentnum = x % _strandsPerString;
                for (int y = 0; y < PixelsPerStrand; y++) {
                    int idx = stringnum * PixelsPerString + segmentnum * PixelsPerStrand + y;
                    Nodes[idx]->ActChan = strandStartChan[x] + y * chanPerNode;
                    Nodes[idx]->Coords[0].bufX = IsLtoR ? x : NumStrands - x - 1;
                    Nodes[idx]->StringNum = stringnum;
                    if (HasAlternateNodes()) {
                        if (isBotToTop) {
                            if (y + 1 <= (PixelsPerStrand + 1) / 2) {
                                Nodes[idx]->Coords[0].bufY = y * 2;
                            } else {
                                Nodes[idx]->Coords[0].bufY = ((PixelsPerStrand - (y + 1)) * 2 + 1);
                            }
                        } else {
                            if (y + 1 <= (PixelsPerStrand + 1) / 2) {
                                Nodes[idx]->Coords[0].bufY = (PixelsPerStrand - 1) - (y * 2);
                            } else {
                                Nodes[idx]->Coords[0].bufY = (PixelsPerStrand - 1) - ((PixelsPerStrand - (y + 1)) * 2 + 1);
                            }
                        }
                    } else {
                        if (IsNoZigZag())
                        {
                            Nodes[idx]->Coords[0].bufY = isBotToTop == true ? y : PixelsPerStrand - y - 1;
                        } else {
                            Nodes[idx]->Coords[0].bufY = isBotToTop == (segmentnum % 2 == 0) ? y : PixelsPerStrand - y - 1;
                        }
                    }
                    // before we adjust the buffer capture the screen coordinates
                    for (size_t c = 0; c < GetCoordCount(idx); c++) {
                        Nodes[idx]->Coords[c].screenX = Nodes[idx]->Coords[0].bufX - xoffset;
                        Nodes[idx]->Coords[c].screenY = Nodes[idx]->Coords[0].bufY - yoffset;
                    }
                    // now we need to adjust the buffer coords
                    Nodes[idx]->Coords[0].bufX = ApplyLowDefinition(Nodes[idx]->Coords[0].bufX);
                    Nodes[idx]->Coords[0].bufY = ApplyLowDefinition(Nodes[idx]->Coords[0].bufY);
                }
            }
        }
    }
}

// initialize buffer coordinates
// _numStrings=number of strings
// _nodesPerString=pixels per string
// _strandsPerString=strands per string
void MatrixModel::InitHMatrix() {
    
    int idx,stringnum,segmentnum,xincr;
    if (_strandsPerString < 1) _strandsPerString = 1;
    if (_strandsPerString > _nodesPerString) {
        _strandsPerString = _nodesPerString;
    }
    int NumStrands=_numStrings*_strandsPerString;
    int PixelsPerStrand=_nodesPerString/_strandsPerString;
    int PixelsPerString=PixelsPerStrand*_strandsPerString;
    SetBufferSize(ApplyLowDefinition(NumStrands), ApplyLowDefinition(PixelsPerStrand));
    SetNodeCount(_numStrings,PixelsPerString,rgbOrder);
    screenLocation.SetRenderSize(PixelsPerStrand, NumStrands, 2.0f);
    
    int chanPerNode = GetNodeChannelCount(StringType);

    // create output mapping
    if (SingleNode) {
        int y=0;
        float sy = 0;
        for (size_t n=0; n<Nodes.size(); n++) {
            Nodes[n]->ActChan = stringStartChan[n];
            float sx = 0;
            for (auto& c : Nodes[n]->Coords)
            {
                c.screenY = isBotToTop ? sy : NumStrands - sy - 1;
                c.screenY -= ((float)NumStrands-1.0) / 2.0;
                c.screenX = sx - ((float)PixelsPerStrand-1.0) / 2.0 - 0.5;
                c.screenZ = 0;
                sx++;
                if (sx >= PixelsPerStrand)
                {
                    sx = 0;
                    sy++;
                }
            }

            int x = 0;
            xincr = 1;
            for (int c = 0; c < PixelsPerString; c++) {
                Nodes[n]->Coords[c].bufX = x;
                Nodes[n]->Coords[c].bufY = isBotToTop ? y : NumStrands - y - 1;
                x += xincr;
                if (x < 0 || x >= PixelsPerStrand) {
                    xincr = -xincr;
                    x += xincr;
                    y++;
                }
            }
        }
        GetModelScreenLocation().SetRenderSize(PixelsPerStrand, NumStrands, GetModelScreenLocation().GetRenderDp());

    } else {
        if (_lowDefFactor == 100 || !SupportsLowDefinitionRender() || !GetModelManager().IsLowDefinitionRender()) {
            for (int y = 0; y < NumStrands; y++) {
                stringnum = y / _strandsPerString;
                segmentnum = y % _strandsPerString;
                for (int x = 0; x < PixelsPerStrand; x++) {
                    idx = stringnum * PixelsPerString + segmentnum * PixelsPerStrand + x;
                    Nodes[idx]->ActChan = stringStartChan[stringnum] + segmentnum * PixelsPerStrand * chanPerNode + x * chanPerNode;

                    Nodes[idx]->Coords[0].bufY = isBotToTop ? y : NumStrands - y - 1;
                    Nodes[idx]->StringNum = stringnum;

                    if (HasAlternateNodes()) {
                        if (IsLtoR) {
                            if (x + 1 <= (PixelsPerStrand + 1) / 2) {
                                Nodes[idx]->Coords[0].bufX = x * 2;
                            } else {
                                Nodes[idx]->Coords[0].bufX = ((PixelsPerStrand - (x + 1)) * 2 + 1);
                            }
                        } else {
                            if (x + 1 <= (PixelsPerStrand + 1) / 2) {
                                Nodes[idx]->Coords[0].bufX = (PixelsPerStrand - 1) - (x * 2);
                            } else {
                                Nodes[idx]->Coords[0].bufX = (PixelsPerStrand - 1) - ((PixelsPerStrand - (x + 1)) * 2 + 1);
                            }
                        }
                    } else {
                        if (IsNoZigZag())
                        {
                            Nodes[idx]->Coords[0].bufX = IsLtoR != true ? PixelsPerStrand - x - 1 : x;
                        } else {
                            Nodes[idx]->Coords[0].bufX = IsLtoR != (segmentnum % 2 == 0) ? PixelsPerStrand - x - 1 : x;
                        }
                    }
                }
            }
            CopyBufCoord2ScreenCoord();
        } else {
            spdlog::debug("Building low definition buffer at {}%", _lowDefFactor);

            int xoffset = PixelsPerStrand / 2;
            int yoffset = NumStrands / 2;

            for (int y = 0; y < NumStrands; y++) {
                stringnum = y / _strandsPerString;
                segmentnum = y % _strandsPerString;
                for (int x = 0; x < PixelsPerStrand; x++) {
                    idx = stringnum * PixelsPerString + segmentnum * PixelsPerStrand + x;
                    Nodes[idx]->ActChan = stringStartChan[stringnum] + segmentnum * PixelsPerStrand * chanPerNode + x * chanPerNode;

                    Nodes[idx]->Coords[0].bufY = isBotToTop ? y : NumStrands - y - 1;
                    Nodes[idx]->StringNum = stringnum;

                    if (HasAlternateNodes()) {
                        if (IsLtoR) {
                            if (x + 1 <= (PixelsPerStrand + 1) / 2) {
                                Nodes[idx]->Coords[0].bufX = x * 2;
                            } else {
                                Nodes[idx]->Coords[0].bufX = ((PixelsPerStrand - (x + 1)) * 2 + 1);
                            }
                        } else {
                            if (x + 1 <= (PixelsPerStrand + 1) / 2) {
                                Nodes[idx]->Coords[0].bufX = (PixelsPerStrand - 1) - (x * 2);
                            } else {
                                Nodes[idx]->Coords[0].bufX = (PixelsPerStrand - 1) - ((PixelsPerStrand - (x + 1)) * 2 + 1);
                            }
                        }
                    } else {
                        if (IsNoZigZag())
                        {
                            Nodes[idx]->Coords[0].bufX = IsLtoR != true ? PixelsPerStrand - x - 1 : x;
                        } else {
                            Nodes[idx]->Coords[0].bufX = IsLtoR != (segmentnum % 2 == 0) ? PixelsPerStrand - x - 1 : x;
                        }
                    }
                    // before we adjust the buffer capture the screen coordinates
                    for (size_t c = 0; c < GetCoordCount(idx); c++) {
                        Nodes[idx]->Coords[c].screenX = Nodes[idx]->Coords[0].bufX - xoffset;
                        Nodes[idx]->Coords[c].screenY = Nodes[idx]->Coords[0].bufY - yoffset;
                    }
                    // now we need to adjust the buffer coords
                    Nodes[idx]->Coords[0].bufX = ApplyLowDefinition(Nodes[idx]->Coords[0].bufX);
                    Nodes[idx]->Coords[0].bufY = ApplyLowDefinition(Nodes[idx]->Coords[0].bufY);
                }
            }
        }
    }
}

