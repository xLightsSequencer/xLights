/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include <algorithm>
#include <bit>
#include <glm/glm.hpp>
#include <glm/gtx/matrix_transform_2d.hpp>
#include <glm/gtx/rotate_vector.hpp>
#include <glm/mat3x3.hpp>

#include "PolyLineModel.h"
#include "ModelScreenLocation.h"
#include "Shapes.h"
#include "../utils/VectorMath.h"
#include "xLightsVersion.h"
#include "UtilFunctions.h"
#include "../graphics/IModelPreview.h"
#include "../XmlSerializer/XmlNodeKeys.h"

#include <log.h>

PolyLineModel::PolyLineModel(const ModelManager &manager) : ModelWithScreenLocation(manager) {
    DisplayAs = DisplayAsType::PolyLine;
    // PolyLineModel: parameters derived from segments and drop sizes
    stringStartChan.resize(_strings);
    _polyCorner.resize(2);
    _polyLineSizes.resize(1);
    _polyLineSegDropSizes.resize(1);
    _polyLeadOffset.resize(1);
    _polyTrailOffset.resize(1);
    // Parse the default drop pattern so _dropSizes and _maxH are valid before
    // InitModel() runs. Without this, _maxH stays 0 and SetBufferSize(0,...) means nothing renders.
    ParseDropSizes();
}

PolyLineModel::~PolyLineModel()
{
}

std::vector<std::string> PolyLineModel::POLYLINE_BUFFER_STYLES;

const std::vector<std::string> &PolyLineModel::GetBufferStyles() const {

    struct Initializer {
        Initializer() {
            POLYLINE_BUFFER_STYLES = Model::DEFAULT_BUFFER_STYLES;
            POLYLINE_BUFFER_STYLES.push_back("Line Segments");
        }
    };
    static Initializer ListInitializationGuard;
    return POLYLINE_BUFFER_STYLES;
}

bool PolyLineModel::IsNodeFirst(int n) const
{
    return (GetIsLtoR() && n == 0) || (!GetIsLtoR() && n == (int)Nodes.size() - 1);
}

void PolyLineModel::InitRenderBufferNodes(const std::string& tp, const std::string& camera,
    const std::string& transform,
    std::vector<NodeBaseClassPtr>& newNodes, int& BufferWi, int& BufferHi, int stagger, bool deep) const
{
    std::string type = tp.starts_with("Per Model ") ? tp.substr(10) : tp;

    if (type == "Line Segments") {
        BufferHi = _numSegments;
        BufferWi = 0;
        for (int x = 0; x < _numSegments; x++) {
            int w = _polyLineSizes[x];
            if (w > BufferWi) {
                BufferWi = w;
            }
        }
        for (const auto& it : Nodes) {
            newNodes.push_back(NodeBaseClassPtr(it.get()->clone()));
        }

        // Segment sizes count lights when the lights are auto distributed, but whole
        // drops (drop size x lights per node) when the sizes are typed in or a drop
        // pattern is set. A node holds several lights on a single colour string or with
        // more than one light per node, so walk the lights through each node's coords
        // instead of taking one node per light.
        size_t node = 0;
        size_t c = 0;
        // Steps to the next light; false once every light has a cell.
        auto nextLight = [&]() {
            while (node < newNodes.size() && c >= newNodes[node]->Coords.size()) {
                node++;
                c = 0;
            }
            return node < newNodes.size();
        };
        float lastX = 0;
        float lastY = 0;
        [&]() {
            size_t drop_index = 0;
            for (int m = 0; m < _numSegments; m++) {
                float scale = (float)BufferWi / (float)_polyLineSizes[m];
                for (int seg_idx = 0; seg_idx < _polyLineSizes[m]; seg_idx++) {
                    size_t lights = std::abs(_dropSizes[drop_index]);
                    drop_index = (drop_index + 1) % _dropSizes.size();
                    if (!SingleNode) {
                        lights = (_autoDistributeLights && _maxH <= 1) ? 1 : lights * _lightsPerNode;
                    }
                    lastX = seg_idx * scale + scale / 2.0;
                    lastY = m;
                    for (size_t l = 0; l < lights; l++) {
                        if (!nextLight()) {
                            return;
                        }
                        newNodes[node]->Coords[c].bufX = lastX;
                        newNodes[node]->Coords[c].bufY = lastY;
                        c++;
                    }
                }
            }
        }();
        // The segment sizes held fewer lights than the nodes do. The rest still carry
        // the default buffer's positions, which can lie outside this buffer, so put
        // them in the last cell.
        while (nextLight()) {
            newNodes[node]->Coords[c].bufX = lastX;
            newNodes[node]->Coords[c].bufY = lastY;
            c++;
        }
        ApplyTransform(transform, newNodes, BufferWi, BufferHi);
    }
    else {
        Model::InitRenderBufferNodes(type, camera, transform, newNodes, BufferWi, BufferHi, stagger);
    }
}

int PolyLineModel::GetPolyLineSize(int polyLineLayer) const {
    if (polyLineLayer >= (int)_polyLineSizes.size()) return 0;
    if (_polyLineSegDropSizes[polyLineLayer]) {
        return _polyLineSegDropSizes[polyLineLayer];
    }
    return _polyLineSizes[polyLineLayer];
}

