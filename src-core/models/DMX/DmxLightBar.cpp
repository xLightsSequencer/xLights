/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "DmxLightBar.h"
#include "DmxBeamAbility.h"
#include "DmxBeamRenderer.h"
#include "DmxChannelNode.h"
#include "DmxPresetAbility.h"
#include "DmxShutterAbility.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <map>

#include <glm/glm.hpp>
#include <spdlog/fmt/fmt.h>

#include "../ModelScreenLocation.h"
#include "../../graphics/IModelPreview.h"
#include "../../graphics/xlGraphicsContext.h"
#include "../../graphics/xlGraphicsAccumulators.h"

namespace {
constexpr float kPi = 3.14159265358979f;
const std::string kDefault("Default");
const std::string kPerPreview("Per Preview");
const std::string kPerPreviewNoOffset("Per Preview No Offset");
const std::string kSingleLine("Single Line");
const std::string kAsPixel("As Pixel");

std::string StripPerModel(const std::string& type) {
    return type.starts_with("Per Model ") ? type.substr(10) : type;
}

bool IsPerPreview(const std::string& style) {
    return style == kPerPreview || style == kPerPreviewNoOffset;
}

std::string KeepLetters(const std::string& s, const char* allowed) {
    std::string out;
    for (char c : s) {
        const char u = (char)std::toupper((unsigned char)c);
        if (u != 0 && std::strchr(allowed, u) != nullptr) {
            out += u;
            if ((int)out.size() == DmxLightBar::kMaxLetters) {
                break;
            }
        }
    }
    return out;
}
} // namespace

const std::string DmxLightBar::DMX_CHANNELS_BUFFER_STYLE = "DMX Channels";

DmxLightBar::DmxLightBar(const ModelManager& manager) :
    DmxModel(manager) {
    DisplayAs = DisplayAsType::DmxLightBar;
    shutter_ability = std::make_unique<DmxShutterAbility>();
    // The usual LED bar shutter: open at the bottom of the channel, a strobe
    // that speeds up across the rest.
    DmxChannelRange open;
    open.type = (int)DmxShutterAbility::RangeType::Open;
    open.dmx_min = 0;
    open.dmx_max = 9;
    DmxChannelRange strobe;
    strobe.type = (int)DmxShutterAbility::RangeType::Strobe;
    strobe.dmx_min = 10;
    strobe.dmx_max = 255;
    strobe.phys_from = 1.0f;
    strobe.phys_to = 20.0f;
    shutter_ability->SetRanges({ open, strobe });
    beam_ability = std::make_unique<DmxBeamAbility>();
    beam_ability->SetDefaultBeamWidth(25.0f);
    beam_ability->SetBeamWidth(25.0f);
    _dmxChannelCount = ComputeChannelCount();
}

DmxLightBar::~DmxLightBar() {
}

std::string DmxLightBar::NormalizeCellChannels(const std::string& s) {
    std::string out = KeepLetters(s, "RGBWAUDS-");
    return out.empty() ? "RGB" : out;
}

std::string DmxLightBar::NormalizeFixtureChannels(const std::string& s) {
    return KeepLetters(s, "DFS-");
}

DmxLightBar::Role DmxLightBar::CellRole(char letter) {
    switch (letter) {
    case 'R': return Role::Red;
    case 'G': return Role::Green;
    case 'B': return Role::Blue;
    case 'W': return Role::White;
    case 'A': return Role::Amber;
    case 'U': return Role::UV;
    case 'D': return Role::CellDimmer;
    case 'S': return Role::CellStrobe;
    default: return Role::CellUnused;
    }
}

DmxLightBar::Role DmxLightBar::FixtureRole(char letter) {
    switch (letter) {
    case 'D': return Role::Dimmer;
    case 'F': return Role::DimmerFine;
    case 'S': return Role::Shutter;
    default: return Role::Unused;
    }
}

const char* DmxLightBar::RoleName(Role r) {
    switch (r) {
    case Role::Red: return "Red";
    case Role::Green: return "Green";
    case Role::Blue: return "Blue";
    case Role::White: return "White";
    case Role::Amber: return "Amber";
    case Role::UV: return "UV";
    case Role::CellDimmer: return "Dimmer";
    case Role::CellStrobe: return "Strobe";
    case Role::Dimmer: return "Dimmer";
    case Role::DimmerFine: return "Dimmer Fine";
    case Role::Shutter: return "Shutter";
    case Role::CellUnused:
    case Role::Unused: return "";
    }
    return "";
}

