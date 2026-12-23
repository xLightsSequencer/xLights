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

#include "MultiPointModel.h"
#include "xLightsVersion.h"
#include "../XmlSerializer/XmlNodeKeys.h"

MultiPointModel::MultiPointModel(const ModelManager &manager) : ModelWithScreenLocation(manager)
{
    DisplayAs = DisplayAsType::MultiPoint;
    // MultiPointModel: parm values not used directly
}

MultiPointModel::~MultiPointModel()
{
}

bool MultiPointModel::IsNodeFirst(int n) const
{
    return (GetIsLtoR() && n == 0) || (!GetIsLtoR() && n == (int)Nodes.size() - 1);
}

int MultiPointModel::MapToNodeIndex(int strand, int node) const {
    return strand * screenLocation.num_points + node;
}

void MultiPointModel::InitModel()
{
    InitLine();

    // calculate min/max for the model
    float minX = 100000.0f;
    float minY = 100000.0f;
    float minZ = 100000.0f;
    float maxX = 0.0f;
    float maxY = 0.0f;
    float maxZ = 0.0f;

    std::vector<PolyPointScreenLocation::xlPolyPoint> pPos(screenLocation.num_points);

    for (int i = 0; i < screenLocation.num_points; ++i) {
        if (screenLocation.mPos[i].x < minX) minX = screenLocation.mPos[i].x;
        if (screenLocation.mPos[i].y < minY) minY = screenLocation.mPos[i].y;
        if (screenLocation.mPos[i].z < minZ) minZ = screenLocation.mPos[i].z;
        if (screenLocation.mPos[i].x > maxX) maxX = screenLocation.mPos[i].x;
        if (screenLocation.mPos[i].y > maxY) maxY = screenLocation.mPos[i].y;
        if (screenLocation.mPos[i].z > maxZ) maxZ = screenLocation.mPos[i].z;
    }
    float deltax = maxX - minX;
    float deltay = maxY - minY;
    float deltaz = maxZ - minZ;

    // normalize all the point data
    for (int i = 0; i < screenLocation.num_points; ++i) {
        if (deltax == 0.0f) {
            pPos[i].x = 0.0f;
        } else {
            pPos[i].x = (screenLocation.mPos[i].x - minX) / deltax;
        }
        if (deltay == 0.0f) {
            pPos[i].y = 0.0f;
        } else {
            pPos[i].y = (screenLocation.mPos[i].y - minY) / deltay;
        }
        if (deltaz == 0.0f) {
            pPos[i].z = 0.0f;
        } else {
            pPos[i].z = (screenLocation.mPos[i].z - minZ) / deltaz;
        }
    }

    screenLocation.SetRenderSize(1.0, 1.0);

    double model_height = deltay;
    if (model_height < GetModelScreenLocation().GetRenderHt()) {
        model_height = GetModelScreenLocation().GetRenderHt();
    }

    // place the nodes/coords along each line segment
    int i = 0;
    if ( Nodes.size() > 0 && (BufferWi > 1 || Nodes.front()->Coords.size() > 1))
    {
        for (auto& n : Nodes)
        {
            for (auto& c : n->Coords)
            {
                c.screenX = pPos[i].x;
                c.screenY = pPos[i].y;
                c.screenZ = pPos[i].z;
            }
            i++;
        }
    }
    else if (Nodes.size() > 0)
    {
        // 1 node 1 light
        Nodes.front()->Coords.front().screenY = 0.0;
        Nodes.front()->Coords.front().screenX = 0.5;
    }
}

