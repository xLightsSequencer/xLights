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
#include <glm/gtc/matrix_transform.hpp>
#include <spdlog/fmt/fmt.h>

#include "../ModelScreenLocation.h"
#include "../SubModel.h"
#include "../../utils/NodeUtils.h"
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
    _cellRoles = CellRoles(_cellChannels);
    _dmxChannelCount = ComputeChannelCount();
}

DmxLightBar::~DmxLightBar() {
}

std::string DmxLightBar::NormalizeCellChannels(const std::string& s) {
    std::string out = KeepLetters(s, "RGBWAUDSTZF-");
    return out.empty() ? "RGB" : out;
}

std::string DmxLightBar::NormalizeFixtureChannels(const std::string& s) {
    return KeepLetters(s, "DFSTZ-");
}

std::vector<DmxLightBar::Role> DmxLightBar::CellRoles(const std::string& letters) {
    std::vector<Role> roles;
    roles.reserve(letters.size());
    for (char letter : letters) {
        Role r = Role::CellUnused;
        switch (letter) {
        case 'R': r = Role::Red; break;
        case 'G': r = Role::Green; break;
        case 'B': r = Role::Blue; break;
        case 'W': r = Role::White; break;
        case 'A': r = Role::Amber; break;
        case 'U': r = Role::UV; break;
        case 'D': r = Role::CellDimmer; break;
        case 'S': r = Role::CellStrobe; break;
        case 'T': r = Role::CellTilt; break;
        case 'Z': r = Role::CellZoom; break;
        case 'F': {
            const Role prev = roles.empty() ? Role::CellUnused : roles.back();
            r = prev == Role::CellDimmer ? Role::CellDimmerFine
                : prev == Role::CellTilt ? Role::CellTiltFine
                : prev == Role::CellZoom ? Role::CellZoomFine
                                         : Role::CellUnused;
            break;
        }
        default: break;
        }
        roles.push_back(r);
    }
    return roles;
}

std::vector<DmxLightBar::Role> DmxLightBar::FixtureRoles(const std::string& letters) {
    std::vector<Role> roles;
    roles.reserve(letters.size());
    for (char letter : letters) {
        Role r = Role::Unused;
        switch (letter) {
        case 'D': r = Role::Dimmer; break;
        case 'S': r = Role::Shutter; break;
        case 'T': r = Role::Tilt; break;
        case 'Z': r = Role::Zoom; break;
        case 'F': {
            const Role prev = roles.empty() ? Role::Unused : roles.back();
            r = prev == Role::Dimmer ? Role::DimmerFine
                : prev == Role::Tilt ? Role::TiltFine
                : prev == Role::Zoom ? Role::ZoomFine
                                     : Role::Unused;
            break;
        }
        default: break;
        }
        roles.push_back(r);
    }
    return roles;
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
    case Role::CellDimmerFine: return "Dimmer Fine";
    case Role::CellStrobe: return "Strobe";
    case Role::CellTilt: return "Tilt";
    case Role::CellTiltFine: return "Tilt Fine";
    case Role::CellZoom: return "Zoom";
    case Role::CellZoomFine: return "Zoom Fine";
    case Role::Dimmer: return "Dimmer";
    case Role::DimmerFine: return "Dimmer Fine";
    case Role::Shutter: return "Shutter";
    case Role::Tilt: return "Tilt";
    case Role::TiltFine: return "Tilt Fine";
    case Role::Zoom: return "Zoom";
    case Role::ZoomFine: return "Zoom Fine";
    case Role::CellUnused:
    case Role::Unused: return "";
    }
    return "";
}