void DmxLightBar::ChannelMapChanged() {
    _updateNodeNames = true;
    _dmxChannelCount = ComputeChannelCount();
}

void DmxLightBar::SetColumns(int n) {
    const int c = std::clamp(n, 1, std::min(kMaxColumns, kMaxCells / _rows));
    if (c != _columns) {
        _columns = c;
        ChannelMapChanged();
    }
}

void DmxLightBar::SetRows(int n) {
    const int r = std::clamp(n, 1, std::min(kMaxRows, kMaxCells / _columns));
    if (r != _rows) {
        _rows = r;
        ChannelMapChanged();
    }
}

void DmxLightBar::SetCellChannels(const std::string& s) {
    const std::string v = NormalizeCellChannels(s);
    if (v != _cellChannels) {
        _cellChannels = v;
        ChannelMapChanged();
    }
}

void DmxLightBar::SetChannelsBefore(const std::string& s) {
    const std::string v = NormalizeFixtureChannels(s);
    if (v != _channelsBefore) {
        _channelsBefore = v;
        ChannelMapChanged();
    }
}

void DmxLightBar::SetChannelsAfter(const std::string& s) {
    const std::string v = NormalizeFixtureChannels(s);
    if (v != _channelsAfter) {
        _channelsAfter = v;
        ChannelMapChanged();
    }
}

void DmxLightBar::SetCellLayout(CellLayout l) {
    const CellLayout v = l == CellLayout::Grouped ? CellLayout::Grouped : CellLayout::PerCell;
    if (v != _cellLayout) {
        _cellLayout = v;
        ChannelMapChanged();
    }
}

void DmxLightBar::SetStartCorner(StartCorner c) {
    const int v = std::clamp((int)c, 0, 3);
    if (v != (int)_startCorner) {
        _startCorner = (StartCorner)v;
        ChannelMapChanged();
    }
}

void DmxLightBar::SetZigZag(bool b) {
    if (b != _zigZag) {
        _zigZag = b;
        ChannelMapChanged();
    }
}

void DmxLightBar::SetDimmerLevel(int v) {
    _dimmerLevel = std::clamp(v, 0, 255);
}

int DmxLightBar::ComputeChannelCount() const {
    return (int)_channelsBefore.size() + GetNumCells() * (int)_cellChannels.size() + (int)_channelsAfter.size();
}

int DmxLightBar::GetCellChannel(int cell, int letter) const {
    const int cells = GetNumCells();
    const int letters = (int)_cellChannels.size();
    if (cell < 0 || cell >= cells || letter < 0 || letter >= letters) {
        return -1;
    }
    const int inBlock = _cellLayout == CellLayout::PerCell ? cell * letters + letter : letter * cells + cell;
    return (int)_channelsBefore.size() + inBlock;
}

std::vector<DmxLightBar::ChannelInfo> DmxLightBar::GetChannelInfo() const {
    std::vector<ChannelInfo> info(ComputeChannelCount());
    for (size_t i = 0; i < _channelsBefore.size(); ++i) {
        info[i] = { -1, FixtureRole(_channelsBefore[i]) };
    }
    for (int cell = 0; cell < GetNumCells(); ++cell) {
        for (int k = 0; k < (int)_cellChannels.size(); ++k) {
            info[GetCellChannel(cell, k)] = { cell, CellRole(_cellChannels[k]) };
        }
    }
    const size_t after = _channelsBefore.size() + (size_t)GetNumCells() * _cellChannels.size();
    for (size_t i = 0; i < _channelsAfter.size(); ++i) {
        info[after + i] = { -1, FixtureRole(_channelsAfter[i]) };
    }
    return info;
}

int DmxLightBar::GetFixtureChannel(Role role) const {
    for (size_t i = 0; i < _channelsBefore.size(); ++i) {
        if (FixtureRole(_channelsBefore[i]) == role) {
            return (int)i;
        }
    }
    const size_t after = _channelsBefore.size() + (size_t)GetNumCells() * _cellChannels.size();
    for (size_t i = 0; i < _channelsAfter.size(); ++i) {
        if (FixtureRole(_channelsAfter[i]) == role) {
            return (int)(after + i);
        }
    }
    return -1;
}