void MultiPointModel::InitLine() {
    int numStrings = 1;
    int numLights = numStrings * screenLocation.num_points;
    Nodes.clear();
    SetNodeCount(numStrings,screenLocation.num_points,rgbOrder);
    SetBufferSize(1,SingleNode?numStrings:numLights);
    int LastStringNum=-1;
    int chan = 0;
    int ChanIncr = GetNodeChannelCount(StringType);
    size_t NodeCount=GetNodeCount();
    if (!IsLtoR) {
        ChanIncr = -ChanIncr;
    }

    // Every point is on string 0, so with individual start channels the string comes from the start nodes
    std::vector<int> stringStartNodes;
    std::vector<int> stringFirstNodes;
    std::vector<int> stringNodeCounts;
    if (HasIndividualStartChannels() && _strings > 1 && !SingleNode && !IsSavedBeforeIndivStringsPlaced() && (int)stringStartChan.size() >= _strings) {
        stringStartNodes = GetStringStartNodes();
        for (int i = 0; i < (int)stringStartNodes.size(); i++) {
            stringFirstNodes.push_back(StringFirstNode(stringStartNodes, i));
            stringNodeCounts.push_back(StringNodeCount(stringStartNodes, i, (int)NodeCount));
        }
    }

    int idx = 0;
    for(size_t n=0; n<NodeCount; n++) {
        if (!stringStartNodes.empty()) {
            int nodeNum = (int)n + 1;
            int str = StringOwningNode(stringStartNodes, nodeNum);
            int offset = IsLtoR ? nodeNum - stringFirstNodes[str] : stringFirstNodes[str] + stringNodeCounts[str] - 1 - nodeNum;
            chan = stringStartChan[str] + offset * GetNodeChannelCount(StringType);
            LastStringNum = Nodes[n]->StringNum;
        }
        if ((int)Nodes[n]->StringNum != LastStringNum) {
            LastStringNum=Nodes[n]->StringNum;
            chan=stringStartChan[LastStringNum];
            int offset = PackedStringOffset(LastStringNum);
            if (offset > 0) {
                // back from where SetStringStartChannels put the string to the model's first channel
                chan -= offset * GetNodeChannelCount(StringType);
            }
            if (!IsLtoR) {
                // Every point is on string 0, so the first point takes the model's highest channel
                chan += ((int)NodeCount - 1) * GetNodeChannelCount(StringType);
            }
        }
        Nodes[n]->ActChan=chan;
        chan+=ChanIncr;
        Nodes[n]->Coords.resize(SingleNode?screenLocation.num_points:GetLightsPerNode());
        size_t CoordCount=GetCoordCount(n);
        for(size_t c=0; c < CoordCount; c++) {
            Nodes[n]->Coords[c].bufX=idx;
            Nodes[n]->Coords[c].bufY=0;
        }
        idx++;
    }
}

// Without individual start channels, the nodes from the model start channel to where string x begins, or -1 when
// the strings aren't split that way. Right to left the first point takes the highest channel, so a string's lowest
// channel holds its last point.
int MultiPointModel::PackedStringOffset(int x) const
{
    if (_hasIndivChans || SingleNode || _strings <= 1) {
        return -1;
    }
    int points = screenLocation.num_points;
    std::vector<int> startNodes = GetStringStartNodes();
    int first = StringFirstNode(startNodes, x);
    return IsLtoR ? first - 1 : points - (first + StringNodeCount(startNodes, x, points) - 1);
}

// Every point is on string 0, so without individual start channels the strings' start channels only say where
// each string begins (controller upload, visualiser): at its start node, or the even split, as NodesPerString(int)
// counts them. The base class would put a string with neither one node after the previous. The points are counted
// on from where the base class put String1, as they always were.
void MultiPointModel::SetStringStartChannels(int NumberOfStrings, int StartChannel, int ChannelsPerString)
{
    Model::SetStringStartChannels(NumberOfStrings, StartChannel, ChannelsPerString);
    if (stringStartChan.empty() || PackedStringOffset(0) < 0) {
        return;
    }
    int first = stringStartChan[0];
    int cpn = GetNodeChannelCount(StringType);
    for (int i = 0; i < (int)stringStartChan.size() && i < _strings; ++i) {
        stringStartChan[i] = first + PackedStringOffset(i) * cpn;
    }
}

int MultiPointModel::ComputeStringStartNode(int x) const
{
    if (x <= 0) {
        return 1;
    }
    float nodesPerString = (float)screenLocation.num_points / (float)std::max(_strings, 1);
    return (int)(x * nodesPerString + 1);
}

// One-based first node of each string: its start node, or the even split
std::vector<int> MultiPointModel::GetStringStartNodes() const
{
    int strings = std::max(_strings, 1);
    std::vector<int> starts;
    for (int i = 0; i < strings; i++) {
        int node = (_hasIndivNodes && i < (int)_indivStartNodes.size()) ? _indivStartNodes[i] : 0;
        starts.push_back(node > 0 ? node : ComputeStringStartNode(i));
    }
    return starts;
}

// Every point was counted on from String1's start channel. Right to left, 2026.23 (#7635) counts down from the
// model's highest channel: the first point on String1's start plus all but one point, the last on String1's start
// (2026.22 started lower and ran below the start channel, over the previous model; 2026.23 already moved those).
bool MultiPointModel::GetPackedStringStarts(std::vector<int32_t>& starts, int& fromString) const
{
    if (_strings <= 1 || SingleNode || stringStartChan.empty()) {
        return false;
    }
    int points = screenLocation.num_points;
    int cpn = GetNodeChannelCount(StringType);
    std::vector<int> startNodes = GetStringStartNodes();
    starts.clear();
    for (int i = 0; i < _strings; ++i) {
        int count = StringNodeCount(startNodes, i, points);
        int first = StringFirstNode(startNodes, i);
        // right to left a string's lowest channel holds its last point
        int offset = IsLtoR ? first - 1 : points - (first + count - 1);
        starts.push_back(count == 0 ? -1 : stringStartChan[0] + offset * cpn);
    }
    fromString = 0;
    return true;
}