int PolyLineModel::GetStrandLength(int strand) const {
    return SingleNode ? 1 : GetPolyLineSize(strand);
}

int PolyLineModel::MapToNodeIndex(int strand, int node) const {
    int idx = 0;
    for (int x = 0; x < strand; x++) {
        idx += GetPolyLineSize(x);
    }
    idx += node;
    return idx;
}

int PolyLineModel::GetNumStrands() const {
    return SingleNode ? 1 : _polyLineSizes.size();
}

void PolyLineModel::SetStringStartChannels(int NumberOfStrings, int StartChannel, int ChannelsPerString) {
    if (_strings == 1) {
        Model::SetStringStartChannels(NumberOfStrings, StartChannel, ChannelsPerString);
    } else {
        // ChannelsPerString is already per string: NodesPerString() divides by _strings
        Model::SetStringStartChannels(_strings, StartChannel, ChannelsPerString);
    }
}

int PolyLineModel::PlacedStringLength(int x) const
{
    if (_strings <= 1 || !_hasIndivNodes || x < 0 || x + 1 >= (int)_indivStartNodes.size()) {
        return -1;
    }
    // the first string starts at the model start channel, so it runs from node 1
    int first = (x == 0) ? 1 : std::max(_indivStartNodes[x], 1);
    int next = _indivStartNodes[x + 1];
    return next > first ? next - first : -1;
}

void PolyLineModel::SetSegmentSize(int idx, int val)
{
    if (idx < 0 || idx >= (int)_polyLineSizes.size()) return;
    _polyLineSizes[idx] = val;
    _autoDistributeLights = false; // evenly spread lights would overwrite the size
    IncrementChangeCount();
    AddASAPWork(OutputModelManager::WORK_RGBEFFECTS_CHANGE |
                OutputModelManager::WORK_RELOAD_PROPERTYGRID, "PolyLineModel::SetSegmentSize");
}

void PolyLineModel::AddHandle() {
    _polyLineSizes.push_back(50);
    _polyLeadOffset.push_back(0.5);
    _polyTrailOffset.push_back(0.5);
    _polyCorner.push_back("Neither");
    _polyLineSegDropSizes.push_back(1);
    _autoDistributeLights = true;
}

void PolyLineModel::InsertHandle(int after_handle, float zoom, int scale) {
    if( (int)_polyLineSizes.size() > after_handle ) {
        int segment1_size = _polyLineSizes[after_handle] / 2;
        int segment2_size = _polyLineSizes[after_handle] - segment1_size;
        _polyLineSizes[after_handle] = segment1_size;
        _polyLineSizes.insert(_polyLineSizes.begin() + after_handle + 1, segment2_size);
        _polyLeadOffset.insert(_polyLeadOffset.begin() + after_handle + 1, 0.5);
        _polyTrailOffset.insert(_polyTrailOffset.begin() + after_handle + 1, 0.5);
        _polyCorner.insert(_polyCorner.begin() + after_handle + 1, "Neither");
        _polyLineSegDropSizes.insert(_polyLineSegDropSizes.begin() + after_handle + 1, 1);
    }
    GetModelScreenLocation().InsertHandle(after_handle, zoom, scale);
}

void PolyLineModel::DeleteHandle(int handle_) {
    // handle is offset by 1 due to the center handle at 0
    int handle = handle_ - 1;
    if( (int)_polyLineSizes.size() > handle ) {
        _polyLineSizes.erase(_polyLineSizes.begin() + handle);
        _polyLeadOffset.erase(_polyLeadOffset.begin() + handle);
        _polyTrailOffset.erase(_polyTrailOffset.begin() + handle);
        _polyCorner.erase(_polyCorner.begin() + handle);
        _polyLineSegDropSizes.erase(_polyLineSegDropSizes.begin() + handle);
    }
    GetModelScreenLocation().DeleteHandle(handle);
    InitModel();
}

void PolyLineModel::SwapStartEnd() {
    if (GetModelScreenLocation().IsLocked() || IsFromBase()) return;
    screenLocation.SwapStartEnd();

    std::reverse(_polyLineSizes.begin(), _polyLineSizes.end());
    std::reverse(_polyLineSegDropSizes.begin(), _polyLineSegDropSizes.end());

    // After reversing, what was the trailing edge of segment i becomes the
    // leading edge of the corresponding reversed segment, and vice versa.
    int n = (int)_polyLineSizes.size();
    std::vector<float> newLead(n), newTrail(n);
    for (int i = 0; i < n; ++i) {
        int j = n - 1 - i;
        newLead[j] = _polyTrailOffset[i];
        newTrail[j] = _polyLeadOffset[i];
    }
    _polyLeadOffset = newLead;
    _polyTrailOffset = newTrail;

    std::reverse(_polyCorner.begin(), _polyCorner.end());
    for (auto& corner : _polyCorner) {
        if (corner == "Leading Segment")
            corner = "Trailing Segment";
        else if (corner == "Trailing Segment")
            corner = "Leading Segment";
    }

    Nodes.clear();
    InitModel();
    IncrementChangeCount();
}