void DmxLightBar::GetCellPosition(int cell, int& col, int& row) const {
    const int line = cell / _columns;
    int along = cell % _columns;
    if (_zigZag && (line % 2) == 1) {
        along = _columns - 1 - along;
    }
    const bool fromLeft = _startCorner == StartCorner::TopLeft || _startCorner == StartCorner::BottomLeft;
    const bool fromTop = _startCorner == StartCorner::TopLeft || _startCorner == StartCorner::TopRight;
    col = fromLeft ? along : _columns - 1 - along;
    row = fromTop ? _rows - 1 - line : line;
}

void DmxLightBar::GetCellCenter(int cell, float& x, float& y) const {
    int col = 0;
    int row = 0;
    GetCellPosition(cell, col, row);
    x = -0.5f + ((float)col + 0.5f) / (float)_columns;
    y = -0.5f + ((float)row + 0.5f) / (float)_rows;
}

int DmxLightBar::GetPixelShutterValue() const {
    const int open = shutter_ability->GetOpenValue();
    if (open != 0 || !shutter_ability->GetRanges().empty()) {
        return std::clamp(open, 0, 255);
    }
    // a plain threshold: open at or above it (or, negative, at or below it)
    return std::clamp(shutter_ability->GetShutterThreshold(), 0, 255);
}

xlColor DmxLightBar::GetCellLight(int cell, const ChannelSource& value, uint32_t ms, uint32_t frameMs) const {
    float r = 0.0f;
    float g = 0.0f;
    float b = 0.0f;
    float level = 1.0f;
    for (int k = 0; k < (int)_cellChannels.size(); ++k) {
        const int v = value(GetCellChannel(cell, k));
        const float f = (float)v;
        switch (CellRole(_cellChannels[k])) {
        case Role::Red: r += f; break;
        case Role::Green: g += f; break;
        case Role::Blue: b += f; break;
        case Role::White: r += f; g += f; b += f; break;
        case Role::Amber: r += f; g += f * 0.75f; break;
        case Role::UV: r += f * 0.35f; b += f * 0.8f; break;
        case Role::CellDimmer: level *= f / 255.0f; break;
        case Role::CellStrobe: level *= shutter_ability->GetOpennessForValue(v, ms, frameMs); break;
        default: break;
        }
    }
    const int dim = GetFixtureChannel(Role::Dimmer);
    if (dim >= 0) {
        const int fine = GetFixtureChannel(Role::DimmerFine);
        level *= fine >= 0 ? (float)((value(dim) << 8) | value(fine)) / 65535.0f : (float)value(dim) / 255.0f;
    }
    const int shutter = GetFixtureChannel(Role::Shutter);
    if (shutter >= 0) {
        level *= shutter_ability->GetOpennessForValue(value(shutter), ms, frameMs);
    }
    auto byte = [level](float c) { return (uint8_t)std::clamp((int)std::lround(c * level), 0, 255); };
    return xlColor(byte(r), byte(g), byte(b));
}

std::vector<std::string> DmxLightBar::GenerateNodeNames() const {
    std::vector<std::string> names = DmxModel::GenerateNodeNames();
    const auto info = GetChannelInfo();
    for (size_t ch = 0; ch < names.size() && ch < info.size(); ++ch) {
        if (!names[ch].empty()) {
            continue;
        }
        const std::string role = RoleName(info[ch].role);
        if (role.empty()) {
            continue;
        }
        if (info[ch].cell < 0 || GetNumCells() == 1) {
            names[ch] = role;
        } else {
            names[ch] = fmt::format("Cell {} {}", info[ch].cell + 1, role);
        }
    }
    return names;
}