void DmxLightBar::ChannelMapChanged() {
    _cellRoles = CellRoles(_cellChannels);
    _beforeRoles = FixtureRoles(_channelsBefore);
    _afterRoles = FixtureRoles(_channelsAfter);
    _updateNodeNames = true;
    _dmxChannelCount = ComputeChannelCount();
    _tiltStates.clear();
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

void DmxLightBar::SetTiltRange(int degrees) {
    _tiltRange = std::clamp(degrees, 0, 720);
}

void DmxLightBar::SetTiltTravelMs(int ms) {
    _tiltTravelMs = std::clamp(ms, 0, 60000);
}

void DmxLightBar::SetTiltHold(int v) {
    _tiltHold = std::clamp(v, 0, 255);
}

void DmxLightBar::SetZoomAt0(int degrees) {
    _zoomAt0 = std::clamp(degrees, 1, 120);
}

void DmxLightBar::SetZoomAt255(int degrees) {
    _zoomAt255 = std::clamp(degrees, 1, 120);
}

void DmxLightBar::SetZoomHold(int v) {
    _zoomHold = std::clamp(v, 0, 255);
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
    for (size_t i = 0; i < _beforeRoles.size(); ++i) {
        info[i] = { -1, _beforeRoles[i] };
    }
    for (int cell = 0; cell < GetNumCells(); ++cell) {
        for (int k = 0; k < (int)_cellRoles.size(); ++k) {
            info[GetCellChannel(cell, k)] = { cell, _cellRoles[k] };
        }
    }
    const size_t after = _channelsBefore.size() + (size_t)GetNumCells() * _cellChannels.size();
    for (size_t i = 0; i < _afterRoles.size(); ++i) {
        info[after + i] = { -1, _afterRoles[i] };
    }
    return info;
}

int DmxLightBar::GetFixtureChannel(Role role) const {
    for (size_t i = 0; i < _beforeRoles.size(); ++i) {
        if (_beforeRoles[i] == role) {
            return (int)i;
        }
    }
    const size_t after = _channelsBefore.size() + (size_t)GetNumCells() * _cellChannels.size();
    for (size_t i = 0; i < _afterRoles.size(); ++i) {
        if (_afterRoles[i] == role) {
            return (int)(after + i);
        }
    }
    return -1;
}

int DmxLightBar::CellLetter(Role role) const {
    for (size_t k = 0; k < _cellRoles.size(); ++k) {
        if (_cellRoles[k] == role) {
            return (int)k;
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
    for (int k = 0; k < (int)_cellRoles.size(); ++k) {
        const Role role = _cellRoles[k];
        if (role == Role::CellDimmer || role == Role::CellDimmerFine) {
            continue;
        }
        const int v = value(GetCellChannel(cell, k));
        const float f = (float)v;
        switch (role) {
        case Role::Red: r += f; break;
        case Role::Green: g += f; break;
        case Role::Blue: b += f; break;
        case Role::White: r += f; g += f; b += f; break;
        case Role::Amber: r += f; g += f * 0.75f; break;
        case Role::UV: r += f * 0.35f; b += f * 0.8f; break;
        case Role::CellStrobe: level *= shutter_ability->GetOpennessForValue(v, ms, frameMs); break;
        default: break;
        }
    }
    auto fraction = [&value](int coarse, int fine) {
        return fine >= 0 ? (float)((value(coarse) << 8) | value(fine)) / 65535.0f : (float)value(coarse) / 255.0f;
    };
    if (const int k = CellLetter(Role::CellDimmer); k >= 0) {
        const int fk = k + 1 < (int)_cellRoles.size() && _cellRoles[k + 1] == Role::CellDimmerFine ? k + 1 : -1;
        level *= fraction(GetCellChannel(cell, k), fk >= 0 ? GetCellChannel(cell, fk) : -1);
    }
    const int dim = GetFixtureChannel(Role::Dimmer);
    if (dim >= 0) {
        level *= fraction(dim, GetFixtureChannel(Role::DimmerFine));
    }
    const int shutter = GetFixtureChannel(Role::Shutter);
    if (shutter >= 0) {
        level *= shutter_ability->GetOpennessForValue(value(shutter), ms, frameMs);
    }
    auto byte = [level](float c) { return (uint8_t)std::clamp((int)std::lround(c * level), 0, 255); };
    return xlColor(byte(r), byte(g), byte(b));
}

float DmxLightBar::GetTiltFraction(int cell, const ChannelSource& value) const {
    int coarse = -1;
    int fine = -1;
    if (cell < 0) {
        coarse = GetFixtureChannel(Role::Tilt);
        fine = GetFixtureChannel(Role::TiltFine);
    } else if (const int k = CellLetter(Role::CellTilt); k >= 0) {
        coarse = GetCellChannel(cell, k);
        if (k + 1 < (int)_cellRoles.size() && _cellRoles[k + 1] == Role::CellTiltFine) {
            fine = GetCellChannel(cell, k + 1);
        }
    }
    if (coarse < 0) {
        return 0.5f;
    }
    return fine >= 0 ? (float)((value(coarse) << 8) | value(fine)) / 65535.0f : (float)value(coarse) / 255.0f;
}

float DmxLightBar::GetBeamAngle(int cell, const ChannelSource& value) const {
    int coarse = -1;
    int fine = -1;
    if (const int k = CellLetter(Role::CellZoom); k >= 0 && cell >= 0) {
        coarse = GetCellChannel(cell, k);
        if (k + 1 < (int)_cellRoles.size() && _cellRoles[k + 1] == Role::CellZoomFine) {
            fine = GetCellChannel(cell, k + 1);
        }
    } else {
        coarse = GetFixtureChannel(Role::Zoom);
        fine = GetFixtureChannel(Role::ZoomFine);
    }
    if (coarse < 0) {
        return std::clamp(beam_ability->GetBeamWidth(), 1.0f, 120.0f);
    }
    const float f = fine >= 0 ? (float)((value(coarse) << 8) | value(fine)) / 65535.0f : (float)value(coarse) / 255.0f;
    return (float)_zoomAt0 + ((float)_zoomAt255 - (float)_zoomAt0) * f;
}

std::vector<ServoTimingIssue> DmxLightBar::CheckOutputTiming(int numFrames, int frameMs,
                                                             const std::function<int(int frame, int ch)>& channel) const {
    std::vector<ServoTimingIssue> issues;
    if (_tiltTravelMs <= 0 || numFrames <= 0 || frameMs <= 0 || (!HasTilt() && !HasCellTilt())) {
        return issues;
    }
    const float rate = 1.0f / (float)_tiltTravelMs;
    auto lagTimes = [&](int cell) {
        ServoTrack t;
        t.target.resize((size_t)numFrames);
        t.position.resize((size_t)numFrames);
        for (int f = 0; f < numFrames; ++f) {
            const float target = GetTiltFraction(cell, [&channel, f](int ch) { return channel(f, ch); });
            t.target[(size_t)f] = target;
            t.position[(size_t)f] = f == 0 ? target : ServoStep(t.position[(size_t)f - 1], target, rate, rate, (double)frameMs);
        }
        return TravelLagTimes(t, frameMs);
    };
    if (HasTilt()) {
        const auto times = lagTimes(-1);
        if (!times.empty()) {
            issues.push_back({ fmt::format("    WARN: Light bar '{}' tilt: {}", GetName(), TravelLagMessage(_tiltTravelMs, times)), times.front() });
        }
    }
    if (HasCellTilt()) {
        // One line for all the cells: they usually move together.
        std::vector<int> all;
        int cells = 0;
        for (int cell = 0; cell < GetNumCells(); ++cell) {
            const auto times = lagTimes(cell);
            if (!times.empty()) {
                ++cells;
                all.insert(all.end(), times.begin(), times.end());
            }
        }
        if (!all.empty()) {
            std::sort(all.begin(), all.end());
            issues.push_back({ fmt::format("    WARN: Light bar '{}' cell tilt ({} of {} cells): {}", GetName(), cells, GetNumCells(),
                                           TravelLagMessage(_tiltTravelMs, all)),
                               all.front() });
        }
    }
    return issues;
}

int DmxLightBar::NodeValue(int ch) const {
    if (ch < 0 || ch >= (int)Nodes.size()) {
        return 0;
    }
    xlColor c;
    Nodes[ch]->GetColor(c);
    return (int)c.red;
}

const std::vector<float>& DmxLightBar::AdvanceTilt(const std::string& preview, int64_t ms) {
    TiltState& st = _tiltStates[preview];
    const size_t axes = 1 + (size_t)GetNumCells();
    if (st.travel.size() != axes) {
        st.travel.assign(axes, ServoTravel());
        st.fraction.assign(axes, 0.5f);
    }
    const float rate = _tiltTravelMs > 0 ? 1.0f / (float)_tiltTravelMs : 0.0f;
    const ChannelSource value = [this](int ch) { return NodeValue(ch); };
    if (HasTilt()) {
        st.fraction[0] = st.travel[0].Advance(ms, GetTiltFraction(-1, value), rate, rate);
    }
    if (HasCellTilt()) {
        for (int cell = 0; cell < GetNumCells(); ++cell) {
            st.fraction[(size_t)cell + 1] = st.travel[(size_t)cell + 1].Advance(ms, GetTiltFraction(cell, value), rate, rate);
        }
    }
    return st.fraction;
}

std::vector<float> DmxLightBar::LastTilt(const std::string& preview) const {
    const size_t axes = 1 + (size_t)GetNumCells();
    auto it = _tiltStates.find(preview);
    if (_tiltTravelMs > 0 && it != _tiltStates.end() && it->second.fraction.size() == axes) {
        return it->second.fraction;
    }
    const ChannelSource value = [this](int ch) { return NodeValue(ch); };
    std::vector<float> f(axes, 0.5f);
    f[0] = GetTiltFraction(-1, value);
    if (HasCellTilt()) {
        for (int cell = 0; cell < GetNumCells(); ++cell) {
            f[(size_t)cell + 1] = GetTiltFraction(cell, value);
        }
    }
    return f;
}

int64_t DmxLightBar::GetPreviewMemoryMs() const {
    return HasTilt() || HasCellTilt() ? _tiltTravelMs : 0;
}

void DmxLightBar::AdvancePreviewState(IModelPreview* preview) {
    if (preview == nullptr || (!HasTilt() && !HasCellTilt())) {
        return;
    }
    AdvanceTilt(preview->getName(), (int64_t)preview->getCurrentFrameTime());
}

std::vector<std::string> DmxLightBar::GetMotionParts() const {
    if (HasTilt()) {
        return { "Tilt" };
    }
    return {};
}

namespace {
// A tilt of `degrees` (up is positive) about the fixture's long (x) axis.
glm::mat3 TiltMatrix(float degrees) {
    return glm::mat3(glm::rotate(glm::mat4(1.0f), glm::radians(-degrees), glm::vec3(1.0f, 0.0f, 0.0f)));
}
} // namespace

void DmxLightBar::AppendPreviewReach(std::vector<glm::vec3>& local) const {
    if (beam_ability->GetBeamLength() <= 0.0f) {
        return;
    }
    // As DrawModel draws the beams: in the fixture's real proportions.
    const float sx = std::max(0.0001f, std::abs(screenLocation.GetScaleX()));
    const float sy = std::max(0.0001f, std::abs(screenLocation.GetScaleY()));
    const float sz = std::max(0.0001f, std::abs(screenLocation.GetScaleZ()));
    const float length = beam_ability->GetBeamLength() * std::max(sx, sy);
    const float lensZ = 0.01f * std::max(sx, sy) / sz;
    const float half = HasTilt() || HasCellTilt() ? std::min(180.0f, (float)_tiltRange / 2.0f) : 0.0f;
    for (float deg = -half;; deg = std::min(half, deg + 15.0f)) {
        const glm::vec3 r = TiltMatrix(deg) * glm::vec3(0.0f, 0.0f, length);
        for (float x : { -0.5f, 0.5f }) {
            for (float y : { -0.5f, 0.5f }) {
                local.emplace_back(x, y + r.y / sy, lensZ + r.z / sz);
            }
        }
        if (deg >= half) {
            break;
        }
    }
}

bool DmxLightBar::GetPartLocalMotion(int index, bool is_3d, const std::string& preview, glm::mat4& motion) const {
    if (index != 0 || !HasTilt()) {
        return false;
    }
    // The tilt is a rotation in the fixture's real proportions; the model's
    // unit box is scaled from them.
    const glm::vec3 scale(std::max(0.0001f, std::abs(screenLocation.GetScaleX())), std::max(0.0001f, std::abs(screenLocation.GetScaleY())),
                          std::max(0.0001f, std::abs(screenLocation.GetScaleZ())));
    const glm::mat4 rot(TiltMatrix(TiltDegrees(LastTilt(preview)[0])));
    motion = glm::scale(glm::mat4(1.0f), 1.0f / scale) * rot * glm::scale(glm::mat4(1.0f), scale);
    return true;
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

// The cell jobs that get a default submodel.
static constexpr DmxLightBar::Role kSubModelRoles[] = { DmxLightBar::Role::White, DmxLightBar::Role::Amber, DmxLightBar::Role::UV,
                                                        DmxLightBar::Role::CellStrobe };

std::vector<Model::DefaultSubModel> DmxLightBar::GetDefaultSubModels() const {
    std::vector<DefaultSubModel> res;
    const bool hasColor = _cellChannels.find_first_of("RGB") != std::string::npos;
    for (Role role : kSubModelRoles) {
        const int letter = CellLetter(role);
        if (letter < 0 || (role == Role::White && !hasColor)) {
            continue;
        }
        std::vector<std::vector<int>> rows(_rows, std::vector<int>(_columns, 0));
        for (int cell = 0; cell < GetNumCells(); ++cell) {
            int col = 0;
            int row = 0;
            GetCellPosition(cell, col, row);
            rows[row][col] = GetCellChannel(cell, letter) + 1;
        }
        DefaultSubModel d{ RoleName(role), {} };
        for (const auto& r : rows) {
            std::string line;
            for (int n : r) {
                line += (line.empty() ? "" : ",") + std::to_string(n);
            }
            d.lines.push_back(NodeUtils::CompressNodes(line));
        }
        res.push_back(std::move(d));
    }
    return res;
}

std::vector<DmxChannelNode::Kind> DmxLightBar::GetSubModelChannelKinds() const {
    using Kind = DmxChannelNode::Kind;
    std::vector<Kind> kinds;
    for (const auto& ci : GetChannelInfo()) {
        kinds.push_back(ci.role == Role::Red ? Kind::Red : ci.role == Role::Green ? Kind::Green : ci.role == Role::Blue ? Kind::Blue : Kind::Level);
    }
    return kinds;
}

std::list<std::string> DmxLightBar::CheckModelSettings() {
    std::list<std::string> res;
    // A default submodel left behind by a change to the cells drives whatever channels are there now.
    const auto info = GetChannelInfo();
    for (Role role : kSubModelRoles) {
        const auto* sm = dynamic_cast<const SubModel*>(GetSubModel(RoleName(role)));
        if (sm == nullptr) {
            continue;
        }
        for (const auto& [node, idx] : sm->GetNodeIndexMap()) {
            if (node >= 0 && node < (int)info.size() && info[node].role != role) {
                res.push_back(fmt::format("    WARN: Light bar '{}' submodel '{}' holds channel {}, which is not a {} channel. Fix or delete the submodel after changing the cells.",
                                          GetName(), sm->GetName(), node + 1, RoleName(role)));
                break;
            }
        }
    }
    if (ComputeChannelCount() > 512) {
        res.push_back(fmt::format("    WARN: Light bar '{}' uses {} channels, more than one DMX universe. Make sure the controller output it is on can carry them all.", GetName(), ComputeChannelCount()));
    }
    if (GetFixtureChannel(Role::Dimmer) >= 0 && _dimmerLevel == 0) {
        res.push_back(fmt::format("    WARN: Light bar '{}' holds its master dimmer at 0 for pixel effects, so they leave it dark.", GetName()));
    }
    auto strayFine = [](const std::string& letters, const std::vector<Role>& roles, Role unused) {
        for (size_t i = 0; i < letters.size() && i < roles.size(); ++i) {
            if (letters[i] == 'F' && roles[i] == unused) {
                return true;
            }
        }
        return false;
    };
    if (strayFine(_channelsBefore, _beforeRoles, Role::Unused) || strayFine(_channelsAfter, _afterRoles, Role::Unused) ||
        strayFine(_cellChannels, _cellRoles, Role::CellUnused)) {
        res.push_back(fmt::format("    WARN: Light bar '{}' has a fine channel (F) that doesn't follow a D, T or Z, so it is left at 0.", GetName()));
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
            case Role::CellDimmerFine:
                kind = Kind::Constant;
                value = 255;
                break;
            case Role::Tilt:
            case Role::CellTilt:
                kind = Kind::Constant;
                value = (uint8_t)_tiltHold;
                break;
            case Role::Zoom:
            case Role::CellZoom:
                kind = Kind::Constant;
                value = (uint8_t)_zoomHold;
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
    if (type == SFX_CHANNELS_BUFFER_STYLE) {
        // The raw channels, one pixel each.
        BufferWi = (int)GetNodeCount();
        BufferHi = 1;
        for (int cur = 0; cur < BufferWi; ++cur) {
            newNodes.push_back(NodeBaseClassPtr(Nodes[(size_t)cur]->clone()));
            for (auto& coord : newNodes.back()->Coords) {
                coord.bufX = cur;
                coord.bufY = 0;
            }
        }
        return;
    }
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

SfxHeadInfo DmxLightBar::GetSfxHeadInfo(int head) const {
    SfxHeadInfo info;
    if (head < 0 || head >= GetNumCells()) {
        return info;
    }
    info.variable = true;
    info.lightOutput = true;
    info.hasLights = _cellChannels.find_first_of("RGB") != std::string::npos;
    info.hasTilt = HasCellTilt() || HasTilt();
    info.hasStrobe = shutter_ability->HasStrobe() && (CellLetter(Role::CellStrobe) >= 0 || GetFixtureChannel(Role::Shutter) >= 0);
    if (_maxFlashRate > 0) {
        info.strobeMaxHz = (float)_maxFlashRate;
        // A cell switched on and off is a flash too.
        info.output.minCycleMs = (1000 + _maxFlashRate - 1) / _maxFlashRate;
    }
    float cx = 0.0f;
    float cy = 0.0f;
    GetCellCenter(head, cx, cy);
    info.mx = cx;
    const glm::vec3 off = screenLocation.GetRotationQuat() * glm::vec3(cx * screenLocation.GetScaleX(), cy * screenLocation.GetScaleY(), 0.0f);
    info.x = screenLocation.GetWorldPos_X() + off.x;
    info.y = screenLocation.GetWorldPos_Y() + off.y;
    info.z = screenLocation.GetWorldPos_Z() + off.z;
    return info;
}

void DmxLightBar::WriteSfxHead(int head, const SfxHeadCommand& cmd, const SfxChannelSetter& set) const {
    if (head < 0 || head >= GetNumCells()) {
        return;
    }
    const float level = std::clamp(cmd.level, 0.0f, 1.0f);
    const int level16 = (int)std::lround(level * 65535.0f);
    const bool hasColor = _cellChannels.find_first_of("RGB") != std::string::npos;
    const bool hasCellDimmer = CellLetter(Role::CellDimmer) >= 0;
    // Without a dimmer of its own the cell's colour carries the level.
    const float dim = hasCellDimmer ? (level > 0.0f ? 1.0f : 0.0f) : level;
    const float hz = _maxFlashRate > 0 ? std::min(cmd.strobeHz, (float)_maxFlashRate) : cmd.strobeHz;
    const int strobe = hz > 0.0f ? shutter_ability->GetStrobeValue(hz) : -1;
    const int shutter = strobe >= 0 ? std::clamp(strobe, 0, 255) : GetPixelShutterValue();
    const bool cellStrobe = CellLetter(Role::CellStrobe) >= 0;
    // The shutter the cells share flashes for whichever cell asks.
    const float sharedHz = _maxFlashRate > 0 ? std::min(cmd.sharedStrobeHz, (float)_maxFlashRate) : cmd.sharedStrobeHz;
    const int sharedStrobe = sharedHz > 0.0f ? shutter_ability->GetStrobeValue(sharedHz) : -1;
    const int sharedShutter = sharedStrobe >= 0 ? std::clamp(sharedStrobe, 0, 255) : GetPixelShutterValue();
    const int tilt16 = cmd.aimed ? (int)std::lround(std::clamp(cmd.tilt, 0.0f, 1.0f) * 65535.0f) : _tiltHold * 257;
    auto put = [&](int ch, int value) {
        if (ch >= 0) {
            set(ch, (uint8_t)std::clamp(value, 0, 255));
        }
    };
    auto shade = [&](uint8_t c) { return (int)std::lround((float)c * dim); };
    // With the lights left to another layer, a cell whose colour is its
    // level would do nothing: it shows the level in white.
    const bool lights = cmd.lights || !hasCellDimmer;
    const xlColor color = cmd.lights ? cmd.color : xlWHITE;
    for (int k = 0; k < (int)_cellRoles.size(); ++k) {
        const int ch = GetCellChannel(head, k);
        switch (_cellRoles[k]) {
        case Role::Red:
            if (lights) {
                put(ch, shade(color.red));
            }
            break;
        case Role::Green:
            if (lights) {
                put(ch, shade(color.green));
            }
            break;
        case Role::Blue:
            if (lights) {
                put(ch, shade(color.blue));
            }
            break;
        case Role::White:
        case Role::Amber:
        case Role::UV:
            // A cell with no colour of its own is lit by these.
            if (!hasColor) {
                put(ch, shade(255));
            }
            break;
        case Role::CellDimmer: put(ch, level16 >> 8); break;
        case Role::CellDimmerFine: put(ch, level16 & 0xFF); break;
        case Role::CellStrobe: put(ch, shutter); break;
        case Role::CellTilt: put(ch, tilt16 >> 8); break;
        case Role::CellTiltFine: put(ch, tilt16 & 0xFF); break;
        case Role::CellZoom: put(ch, _zoomHold); break;
        default: break;
        }
    }
    // The fixture-wide channels, the same from every cell; a tilt there
    // takes the last cell's.
    const auto before = (int)_beforeRoles.size();
    const int afterAt = ComputeChannelCount() - (int)_afterRoles.size();
    auto fixture = [&](Role role, int ch) {
        switch (role) {
        case Role::Dimmer: put(ch, _dimmerLevel); break;
        case Role::DimmerFine: put(ch, _dimmerLevel == 255 ? 255 : 0); break;
        case Role::Shutter: put(ch, cellStrobe ? GetPixelShutterValue() : sharedShutter); break;
        case Role::Tilt: put(ch, tilt16 >> 8); break;
        case Role::TiltFine: put(ch, tilt16 & 0xFF); break;
        case Role::Zoom: put(ch, _zoomHold); break;
        default: break;
        }
    };
    for (int i = 0; i < before; ++i) {
        fixture(_beforeRoles[(size_t)i], i);
    }
    for (int i = 0; i < (int)_afterRoles.size(); ++i) {
        fixture(_afterRoles[(size_t)i], afterAt + i);
    }
    // Fixed values are what the fixture needs to listen at all.
    for (const auto& p : preset_ability->GetPresetSettings()) {
        if (p.DMXChannel != 0) {
            put((int)p.DMXChannel - 1, p.DMXValue);
        }
    }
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

    // Lenses stay round when the box is not square: their radius is in the
    // fixture's real units, divided back by each axis's scale when drawn.
    const float sx = std::max(0.0001f, std::abs(screenLocation.GetScaleX()));
    const float sy = std::max(0.0001f, std::abs(screenLocation.GetScaleY()));
    const float sz = std::max(0.0001f, std::abs(screenLocation.GetScaleZ()));
    const float radius = 0.38f * std::min(sx / (float)_columns, sy / (float)_rows);
    // Lenses stand a little proud of the housing (1% of the fixture's size)
    // so they don't fight it for depth in 3D.
    const float lensZ = 0.01f * std::max(sx, sy) / sz;

    const uint32_t ms = preview->getCurrentFrameTime();
    const ChannelSource value = [this](int ch) { return NodeValue(ch); };

    const int cells = GetNumCells();
    std::vector<xlColor> lights(cells, xlBLACK);
    if (active) {
        for (int cell = 0; cell < cells; ++cell) {
            lights[cell] = GetCellLight(cell, value, ms, 0);
        }
    }

    // Tilts are rotations in the fixture's real proportions: points are
    // worked out in those units, turned, and divided back into the unit box.
    // The layout shows the rest pose (straight out of the front).
    std::vector<float> tilt(1 + (size_t)cells, 0.5f);
    if (active && (HasTilt() || HasCellTilt())) {
        tilt = AdvanceTilt(preview->getName(), (int64_t)ms);
    }
    const glm::vec3 scale(sx, sy, sz);
    const glm::mat3 fixtureTilt = TiltMatrix(HasTilt() ? TiltDegrees(tilt[0]) : 0.0f);
    auto put = [&](const glm::vec3& p) { return (fixtureTilt * p) / scale; };
    auto cellTilt = [&](int cell) { return TiltMatrix(HasCellTilt() ? TiltDegrees(tilt[(size_t)cell + 1]) : 0.0f); };
    auto cellCenter = [&](int cell) {
        float cx = 0.0f;
        float cy = 0.0f;
        GetCellCenter(cell, cx, cy);
        return glm::vec3(cx * sx, cy * sy, lensZ * sz);
    };

    const glm::vec3 corner[4] = { put({ -0.5f * sx, -0.5f * sy, 0.0f }), put({ 0.5f * sx, -0.5f * sy, 0.0f }),
                                  put({ 0.5f * sx, 0.5f * sy, 0.0f }), put({ -0.5f * sx, 0.5f * sy, 0.0f }) };
    const int triStart = vac->getCount();
    for (int i : { 0, 1, 2, 0, 2, 3 }) {
        vac->AddVertex(corner[i].x, corner[i].y, corner[i].z, housing);
    }
    constexpr int segs = 20;
    for (int cell = 0; cell < cells; ++cell) {
        const glm::vec3 center = cellCenter(cell);
        const glm::mat3 turn = cellTilt(cell);
        xlColor c = idle;
        if (active) {
            c = lights[cell];
            // an unlit lens still shows as a lens
            c.red = std::max<uint8_t>(c.red, 22);
            c.green = std::max<uint8_t>(c.green, 22);
            c.blue = std::max<uint8_t>(c.blue, 24);
        }
        const glm::vec3 mid = put(center);
        for (int s = 0; s < segs; ++s) {
            const float a0 = 2.0f * kPi * (float)s / (float)segs;
            const float a1 = 2.0f * kPi * (float)(s + 1) / (float)segs;
            const glm::vec3 p0 = put(center + turn * glm::vec3(radius * std::cos(a0), radius * std::sin(a0), 0.0f));
            const glm::vec3 p1 = put(center + turn * glm::vec3(radius * std::cos(a1), radius * std::sin(a1), 0.0f));
            vac->AddVertex(mid.x, mid.y, mid.z, c);
            vac->AddVertex(p0.x, p0.y, p0.z, c);
            vac->AddVertex(p1.x, p1.y, p1.z, c);
        }
    }
    const int triEnd = vac->getCount();
    const int lineStart = vac->getCount();
    for (int i = 0; i < 4; ++i) {
        const glm::vec3& a = corner[i];
        const glm::vec3& b = corner[(i + 1) % 4];
        vac->AddVertex(a.x, a.y, a.z, edge);
        vac->AddVertex(b.x, b.y, b.z, edge);
    }
    const int lineEnd = vac->getCount();
    sprogram->addStep([=](xlGraphicsContext* ctx) {
        ctx->drawTriangles(vac, triStart, triEnd - triStart);
        ctx->drawLines(vac, lineStart, lineEnd - lineStart);
    });

    if (!active || !is3d || beam_ability->GetBeamLength() <= 0.0f) {
        return;
    }
    // A short beam out of the front of each lit cell.
    const float length = beam_ability->GetBeamLength() * std::max(sx, sy);
    const int bStart = tvac->getCount();
    for (int cell = 0; cell < cells; ++cell) {
        const xlColor& c = lights[cell];
        if (c.red == 0 && c.green == 0 && c.blue == 0) {
            continue;
        }
        const glm::vec3 center = cellCenter(cell);
        const glm::mat3 turn = cellTilt(cell);
        const float angle = std::clamp(GetBeamAngle(cell, value), 1.0f, 120.0f);
        DmxBeamRenderer::AddCone(tvac, c, length, angle, 0.5f, [=](const glm::vec3& p) {
            return put(center + turn * glm::vec3(p.y, p.z, p.x));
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