void PolyLineModel::SetNumStrings(int strings)
{
    _strings = std::max(1, strings);
}

uint64_t PolyLineModel::HashUnsavedInputs() const
{
    // The offsets are never saved, and the sizes only when the lights aren't spread automatically.
    uint64_t h = _autoDistributeLights;
    for (int size : _polyLineSizes) {
        h = HashMix(h, size);
    }
    for (const auto* offsets : { &_polyLeadOffset, &_polyTrailOffset }) {
        for (float offset : *offsets) {
            h = HashMix(h, std::bit_cast<uint32_t>(offset));
        }
    }
    return h;
}

void PolyLineModel::InitModel()
{
    // establish light and segment counts
    int numLights = 0;

    _numSegments = screenLocation.num_points - 1;
    _numDropPoints = 0;

    if (_numSegments < 1) {
        Nodes.clear();
        return;
    }

    // Ensure per-segment vectors match the current segment count exactly.
    // During polyline creation, screenLocation may have more points than
    // the per-segment vectors which are grown via AddHandle(); deleting a
    // handle during placement shrinks num_points without shrinking these
    // vectors. A stale-large _polyLineSizes lets DistributeLightsEvenly
    // advance 'segment' past pPos's bounds (sized num_points), dereferencing
    // a wild per-segment matrix and crashing in glm::operator*.
    if (_numSegments >= 0 && (int)_polyLineSizes.size() != _numSegments) {
        _polyLineSizes.resize(_numSegments, 50);
        _polyLineSegDropSizes.resize(_numSegments, 1);
        _polyLeadOffset.resize(_numSegments, 0.5);
        _polyTrailOffset.resize(_numSegments, 0.5);
    }
    if (_numSegments >= 0 && (int)_polyCorner.size() != _numSegments + 1) {
        _polyCorner.resize(_numSegments + 1, "Neither");
    }

    // Detect and fix any size that changed from handle being added or deleted
    if (_dropSizes.size() == 0) {
        _dropSizes.push_back(1);
    }

    // setup number of lights per line segment
    unsigned int drop_index = 0;
    if (!_autoDistributeLights) {
        for (int x = 0; x < _numSegments; x++) {
            unsigned int drop_lights_this_segment = 0;
            for (int z = 0; z < _polyLineSizes[x]; z++) {
                drop_lights_this_segment += std::abs(_dropSizes[drop_index++]);
                drop_index %= _dropSizes.size();
            }
            numLights += drop_lights_this_segment;
            _numDropPoints += _polyLineSizes[x];
            _polyLineSegDropSizes[x] = drop_lights_this_segment;
        }
    }
    else {
        int lights = _totalLightCount;
        while (lights > 0) {
            unsigned int lights_this_drop = std::abs(_dropSizes[drop_index++]);
            numLights += lights_this_drop;
            drop_index %= _dropSizes.size();
            _numDropPoints++;
            lights -= lights_this_drop;
        }
    }
    _totalLightCount = numLights;

    // reset node information
    Nodes.clear();
    SetNodeCount(1, numLights, rgbOrder);

    if (!SingleNode) {
        if (_lightsPerNode > 1) {
            for (size_t x = 0; x < Nodes.size(); x++) {
                Nodes[x]->Coords.resize(_lightsPerNode);
            }
        }
    }

    // Copy point data from screenLocation....maybe this can be cleaned up later but I was having trouble since we delete the curves and matrix inside here
    std::vector<xlPolyPoint> pPos(screenLocation.num_points);
    for (int i = 0; i < screenLocation.num_points; ++i) {
        pPos[i].x = screenLocation.mPos[i].x;
        pPos[i].y = screenLocation.mPos[i].y;
        pPos[i].z = screenLocation.mPos[i].z;
        pPos[i].has_curve = screenLocation.mPos[i].has_curve;
        pPos[i].curve = nullptr;
    }
    glm::vec3 def_scaling(100.0f, 100.0f, 100.0f);
    glm::vec3 def_pos(0.0f, 0.0f, 0.0f);
    for (int i = 0; i < screenLocation.num_points - 1; ++i) {
        if (pPos[i].has_curve) {
            pPos[i].curve = new BezierCurveCubic3D();
            pPos[i].curve->set_p0(pPos[i].x, pPos[i].y, pPos[i].z);
            pPos[i].curve->set_p1(pPos[i + 1].x, pPos[i + 1].y, pPos[i + 1].z);
            pPos[i].curve->set_cp0(screenLocation.mPos[i].curve->get_cp0x(),screenLocation.mPos[i].curve->get_cp0y(),screenLocation.mPos[i].curve->get_cp0z());
            pPos[i].curve->set_cp1(screenLocation.mPos[i].curve->get_cp1x(),screenLocation.mPos[i].curve->get_cp1y(),screenLocation.mPos[i].curve->get_cp1z());
            pPos[i].curve->SetPositioning(def_scaling, def_pos);
            pPos[i].curve->UpdatePoints();
            pPos[i].curve->UpdateMatrices();
        }
    }

    // calculate segment lengths if we need to auto-distribute lights
    _totalLength = 0.0f;
    if (_autoDistributeLights) {
        for (int i = 0; i < screenLocation.num_points - 1; ++i) {
            if (pPos[i].has_curve) {
                _totalLength += pPos[i].curve->GetLength();
            }
            else {
                float length = std::sqrt((pPos[i + 1].z - pPos[i].z) * (pPos[i + 1].z - pPos[i].z) +
                                         (pPos[i + 1].y - pPos[i].y) * (pPos[i + 1].y - pPos[i].y) +
                                         (pPos[i + 1].x - pPos[i].x) * (pPos[i + 1].x - pPos[i].x));
                pPos[i].length = length;
                _totalLength += length;
            }
        }
    }

    // calculate min/max for the model
    float minX = 100000.0f;
    float minY = 100000.0f;
    float minZ = 100000.0f;
    float maxX = 0.0f;
    float maxY = 0.0f;
    float maxZ = 0.0f;

    for (int i = 0; i < screenLocation.num_points; ++i) {
        if (pPos[i].x < minX) minX = pPos[i].x;
        if (pPos[i].y < minY) minY = pPos[i].y;
        if (pPos[i].z < minZ) minZ = pPos[i].z;
        if (pPos[i].x > maxX) maxX = pPos[i].x;
        if (pPos[i].y > maxY) maxY = pPos[i].y;
        if (pPos[i].z > maxZ) maxZ = pPos[i].z;
        if (pPos[i].has_curve) {
            pPos[i].curve->check_min_max(minX, maxX, minY, maxY, minZ, maxZ);
        }
    }
    float deltax = maxX - minX;
    float deltay = maxY - minY;
    float deltaz = maxZ - minZ;

    // A line that is nearly level is drawn level. The points are in the model's
    // own units and the layout multiplies them by the scale, so small point
    // values with a large scale can be a tall model: one that is a layout unit
    // or more in height is not level. With drops the model is drawn as tall as
    // its longest drop whatever the scale, so there the point values decide.
    const float layoutHeight = std::abs(deltay * screenLocation.GetScaleMatrix().y);
    const bool nearlyLevel = std::abs(deltay) < 0.1f && (_maxH > 1 || layoutHeight < 1.0f);

    // normalize all points from 0.0 to 1.0 and create
    // a matrix for each line segment
    for (int i = 0; i < screenLocation.num_points - 1; ++i) {
        float x1p, y1p, z1p, x2p, y2p, z2p;
        if (deltax == 0.0f) {
            x1p = 0.0f;
            x2p = 0.0f;
        }
        else {
            x1p = (pPos[i].x - minX) / deltax;
            x2p = (pPos[i + 1].x - minX) / deltax;
        }
        if (nearlyLevel) {
            y1p = 0.0f;
            y2p = 0.0f;
        } else {
            y1p = (pPos[i].y - minY) / deltay;
            y2p = (pPos[i + 1].y - minY) / deltay;
        }
        if (deltaz == 0.0f) {
            z1p = 0.0f;
            z2p = 0.0f;
        }
        else {
            z1p = (pPos[i].z - minZ) / deltaz;
            z2p = (pPos[i + 1].z - minZ) / deltaz;
        }

        // where the model is just a line and has no curve then we want to draw it closer to its orientation ... the problem is without this
        // any line not perfectly flat is drawn at 45 degrees
        float scaley = 1.0f;
        float scalez = 1.0f;
        if (screenLocation.num_points == 2 && !pPos[i].has_curve) {
            scaley = 0.0f;
            scalez = 0.0f;
        }

        glm::vec3 pt1(x1p, y1p, z1p);
        glm::vec3 pt2(x2p, y2p, z2p);
        glm::vec3 a = pt2 - pt1;
        float scale = glm::length(a);
        glm::mat4 rotationMatrix = scale > 0.0f ? VectorMath::rotationMatrixFromXAxisToVector(a) : glm::mat4(1.0f);
        glm::mat4 scalingMatrix = glm::scale(glm::mat4(1.0f), glm::vec3(scale, scaley, scalez));
        glm::mat4 translateMatrix = glm::translate(glm::mat4(1.0f), glm::vec3(x1p, y1p, z1p));
        glm::mat4 mat = translateMatrix * rotationMatrix * scalingMatrix;

        if (pPos[i].matrix != nullptr) {
            delete pPos[i].matrix;
        }
        pPos[i].matrix = new glm::mat4(mat);

        // update any curves
        if (pPos[i].has_curve) {
            pPos[i].curve->CreateNormalizedMatrix(minX, maxX, minY, maxY, minZ, maxZ);
        }
    }

    // define the buffer positions
    int chan = 0;
    int LastStringNum = -1;
    int ChanIncr = GetNodeChannelCount(StringType);
    int lights = numLights * (SingleNode ? 1 : _lightsPerNode);
    int y = 0;
    drop_index = 0;
    int width = 0;
    int curNode = 0;
    int curCoord = 0;
    bool up = _dropSizes[drop_index] < 0;
    int nodesInDrop = std::abs(_dropSizes[drop_index]);
    int nodesInDropLast = nodesInDrop;

    // For multi-string models, pre-compute sorted string start node indices (0-based).
    // SetNodeCount(1, ...) gives all nodes StringNum=0, so we track string
    // membership by node index instead, matching how CustomModel and
    // MultiPointModel handle individual start channels/nodes.
    std::vector<std::pair<int, int>> stringStartNodes; // (startNode0based, stringIndex)
    int sortedIdx = 0;
    int nextStringStartNode = numLights; // default: no string transition
    if (_strings > 1) {
        stringStartNodes.resize(_strings);
        for (int i = 0; i < _strings; i++) {
            int startNode1based;
            if (_hasIndivNodes && i < (int)_indivStartNodes.size()) {
                startNode1based = _indivStartNodes[i];
            } else {
                startNode1based = ComputeStringStartNode(i);
            }
            stringStartNodes[i] = { startNode1based - 1, i }; // convert to 0-based
        }
        std::sort(stringStartNodes.begin(), stringStartNodes.end());
        sortedIdx = 1;
        nextStringStartNode = (stringStartNodes.size() > 1) ? stringStartNodes[1].first : numLights;
    }

    while (lights) {
        if (curCoord >= (int)Nodes[curNode]->Coords.size()) {
            curNode++;
            curCoord = 0;
            if (!SingleNode) {
                chan += ChanIncr;
            }
        }
        while (y >= std::abs(_dropSizes[drop_index])) {
            width++;
            y = 0;
            drop_index++;
            if (drop_index >= _dropSizes.size()) {
                drop_index = 0;
            }
            nodesInDrop = std::abs(_dropSizes[drop_index]);
            if (!IsLtoR && !SingleNode && curCoord == 0) {
                chan -= ((nodesInDropLast + nodesInDrop) * GetNodeChannelCount(StringType));
            }
            nodesInDropLast = nodesInDrop;
            up = _dropSizes[drop_index] < 0;
        }
        if (_strings > 1 && curNode >= nextStringStartNode) {
            // Crossed into the next string - reset channel to that string's start
            int curString = stringStartNodes[sortedIdx].second;
            chan = stringStartChan[curString];
            if (!IsLtoR && !SingleNode && curCoord == 0) {
                chan += (NodesPerString(curString) - nodesInDrop) * GetNodeChannelCount(StringType);
            }
            sortedIdx++;
            nextStringStartNode = (sortedIdx < (int)_strings) ? stringStartNodes[sortedIdx].first : numLights;
        } else if ((int)Nodes[curNode]->StringNum != LastStringNum) {
            LastStringNum = Nodes[curNode]->StringNum;
            if (_strings > 1 && !stringStartNodes.empty()) {
                // First node: use the first sorted string's start channel
                int curString = stringStartNodes[0].second;
                chan = stringStartChan[curString];
            } else {
                chan = stringStartChan[LastStringNum];
            }
            if (!IsLtoR && !SingleNode && curCoord == 0) {
                int sn = (_strings > 1 && !stringStartNodes.empty()) ? stringStartNodes[0].second : LastStringNum;
                chan += (NodesPerString(sn) - nodesInDrop) * GetNodeChannelCount(StringType);
            }
        }
        Nodes[curNode]->ActChan = chan;
        Nodes[curNode]->Coords[curCoord].bufX = SingleNode ? 0 : width;
        if (HasAlternateNodes()) {
            if (y + 1 <= (nodesInDrop + 1) / 2) {
                if (up) {
                    Nodes[curNode]->Coords[curCoord].bufY = 2 * y;
                    Nodes[curNode]->Coords[curCoord].screenY = -1 * (_maxH - 1) + (2 * y);
                }
                else {
                    Nodes[curNode]->Coords[curCoord].bufY = _maxH - 1 - (2 * y);
                    Nodes[curNode]->Coords[curCoord].screenY = _maxH - 1 - (2 * y);
                }
            }
            else {
                if (up) {
                    Nodes[curNode]->Coords[curCoord].bufY = (nodesInDrop - (y + 1)) * 2 + 1;
                    Nodes[curNode]->Coords[curCoord].screenY = -1 * (_maxH - 1) + ((nodesInDrop - (y + 1)) * 2 + 1);
                }
                else {
                    Nodes[curNode]->Coords[curCoord].bufY = _maxH - 1 - ((nodesInDrop - (y + 1)) * 2 + 1);
                    Nodes[curNode]->Coords[curCoord].screenY = _maxH - 1 - ((nodesInDrop - (y + 1)) * 2 + 1);
                }
            }
        }
        else {
            if (up) {
                Nodes[curNode]->Coords[curCoord].bufY = y;
                Nodes[curNode]->Coords[curCoord].screenY = y;
            }
            else {
                Nodes[curNode]->Coords[curCoord].bufY = _maxH - y - 1;
                Nodes[curNode]->Coords[curCoord].screenY = _maxH - y - 1;
            }
        }

        Nodes[curNode]->Coords[curCoord].screenX = width;
        lights--;
        curCoord++;
        if( SingleNode || curCoord == _lightsPerNode ) {
            y++;
        }
    }

    SetBufferSize(_maxH, SingleNode ? 1 : width + 1);
    screenLocation.SetRenderSize(1.0, _maxH);

    double model_height = deltay;
    if (model_height < GetModelScreenLocation().GetRenderHt()) {
        model_height = GetModelScreenLocation().GetRenderHt();
    }
    float mheight = _height * 10.0f / model_height;

    // place the nodes/coords along each line segment
    drop_index = 0;
    if (_autoDistributeLights) {
        // distribute the lights evenly across the line segments
        DistributeLightsEvenly( pPos, _dropSizes, mheight, _maxH, numLights );
    } else {
        // distribute the lights as defined by the polysizes
        DistributeLightsAcrossIndivSegments( pPos, _dropSizes, mheight, _maxH );
    }

    // cleanup curves and matrices
    for (int i = 0; i < screenLocation.num_points; ++i) {
        if (pPos[i].has_curve) {
            delete pPos[i].curve;
            pPos[i].curve = nullptr;
        }
        if (pPos[i].matrix != nullptr) {
            delete pPos[i].matrix;
        }
    }
}