std::list<std::string> DmxLightBar::CheckModelSettings() {
    std::list<std::string> res;
    if (ComputeChannelCount() > 512) {
        res.push_back(fmt::format("    WARN: Light bar '{}' uses {} channels, more than one DMX universe. Make sure the controller output it is on can carry them all.", GetName(), ComputeChannelCount()));
    }
    if (GetFixtureChannel(Role::Dimmer) >= 0 && _dimmerLevel == 0) {
        res.push_back(fmt::format("    WARN: Light bar '{}' holds its master dimmer at 0 for pixel effects, so they leave it dark.", GetName()));
    }
    if (GetFixtureChannel(Role::DimmerFine) >= 0 && GetFixtureChannel(Role::Dimmer) < 0) {
        res.push_back(fmt::format("    WARN: Light bar '{}' has a Dimmer Fine channel (F) but no Dimmer channel (D).", GetName()));
    }
    res.splice(res.end(), DmxModel::CheckModelSettings());
    return res;
}

const std::vector<std::string>& DmxLightBar::GetBufferStyles() const {
    static const std::vector<std::string> styles = { kDefault, kPerPreview, kSingleLine, kAsPixel, DMX_CHANNELS_BUFFER_STYLE };
    return styles;
}

bool DmxLightBar::IsDmxBufferStyle(const std::string& style) const {
    return StripPerModel(style) == DMX_CHANNELS_BUFFER_STYLE;
}

void DmxLightBar::AppendCellNodes(std::vector<NodeBaseClassPtr>& newNodes, const std::function<void(int cell, int& x, int& y)>& place, bool screen) const {
    using Kind = DmxChannelNode::Kind;
    const auto info = GetChannelInfo();
    const bool hasColor = _cellChannels.find_first_of("RGB") != std::string::npos;
    const bool hasWhite = _cellChannels.find('W') != std::string::npos;
    const bool mixWhite = hasWhite && _whiteMode == WhiteMode::Mix;
    const uint8_t shutterOpen = (uint8_t)GetPixelShutterValue();
    // Fixed values (presets) win over a channel's job: they are what the
    // fixture needs to listen to the other channels at all.
    std::map<int, uint8_t> fixed;
    for (const auto& p : preset_ability->GetPresetSettings()) {
        if (p.DMXChannel != 0) {
            fixed[(int)p.DMXChannel - 1] = p.DMXValue;
        }
    }
    for (size_t cur = 0; cur < Nodes.size(); ++cur) {
        const ChannelInfo ci = cur < info.size() ? info[cur] : ChannelInfo();
        Kind kind = Kind::Zero;
        uint8_t value = 0;
        if (auto it = fixed.find((int)cur); it != fixed.end()) {
            kind = Kind::Constant;
            value = it->second;
        } else {
            switch (ci.role) {
            case Role::Red: kind = mixWhite ? Kind::RedLessWhite : Kind::Red; break;
            case Role::Green: kind = mixWhite ? Kind::GreenLessWhite : Kind::Green; break;
            case Role::Blue: kind = mixWhite ? Kind::BlueLessWhite : Kind::Blue; break;
            case Role::White:
                kind = !hasColor ? Kind::Level : _whiteMode == WhiteMode::RGBOnly ? Kind::Zero : Kind::White;
                break;
            case Role::CellDimmer:
                kind = Kind::Constant;
                value = 255;
                break;
            case Role::Dimmer:
                kind = Kind::Constant;
                value = (uint8_t)_dimmerLevel;
                break;
            case Role::DimmerFine:
                // full is 0xFFFF; anything lower is just its coarse byte
                kind = Kind::Constant;
                value = _dimmerLevel == 255 ? 255 : 0;
                break;
            case Role::Shutter:
            case Role::CellStrobe:
                kind = Kind::Constant;
                value = shutterOpen;
                break;
            default:
                kind = Kind::Zero;
                break;
            }
        }
        newNodes.push_back(NodeBaseClassPtr(new DmxChannelNode(*Nodes[cur], kind, value)));
        const int cell = std::max(0, ci.cell);
        int x = 0;
        int y = 0;
        place(cell, x, y);
        float sx = 0.0f;
        float sy = 0.0f;
        if (screen) {
            GetCellCenter(cell, sx, sy);
        }
        for (auto& coord : newNodes.back()->Coords) {
            coord.bufX = x;
            coord.bufY = y;
            if (screen) {
                coord.screenX = sx;
                coord.screenY = sy;
                coord.screenZ = 0.0f;
            }
        }
    }
}