int MultiPointModel::PlacedStringLength(int x) const
{
    if (_strings <= 1 || SingleNode) {
        return -1;
    }
    return StringNodeCount(GetStringStartNodes(), x, screenLocation.num_points);
}

int MultiPointModel::NodesPerString(int string) const
{
    int nodes = PlacedStringLength(string);
    if (nodes < 0) {
        return Model::NodesPerString(string);
    }
    int ts = GetSmartTs();
    return (ts <= 1) ? nodes : nodes * ts;
}

uint32_t MultiPointModel::GetNodeNumber(size_t nodenum) const
{
    if (nodenum >= Nodes.size()) {
        return 0;
    }
    return IsLtoR ? (uint32_t)nodenum + 1 : (uint32_t)(Nodes.size() - nodenum);
}

int MultiPointModel::GetNodePhysicalStringIndex(size_t nodenum) const
{
    if (nodenum >= Nodes.size()) {
        return -1;
    }
    if (_strings <= 1 || SingleNode) {
        return 0;
    }
    return StringOwningNode(GetStringStartNodes(), (int)nodenum + 1);
}

int MultiPointModel::GetNumPhysicalStrings() const
{
    int ts = GetSmartTs();
    if (ts <= 1) {
        return _strings;
    } else {
        int strings = _strings / ts;
        if (strings == 0)
            strings = 1;
        return strings;
    }
}

void MultiPointModel::DeleteHandle(int handle_) {
    // handle is offset by 1 due to the center handle at 0
    int handle = handle_ - 1;
    GetModelScreenLocation().DeleteHandle(handle);
}

// Call this before exporting the points
void MultiPointModel::NormalizePointData()
{

}

//TODO:  Do we need this code to Normalize...was used for an export
/*std::string MultiPointModel::GetPointDataAsString() const
{
    // First normalize all the data
    float minX = 100000.0f;
    float minY = 100000.0f;
    float minZ = 100000.0f;
    float maxX = 0.0f;
    float maxY = 0.0f;
    float maxZ = 0.0f;

    for (int i = 0; i < screenLocation.num_points; ++i) {
        if (screenLocation.mPos[i].x < minX)
            minX = screenLocation.mPos[i].x;
        if (screenLocation.mPos[i].y < minY)
            minY = screenLocation.mPos[i].y;
        if (screenLocation.mPos[i].z < minZ)
            minZ = screenLocation.mPos[i].z;
        if (screenLocation.mPos[i].x > maxX)
            maxX = screenLocation.mPos[i].x;
        if (screenLocation.mPos[i].y > maxY)
            maxY = screenLocation.mPos[i].y;
        if (screenLocation.mPos[i].z > maxZ)
            maxZ = screenLocation.mPos[i].z;
    }
    float deltax = maxX - minX;
    float deltay = maxY - minY;
    float deltaz = maxZ - minZ;

    // normalize all the point data
    std::vector<xlMultiPoint> pPos;
    pPos.resize(screenLocation.num_points);
    for (int i = 0; i < screenLocation.num_points; ++i) {
        if (deltax == 0.0f) {
            pPos[i].x = 0.0f;
        } else {
            pPos[i].x = (screenLocation.mPos[i].x - minX) / deltax;
        }
        if (deltay == 0.0f) {
            pPos[i].y = 0.0f;
        } else {
            pPos[i].y = (screenLocation.mPos[i].y - minY) / deltay;
        }
        if (deltaz == 0.0f) {
            pPos[i].z = 0.0f;
        } else {
            pPos[i].z = (screenLocation.mPos[i].z - minZ) / deltaz;
        }
    }

    std::string point_data = "";
    for (int i = 0; i < screenLocation.num_points; ++i) {
        point_data += fmt::format("{:f},", screenLocation.mPos[i].x);
        point_data += fmt::format("{:f},", screenLocation.mPos[i].y);
        point_data += fmt::format("{:f}", screenLocation.mPos[i].z);
        if (i != screenLocation.num_points - 1) {
            point_data += ",";
        }
    }
    return point_data;
}*/

bool MultiPointModel::ApplyStringLayout(int strings, const std::vector<int>& startNodes)
{
    _strings = strings;
    _hasIndivNodes = strings > 1 && (int)startNodes.size() == strings;
    if (_hasIndivNodes) {
        _indivStartNodes = startNodes;
    }
    return true;
}