void PolyLineModel::DistributeLightsEvenly(       std::vector<xlPolyPoint>& pPos,
                                            const std::vector<int>&         dropSizes,
                                            const float&                    mheight,
                                            const int                       maxH,
                                            const int                       numLights )
{
    
    bool using_icicles = maxH > 1;
    unsigned int drop_index = 0;
    size_t idx = 0;
    size_t seg_count = 0;
    int drop_pos_count = 0;
    int last_drop_pos_count = 0;
    int coords_per_node = Nodes[0].get()->Coords.size();
    float coord_offset = using_icicles ? 1.0f / (float)coords_per_node : 0.0f;
    int lights_to_distribute = SingleNode ? numLights : numLights * coords_per_node;
    // _numDropPoints is 0 on a degenerate/not-yet-sized polyline; dividing by it
    // seeds every node coordinate with inf, which then propagates into buffer
    // indices and the preview's depth sort. DistributeLightsAcrossSegment guards
    // its own division the same way.
    float divisor = (float)_numDropPoints * ((!SingleNode && !using_icicles) ? (float)coords_per_node : 1.0f);
    float offset = (divisor > 0.0f) ? _totalLength / divisor : 0.0f;
    // Lights sit in the middle of their slot. Drops hang from the start of it, or a
    // single drop would hang from the middle of the line.
    float current_pos = using_icicles ? 0.0f : offset / 2.0f;
    // a drop at a corner belongs to the segment that starts there
    const float corner = using_icicles ? offset * 0.001f : 0.0f;
    size_t c = 0;
    int segment = 0;
    int sub_segment = 0;
    float seg_start = 0.0f;
    float segment_length = pPos[segment].has_curve ? pPos[segment].curve->GetSegLength(sub_segment) : pPos[segment].length;
    float seg_end = seg_start + segment_length;
    int xpos = 0;  // the horizontal position in the buffer
    for (int x = 0; x < (int)_polyLineSizes.size(); x++) {
        _polyLineSizes[x] = 0;
        _polyLineSegDropSizes[x] = 0;
    }
    for (int m = 0; m < lights_to_distribute;) {
        while (current_pos + corner > seg_end) {
            sub_segment++;
            if (pPos[segment].has_curve && (sub_segment < pPos[segment].curve->GetNumSegments())) {
                seg_start = seg_end;
                segment_length = pPos[segment].curve->GetSegLength(sub_segment);
                seg_end = seg_start + segment_length;
            }
            else {
                if (segment == (int)_polyLineSizes.size() - 1) {
                    // cant increase segment ... so just fudge the segment end
                    seg_end += 0.0001f;
                }
                else {
                    sub_segment = 0;
                    _polyLineSizes[segment] = drop_pos_count - last_drop_pos_count;
                    last_drop_pos_count = drop_pos_count;
                    segment++;
                    seg_start = seg_end;
                    segment_length = pPos[segment].has_curve ? pPos[segment].curve->GetSegLength(sub_segment) : pPos[segment].length;
                    seg_end = seg_start + segment_length;
                }
            }
        }
        glm::vec3 v;
        float pos = (segment_length > 0.0f) ? (current_pos - seg_start) / segment_length : 0.0f;
        if (pPos[segment].has_curve) {
            auto* cm = pPos[segment].curve->GetMatrix(sub_segment);
            v = cm ? glm::vec3(*cm * glm::vec4(pos, 0, 0, 1)) : glm::vec3(pPos[segment].x, pPos[segment].y, pPos[segment].z);
        }
        else {
            v = pPos[segment].matrix ? glm::vec3(*pPos[segment].matrix * glm::vec4(pos, 0, 0, 1)) : glm::vec3(pPos[segment].x, pPos[segment].y, pPos[segment].z);
        }
        bool up = dropSizes[drop_index] < 0;
        unsigned int drops_this_node = std::abs(dropSizes[drop_index++]);
        for (size_t z = 0; z < drops_this_node; z++) {
            if (SingleNode) {
                Nodes[0]->Coords[c].screenX = v.x;
                if (up) {
                    Nodes[0]->Coords[c].screenY = v.y + (z + ((float)c * coord_offset)) * mheight;
                }
                else {
                    Nodes[0]->Coords[c].screenY = v.y - (z + ((float)c * coord_offset)) * mheight;
                }
                Nodes[0]->Coords[c].screenZ = v.z;
                m++;
                c++;
            }
            else {
                int node = -1;
                if (up) {
                    node = FindNodeAtXY(xpos, z);
                }
                else {
                    node = FindNodeAtXY(xpos, maxH - z - 1);
                }
                if (node == -1) {
                    spdlog::error("Polyline buffer x,y {}, {} not found.", xpos, maxH - z - 1);
                }
                else {
                    size_t current_coord = c;
                    for ( using_icicles ? c = 0 : c; using_icicles ? c < (size_t)coords_per_node : c == current_coord; ++c) {
                        Nodes[node]->Coords[c].screenX = v.x;
                        if (up) {
                            Nodes[node]->Coords[c].screenY = v.y + (z + ((float)c * coord_offset)) * mheight;
                        }
                        else {
                            Nodes[node]->Coords[c].screenY = v.y - (z + ((float)c * coord_offset)) * mheight;
                        }
                        Nodes[node]->Coords[c].screenZ = v.z;
                        m++;
                    }
                }
            }

            if (SingleNode) {
                seg_count++;
            } else {
                if (c == (size_t)coords_per_node ) {
                    c = 0;
                    idx++;
                    seg_count++;
                }
            }
        }
        _polyLineSegDropSizes[segment] += drops_this_node;
        drop_index %= dropSizes.size();
        if( c == 0 ) {
            xpos++;
        }
        drop_pos_count++;
        // Counted for drops: when added up, rounding can put one on the wrong side of a corner
        current_pos = using_icicles ? drop_pos_count * offset : current_pos + offset;
    }
    _polyLineSizes[segment] = drop_pos_count - last_drop_pos_count;
}