void DmxLightBar::GetBufferSize(const std::string& type, const std::string& camera, const std::string& transform,
                                int& BufferWi, int& BufferHi, int stagger) const {
    const std::string style = StripPerModel(type);
    if (style == DMX_CHANNELS_BUFFER_STYLE) {
        DmxModel::GetBufferSize(type, camera, transform, BufferWi, BufferHi, stagger);
        return;
    }
    if (IsPerPreview(style)) {
        std::vector<NodeBaseClassPtr> nodes;
        InitRenderBufferNodes(type, camera, "None", nodes, BufferWi, BufferHi, stagger);
    } else if (style == kSingleLine) {
        BufferWi = GetNumCells();
        BufferHi = 1;
    } else if (style == kAsPixel) {
        BufferWi = 1;
        BufferHi = 1;
    } else {
        BufferWi = _columns;
        BufferHi = _rows;
    }
    AdjustForTransform(transform, BufferWi, BufferHi);
}

void DmxLightBar::InitRenderBufferNodes(const std::string& type, const std::string& camera, const std::string& transform,
                                        std::vector<NodeBaseClassPtr>& newNodes, int& BufferWi, int& BufferHi, int stagger, bool deep) const {
    const std::string style = StripPerModel(type);
    if (style == DMX_CHANNELS_BUFFER_STYLE) {
        DmxModel::InitRenderBufferNodes(type, camera, transform, newNodes, BufferWi, BufferHi, stagger, deep);
        return;
    }
    const int first = (int)newNodes.size();
    if (IsPerPreview(style)) {
        AppendCellNodes(newNodes, [](int, int& x, int& y) { x = y = 0; }, true);
        LayoutRenderBufferNodes(type, camera, transform, newNodes, first, BufferWi, BufferHi, stagger);
        return;
    }
    if (style == kSingleLine) {
        AppendCellNodes(newNodes, [](int cell, int& x, int& y) { x = cell; y = 0; }, false);
        BufferWi = GetNumCells();
        BufferHi = 1;
    } else if (style == kAsPixel) {
        AppendCellNodes(newNodes, [](int, int& x, int& y) { x = y = 0; }, false);
        BufferWi = 1;
        BufferHi = 1;
    } else {
        AppendCellNodes(newNodes, [this](int cell, int& x, int& y) { GetCellPosition(cell, x, y); }, false);
        BufferWi = _columns;
        BufferHi = _rows;
    }
    ApplyTransform(transform, newNodes, BufferWi, BufferHi, first);
}

void DmxLightBar::InitGroupMemberNodes(const std::string& type, const std::string& camera, const std::string& transform,
                                       std::vector<NodeBaseClassPtr>& newNodes, int& BufferWi, int& BufferHi, int stagger) const {
    const int first = (int)newNodes.size();
    if (IsPerPreview(StripPerModel(type))) {
        AppendCellNodes(newNodes, [](int, int& x, int& y) { x = y = 0; }, true);
        LayoutRenderBufferNodes(type, camera, transform, newNodes, first, BufferWi, BufferHi, stagger);
        return;
    }
    AppendCellNodes(newNodes, [](int cell, int& x, int& y) { x = cell; y = 0; }, false);
    BufferWi = GetNumCells();
    BufferHi = 1;
    ApplyTransform(transform, newNodes, BufferWi, BufferHi, first);
}

void DmxLightBar::InitModel() {
    _dmxChannelCount = ComputeChannelCount();
    // Reinitialize() reaches here without UpdateChannels() clearing the old
    // nodes first, and a cell count change resizes the node list.
    Nodes.clear();
    DmxModel::InitModel();
    screenLocation.SetRenderSize(1, 1, 1);
    shutter_ability->SetShutterChannel(GetFixtureChannel(Role::Shutter) + 1);

    std::string names;
    for (const auto& n : GenerateNodeNames()) {
        if (!names.empty()) {
            names += ",";
        }
        names += n;
    }
    // Preserve user-edited names unless the channel map itself changed.
    SetNodeNames(names, _updateNodeNames);
    _updateNodeNames = false;
}

void DmxLightBar::DrawModel(IModelPreview* preview, xlGraphicsProgram* sprogram, xlGraphicsProgram* tprogram, bool active, bool is3d) {
    auto* vac = sprogram->getAccumulator();
    auto* tvac = tprogram->getAccumulator();

    xlColor housing(40, 40, 46);
    xlColor edge(110, 110, 120);
    xlColor idle(85, 85, 90);
    ApplyTransparency(housing, transparency, transparency);
    ApplyTransparency(edge, transparency, transparency);
    ApplyTransparency(idle, transparency, transparency);

    // Lenses stay round when the box is not square: their radius is worked
    // out in the box's own units, then divided back by each axis's scale.
    const float sx = std::max(0.0001f, std::abs(screenLocation.GetScaleX()));
    const float sy = std::max(0.0001f, std::abs(screenLocation.GetScaleY()));
    const float sz = std::max(0.0001f, std::abs(screenLocation.GetScaleZ()));
    const float radius = 0.38f * std::min(sx / (float)_columns, sy / (float)_rows);
    const float rx = radius / sx;
    const float ry = radius / sy;
    // Lenses stand a little proud of the housing (1% of the fixture's size)
    // so they don't fight it for depth in 3D.
    const float lensZ = 0.01f * std::max(sx, sy) / sz;

    const uint32_t ms = preview->getCurrentFrameTime();
    auto value = [this](int ch) {
        if (ch < 0 || ch >= (int)Nodes.size()) {
            return 0;
        }
        xlColor c;
        Nodes[ch]->GetColor(c);
        return (int)c.red;
    };

    const int cells = GetNumCells();
    std::vector<xlColor> lights(cells, xlBLACK);
    if (active) {
        for (int cell = 0; cell < cells; ++cell) {
            lights[cell] = GetCellLight(cell, value, ms, 0);
        }
    }

    const int triStart = vac->getCount();
    vac->AddRectAsTriangles(-0.5f, -0.5f, 0.5f, 0.5f, 0.0f, housing);
    constexpr int segs = 20;
    for (int cell = 0; cell < cells; ++cell) {
        float cx = 0.0f;
        float cy = 0.0f;
        GetCellCenter(cell, cx, cy);
        xlColor c = idle;
        if (active) {
            c = lights[cell];
            // an unlit lens still shows as a lens
            c.red = std::max<uint8_t>(c.red, 22);
            c.green = std::max<uint8_t>(c.green, 22);
            c.blue = std::max<uint8_t>(c.blue, 24);
        }
        for (int s = 0; s < segs; ++s) {
            const float a0 = 2.0f * kPi * (float)s / (float)segs;
            const float a1 = 2.0f * kPi * (float)(s + 1) / (float)segs;
            vac->AddVertex(cx, cy, lensZ, c);
            vac->AddVertex(cx + rx * std::cos(a0), cy + ry * std::sin(a0), lensZ, c);
            vac->AddVertex(cx + rx * std::cos(a1), cy + ry * std::sin(a1), lensZ, c);
        }
    }
    const int triEnd = vac->getCount();
    const int lineStart = vac->getCount();
    vac->AddRectAsLines(-0.5f, -0.5f, 0.5f, 0.5f, 0.0f, edge);
    const int lineEnd = vac->getCount();
    sprogram->addStep([=](xlGraphicsContext* ctx) {
        ctx->drawTriangles(vac, triStart, triEnd - triStart);
        ctx->drawLines(vac, lineStart, lineEnd - lineStart);
    });

    if (!active || !is3d || beam_ability->GetBeamLength() <= 0.0f) {
        return;
    }
    // A short beam out of the front of each lit cell, in the box's units
    // like the lenses so it stays round and straight.
    const float length = beam_ability->GetBeamLength() * std::max(sx, sy);
    const float angle = std::clamp(beam_ability->GetBeamWidth(), 1.0f, 120.0f);
    const int bStart = tvac->getCount();
    for (int cell = 0; cell < cells; ++cell) {
        const xlColor& c = lights[cell];
        if (c.red == 0 && c.green == 0 && c.blue == 0) {
            continue;
        }
        float cx = 0.0f;
        float cy = 0.0f;
        GetCellCenter(cell, cx, cy);
        DmxBeamRenderer::AddCone(tvac, c, length, angle, 0.5f, [=](const glm::vec3& p) {
            return glm::vec3(cx + p.y / sx, cy + p.z / sy, lensZ + p.x / sz);
        });
    }
    const int bEnd = tvac->getCount();
    if (bEnd > bStart) {
        tprogram->addStep([=](xlGraphicsContext* ctx) {
            ctx->drawAdditiveTriangles(tvac, bStart, bEnd - bStart);
        });
    }
}