void PolyLineModel::DistributeLightsAcrossIndivSegments(       std::vector<xlPolyPoint>& pPos,
                                                         const std::vector<int>&         dropSizes,
                                                         const float&                    mheight,
                                                         const int                       maxH )
{
    unsigned int drop_index = 0;
    size_t idx = 0;
    int xpos = 0;  // the horizontal position in the buffer
    for (int m = 0; m < _numSegments; m++) {
        DistributeLightsAcrossSegment(m, idx, pPos, dropSizes, drop_index, mheight, xpos, maxH, pPos[m].has_curve);
    }
}

void PolyLineModel::DistributeLightsAcrossSegment( const int                       segment,
                                                         size_t&                   idx,
                                                         std::vector<xlPolyPoint>& pPos,
                                                   const std::vector<int>&         dropSizes,
                                                         unsigned int&             drop_index,
                                                   const float&                    mheight,
                                                         int&                      xpos,
                                                   const int                       maxH,
                                                   const bool                      isCurve )
{
    

    // distribute the lights evenly across the line segments
    bool using_icicles = maxH > 1;
    int coords_per_node = Nodes[0].get()->Coords.size();
    float coord_offset = using_icicles ? 1.0f / (float)coords_per_node : 0.0f;
    int lights = 0;

    // get the total number of nodes including icicle drops for this segment
    unsigned int idrop = drop_index;
    for (int i = 0; i < _polyLineSizes[segment]; ++i) {
        unsigned int drops_this_node = std::abs(dropSizes[idrop]);
        lights += drops_this_node;
        idrop++;
        idrop %= dropSizes.size();
    }

    int lights_to_distribute = SingleNode ? lights : lights * coords_per_node;
    float total_length = isCurve ? pPos[segment].curve->GetLength() : _polyLineSizes[segment];

    float num_gaps;
    if (using_icicles) {
        num_gaps = _polyLeadOffset[segment] + _polyTrailOffset[segment] + _polyLineSizes[segment] - 1.0f;
    } else {
        num_gaps = _polyLeadOffset[segment] + _polyTrailOffset[segment] + float(lights_to_distribute) - 1.0f;
    }
    float offset = (num_gaps > 0.0f) ? total_length / num_gaps : 0.0f;
    float current_pos = _polyLeadOffset[segment] * offset;
    size_t c = 0;
    int sub_segment = 0;
    float seg_start = 0;
    float segment_length = isCurve ? pPos[segment].curve->GetSegLength(sub_segment) : _polyLineSizes[segment];
    float seg_end = seg_start + segment_length;
    for (int m = 0; m < lights_to_distribute;) {
        bool up = dropSizes[drop_index] < 0;
        unsigned int drops_this_node = std::abs(dropSizes[drop_index]);
        while (current_pos > seg_end) {
            float next_length = isCurve ? pPos[segment].curve->GetSegLength(sub_segment + 1) : 1.0f;
            if (next_length <= 0.0f) break;  // no more sub-segments; stay on current one
            sub_segment++;
            seg_start = seg_end;
            segment_length = next_length;
            seg_end = seg_start + segment_length;
        }
        glm::vec3 v;
        if (isCurve) {
            float t = (segment_length > 0.0f) ? (current_pos - seg_start) / segment_length : 0.0f;
            auto* cm = pPos[segment].curve->GetMatrix(sub_segment);
            v = cm ? glm::vec3(*cm * glm::vec4(t, 0, 0, 1)) : glm::vec3(pPos[segment].x, pPos[segment].y, pPos[segment].z);
        } else {
            float t = (_polyLineSizes[segment] > 0.0f) ? current_pos / _polyLineSizes[segment] : 0.0f;
            v = pPos[segment].matrix ? glm::vec3(*pPos[segment].matrix * glm::vec4(t, 0, 0, 1)) : glm::vec3(pPos[segment].x, pPos[segment].y, pPos[segment].z);
        }
        if (SingleNode) {
            for (size_t z = 0; z < drops_this_node; z++) {
                Nodes[0]->Coords[idx].screenX = v.x;
                if (up) {
                    Nodes[0]->Coords[idx].screenY = v.y + (z + ((float)c * coord_offset)) * mheight;
                }
                else {
                    Nodes[0]->Coords[idx].screenY = v.y - (z + ((float)c * coord_offset)) * mheight;
                }
                Nodes[0]->Coords[idx].screenZ = v.z;
                idx++;
                m++;
            }
            drop_index++;
            drop_index %= dropSizes.size();
        }
        else {
            for (size_t z = 0; z < drops_this_node; z++) {
                auto node = FindNodeAtXY(xpos, maxH - z - 1);
                if (node == -1) {
                    spdlog::error("Polyline buffer x,y {}, {} not found.", xpos, maxH - z - 1);
                }
                else {
                    size_t current_coord = c;
                    for ( using_icicles ? c = 0 : c; using_icicles ? c < (size_t)coords_per_node : c == current_coord; ++c) {
                        Nodes[node]->Coords[c].screenX = v.x;
                        if (up) {
                            Nodes[node]->Coords[c].screenY = v.y + (z + ((float)c * coord_offset)) * mheight;
                        }
                        else {
                            Nodes[node]->Coords[c].screenY = v.y - (z + ((float)c * coord_offset)) * mheight;
                        }
                        Nodes[node]->Coords[c].screenZ = v.z;
                        m++;
                    }
                }
                if (c == (size_t)coords_per_node ) {
                    c = 0;
                }
            }
            drop_index++;
            drop_index %= dropSizes.size();
        }
        current_pos += offset;
        if ( c == 0 ) {
            xpos++;
        }
    }
}