void DmxLightBar::DisplayModelOnWindow(IModelPreview* preview, xlGraphicsContext* ctx,
                                       xlGraphicsProgram* sprogram, xlGraphicsProgram* tprogram, bool is_3d,
                                       const xlColor* c, bool allowSelected, bool wiring,
                                       bool highlightFirst, int highlightpixel,
                                       float* boundingBox) {
    if (!IsActive()) {
        return;
    }

    screenLocation.PrepareToDraw(is_3d, allowSelected);
    PreparePreviewMotion(is_3d, allowSelected, preview);
    screenLocation.UpdateBoundingBox(1, 1, 1);
    if (boundingBox) {
        boundingBox[0] = -0.5;
        boundingBox[1] = -0.5;
        boundingBox[2] = -0.5;
        boundingBox[3] = 0.5;
        boundingBox[4] = 0.5;
        boundingBox[5] = 0.5;
    }

    if (!preset_ability->IsValidModelSettings(this)) {
        DmxModel::DrawInvalid(sprogram, &(GetModelScreenLocation()), is_3d, true);
    } else {
        auto pushModelMatrix = [=, this](xlGraphicsContext* ctx) {
            ctx->PushMatrix();
            if (!is_3d) {
                // not 3d, flatten to the 0.5 plane
                ctx->Translate(0, 0, 0.5f);
                ctx->ScaleViewMatrix(1.0f, 1.0f, 0.001f);
            }
            GetModelScreenLocation().ApplyModelViewMatrices(ctx);
        };
        sprogram->addStep(pushModelMatrix);
        tprogram->addStep(pushModelMatrix);
        DrawModel(preview, sprogram, tprogram, !allowSelected, is_3d);
        sprogram->addStep([](xlGraphicsContext* ctx) { ctx->PopMatrix(); });
        tprogram->addStep([](xlGraphicsContext* ctx) { ctx->PopMatrix(); });
    }

    if ((Selected() || (Highlighted() && is_3d)) && c != nullptr && allowSelected) {
        if (is_3d) {
            GetModelScreenLocation().DrawHandles(tprogram, preview->GetCameraZoomForHandles(), preview->GetHandleScale(), Highlighted(), IsFromBase());
        } else {
            GetModelScreenLocation().DrawHandles(tprogram, preview->GetCameraZoomForHandles(), preview->GetHandleScale(), IsFromBase());
        }
    }
}

void DmxLightBar::DisplayEffectOnWindow(IModelPreview* preview, double pointSize) {
    if (!IsActive() && preview->IsNoCurrentModel()) {
        return;
    }

    bool mustEnd = false;
    xlGraphicsContext* ctx = preview->getCurrentGraphicsContext();
    if (ctx == nullptr) {
        if (preview->StartDrawing(pointSize)) {
            ctx = preview->getCurrentGraphicsContext();
            mustEnd = true;
        }
    }
    if (ctx) {
        int w = preview->getWidth();
        int h = preview->getHeight();
        float scaleX = float(w) * 0.95f / float(GetModelScreenLocation().RenderWi);
        float scaleY = float(h) * 0.95f / float(GetModelScreenLocation().RenderHt);

        float aspect = screenLocation.GetScaleX();
        aspect /= screenLocation.GetScaleY();
        if (scaleY < scaleX) {
            scaleX = scaleY * aspect;
        } else {
            scaleY = scaleX / aspect;
        }

        auto push = [=](xlGraphicsContext* ctx) {
            ctx->PushMatrix();
            ctx->Translate(w / 2.0f, h / 2.0f, 0.5f);
            ctx->Scale(scaleX, scaleY, 0.001f);
        };
        preview->getCurrentTransparentProgram()->addStep(push);
        preview->getCurrentSolidProgram()->addStep(push);
        DrawModel(preview, preview->getCurrentSolidProgram(), preview->getCurrentTransparentProgram(), true, false);
        preview->getCurrentTransparentProgram()->addStep([](xlGraphicsContext* ctx) { ctx->PopMatrix(); });
        preview->getCurrentSolidProgram()->addStep([](xlGraphicsContext* ctx) { ctx->PopMatrix(); });
    }
    if (mustEnd) {
        preview->EndDrawing();
    }
}