int PolyLineModel::GetNumPhysicalStrings() const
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

int PolyLineModel::NodesPerString() const
{
    if (_strings <= 1) {
        return _totalLightCount;
    }

    // For multi-string PolyLine, we need to account for drop pattern
    // which can increase the actual node count beyond _totalLightCount
    int totalNodes = 0;
    if (_autoDistributeLights || _dropSizes.empty()) {
        // If auto-distributing or no drop pattern set yet, use simple division
        return _totalLightCount / _strings;
    }

    // Calculate total nodes including drops
    unsigned int drop_index = 0;
    for (size_t i = 0; i < _numDropPoints; ++i) {
        totalNodes += std::abs(_dropSizes[drop_index++]);
        drop_index %= _dropSizes.size();
    }

    // Divide by number of strings
    return totalNodes / _strings;
}

int PolyLineModel::NodesPerString(int string) const
{
    if (_strings <= 1) {
        return NodesPerString();
    }

    if (_hasIndivNodes && string < (int)_indivStartNodes.size()) {
        // Calculate nodes for this specific string based on start nodes
        int startNode = _indivStartNodes[string];
        int endNode;

        if (string + 1 >= std::min(_strings, (int)_indivStartNodes.size())) {
            // Last string - goes to end of model
            // Calculate total nodes including drops
            int totalNodes = 0;
            if (_dropSizes.empty()) {
                totalNodes = _totalLightCount;
            } else {
                unsigned int drop_index = 0;
                for (size_t i = 0; i < _numDropPoints; ++i) {
                    totalNodes += std::abs(_dropSizes[drop_index++]);
                    drop_index %= _dropSizes.size();
                }
            }
            endNode = totalNodes + 1;
        } else {
            // Get start of next string
            endNode = _indivStartNodes[string + 1];
        }

        return endNode - startNode;
    }

    // Default to even distribution
    return NodesPerString();
}

void PolyLineModel::SetDropPattern(const std::string & pattern)
{
    _dropPatternString = pattern;
    ParseDropSizes();
}


void PolyLineModel::ParseDropSizes()
{
    _dropSizes.clear();
    auto pat = Split(_dropPatternString, ',');
    // parse drop sizes
    _dropSizes.clear();
    _maxH = 0;
    for (int x = 0; x < (int)pat.size(); x++) {
        int pat_size = (int)std::strtol(pat[x].c_str(), nullptr, 10);
        if( pat_size == 0 ) {
            pat_size = 1;
        }
        _dropSizes.push_back(pat_size);
        _maxH = std::max(_maxH, (unsigned int)std::abs(_dropSizes[x]));
    }
    if (_dropSizes.size() == 0) {
        _dropSizes.push_back(5);
    }
}
