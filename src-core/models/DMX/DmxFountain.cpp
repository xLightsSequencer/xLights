/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "DmxFountain.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <map>

#include <spdlog/fmt/fmt.h>

#include "../../graphics/xlGraphicsAccumulators.h"
#include "../../utils/NodeUtils.h"
#include "../SubModel.h"

namespace {
constexpr float kPi = 3.14159265358979f;

// A default submodel's job: the channels it stacks, one line each.
struct SubModelJob {
    const char* name;
    std::vector<DmxEmitter::ChannelRole> roles;
};
const std::vector<SubModelJob>& SubModelJobs() {
    using R = DmxEmitter::ChannelRole;
    // White is apart from Lights: a submodel's white channel takes a pixel's
    // brightness, so in Lights it would wash out every colour.
    static const std::vector<SubModelJob> jobs = {
        { "Pumps", { R::Height, R::HeightFine } },
        { "Valves", { R::Gate } },
        { "Lights", { R::Red, R::Green, R::Blue } },
        { "White", { R::White } },
    };
    return jobs;
}
constexpr const char* kRegionNames[] = { "Perimeter", "Center", "Front", "Back", "Left", "Right" };
} // namespace

DmxFountain::DmxFountain(const ModelManager& manager) :
    DmxEmitter(manager, 1, 3.0f, 1000, 4.0f) {
    DisplayAs = DisplayAsType::DmxFountain;
    _dmxChannelCount = ComputeChannelCount();
}

DmxFountain::~DmxFountain() {
}

void DmxFountain::SetHasValve(bool b) {
    if (b != _hasValve) {
        _hasValve = b;
        ChannelMapChanged();
    }
}

void DmxFountain::SetMinValveCycleMs(int ms) {
    _minValveCycleMs = std::clamp(ms, 0, 10000);
}

void DmxFountain::SetMinPumpRestartS(int s) {
    _minPumpRestartS = std::clamp(s, 0, 600);
}

void DmxFountain::SetFallResponseMs(int ms) {
    _fallResponseMs = std::clamp(ms, 0, 30000);
}

void DmxFountain::SetInstantRise(float f) {
    _instantRise = std::clamp(f, 0.0f, 1.0f);
}

void DmxFountain::SetPumpDelayMs(int ms) {
    _pumpDelayMs = std::clamp(ms, 0, 5000);
}

void DmxFountain::SetCenterMaxHeight(float m) {
    _centerMaxHeightM = m <= 0.0f ? 0.0f : std::clamp(m, 0.1f, 200.0f);
}

float DmxFountain::GetHeadMaxHeight(int head) const {
    return IsCenterHead(head) && _centerMaxHeightM > 0.0f ? _centerMaxHeightM : _maxHeightM;
}

float DmxFountain::GetBoxHeight() const {
    return _arrangement == Arrangement::RingCenter && _numHeads > 1 ? std::max(_maxHeightM, _centerMaxHeightM) : _maxHeightM;
}

EmitterPhysics::Vec3 DmxFountain::TrajectoryAt(const EmitterPhysics::Vec3& velocity, float ageS) const {
    return EmitterPhysics::QuadPositionAt(velocity, GetWaterDrag(), ageS);
}

float DmxFountain::LaunchSpeedFor(float heightM) const {
    return EmitterPhysics::QuadLaunchSpeed(heightM, GetWaterDrag());
}

float DmxFountain::FlightTimeFor(float vy) const {
    return EmitterPhysics::QuadFlightTime(vy, GetWaterDrag());
}

EmitterSlew DmxFountain::HistoryResponses() const {
    EmitterSlew s = DmxEmitter::HistoryResponses();
    s.fall[kAxisHeight] = (float)_fallResponseMs;
    s.jump[kAxisHeight] = _instantRise;
    return s;
}

int DmxFountain::BurstDrops(float closing) {
    return std::clamp((int)(closing * 5.0f), 6, 48);
}

bool DmxFountain::BurstDropOffset(const JetCollisions::Burst& b, int d, float ageS, float drag, EmitterPhysics::Vec3& out) {
    using namespace EmitterPhysics;
    if (ageS < 0.0f || ageS >= kBurstS) {
        return false;
    }
    // Thrown out all round and a little up, faster the harder they met.
    const float r1 = Hash01(0xB0, b.id, d * 3);
    const float r2 = Hash01(0xB0, b.id, d * 3 + 1);
    const float r3 = Hash01(0xB0, b.id, d * 3 + 2);
    const float out01 = 0.3f + 0.7f * r1;
    const float h = 0.35f * b.closing * out01;
    const float psi = 2.0f * kPi * r2;
    const Vec3 v{ h * std::cos(psi), 0.3f * b.closing * r3, h * std::sin(psi) };
    out = QuadPositionAt(v, drag, ageS);
    return b.heightM + out.y > 0.0f;
}

void DmxFountain::AfterHistoriesAdvanced(PreviewState& st, int64_t now, bool reset) {
    using EmitterPhysics::Vec3;
    const int64_t keepMs = GetPreviewMemoryMs();
    const int64_t k1 = (int64_t)std::floor((double)now / kEmitIntervalMs);
    const int64_t first = (int64_t)std::ceil((double)(now - keepMs) / kEmitIntervalMs);
    // A seek, a new head count or a jump past the remembered time starts the
    // trackers over from the history, which a seek rebuilt as steady.
    if (reset || (int)st.collisions.size() != _numHeads || st.collisionsTo == std::numeric_limits<int64_t>::min() ||
        st.collisionsTo < first - 1 || st.collisionsTo > k1) {
        st.collisions.assign(_numHeads, JetCollisions());
        st.bursts.assign(_numHeads, {});
        st.meets.assign(_numHeads, {});
        st.pendingMeets.assign(_numHeads, {});
        st.crossings.clear();
        st.collisionsTo = first - 1;
    }
    const EmitterSlew slew = HistoryResponses();
    const float drag = GetWaterDrag();
    const float sprayHalf = EmitterPhysics::SprayHalfAngle(_sprayAngle);
    // What leaves head i at t (ms): its launch velocity, aim and colour.
    auto launch = [&](int i, double t, Vec3& vel, Vec3& dir, xlColor& color) {
        EmitterAxes cmd;
        bool enabled = false;
        if (!st.heads[i].StateAt(t - (double)_pumpDelayMs, slew, cmd, enabled, color) || !enabled || cmd[kAxisHeight] < 0.002f) {
            return false;
        }
        dir = GetAimDirection(i, cmd[kAxisPan], cmd[kAxisTilt]);
        const float v0 = LaunchSpeedFor(cmd[kAxisHeight] * GetHeadMaxHeight(i));
        vel = { dir.x * v0, dir.y * v0, dir.z * v0 };
        return true;
    };
    std::vector<Vec3> nozzle(_numHeads);
    for (int i = 0; i < _numHeads; ++i) {
        nozzle[i] = GetHeadPositionMetres(i);
    }
    auto q = [](float v) { return (int32_t)std::lround(v * 64.0f); };
    if (st.crossings.size() > 8192) {
        st.crossings.clear();
    }
    std::vector<Vec3> vel(_numHeads), dir(_numHeads);
    std::vector<xlColor> color(_numHeads);
    std::vector<char> on(_numHeads);
    for (int64_t k = st.collisionsTo + 1; k <= k1; ++k) {
        const double t = (double)(k * kEmitIntervalMs);
        for (int i = 0; i < _numHeads; ++i) {
            on[i] = launch(i, t, vel[i], dir[i], color[i]);
            if (!on[i]) {
                dir[i] = { 0.0f, 1.0f, 0.0f };
            }
        }
        for (int i = 0; i < _numHeads; ++i) {
            if (_splash) {
                st.collisions[i].Step(t / 1000.0, on[i] ? vel[i].y : 0.0f, drag);
                for (const auto& b : st.collisions[i].TakeBursts()) {
                    st.bursts[i].push_back({ b, color[i], dir[i] });
                }
            }
            if (!on[i]) {
                continue;
            }
            // Other jets this water's path crosses, if they keep firing as
            // they are now.
            PreviewState::PendingMeet pm;
            pm.index = k;
            pm.vel = vel[i];
            for (int j = 0; j < _numHeads; ++j) {
                if (j == i || !on[j]) {
                    continue;
                }
                const Vec3 b{ nozzle[j].x - nozzle[i].x, 0.0f, nozzle[j].z - nozzle[i].z };
                const std::array<int32_t, 8> key{ q(vel[i].x), q(vel[i].y), q(vel[i].z), q(b.x), q(b.z), q(vel[j].x), q(vel[j].y), q(vel[j].z) };
                auto it = st.crossings.find(key);
                if (it == st.crossings.end()) {
                    EmitterPhysics::JetMeeting m;
                    std::optional<EmitterPhysics::JetMeeting> found;
                    if (EmitterPhysics::FindJetMeeting(vel[i], b, vel[j], drag, sprayHalf, m)) {
                        found = m;
                    }
                    it = st.crossings.emplace(key, found).first;
                }
                if (it->second) {
                    pm.candidates.push_back({ j, *it->second, vel[j] });
                }
            }
            if (!pm.candidates.empty()) {
                std::sort(pm.candidates.begin(), pm.candidates.end(), [](const auto& a, const auto& b) { return a.meeting.aS < b.meeting.aS; });
                st.pendingMeets[i].push_back(std::move(pm));
            }
        }
    }
    st.collisionsTo = std::max(st.collisionsTo, k1);

    // Settle the meetings whose water has got there: they happen if the
    // other jet was firing as assumed when its water had to leave. The water
    // of every jet meeting there together carries on with their average
    // velocity (equal flows), so jets from all sides cancel and fall.
    for (int i = 0; i < _numHeads; ++i) {
        auto& pending = st.pendingMeets[i];
        for (auto& pm : pending) {
            const double t = (double)(pm.index * kEmitIntervalMs);
            if (t + pm.candidates.front().meeting.aS * 1000.0 > (double)now) {
                continue;
            }
            EmitterPhysics::MergedMeet mm;
            const auto otherLaunch = [&](int other, float offsetS, Vec3& v) {
                Vec3 d;
                xlColor c;
                return launch(other, std::min((double)now, t + (double)offsetS * 1000.0), v, d, c);
            };
            if (EmitterPhysics::SettleMeeting(pm.vel, pm.candidates, drag, otherLaunch, mm)) {
                st.meets[i][pm.index] = { mm.tS, mm.at, mm.vel, mm.closing, mm.axis };
            }
            pm.index = std::numeric_limits<int64_t>::min(); // settled
        }
        pending.erase(std::remove_if(pending.begin(), pending.end(), [&](const auto& pm) {
                          return pm.index == std::numeric_limits<int64_t>::min() || pm.index < first;
                      }),
                      pending.end());
        auto& meets = st.meets[i];
        meets.erase(meets.begin(), meets.lower_bound(first));
    }
    for (auto& list : st.bursts) {
        list.erase(std::remove_if(list.begin(), list.end(), [&](const HeadBurst& hb) {
                       return (double)now / 1000.0 - hb.burst.tS >= kBurstS;
                   }),
                   list.end());
    }
}

void DmxFountain::EmitHeadExtras(const PreviewState& st, const Emission& base, int64_t now, xlVertexColorAccumulator* tvac) const {
    if (!_splash || base.head >= (int)st.bursts.size()) {
        return;
    }
    const float drag = GetWaterDrag();
    for (const auto& hb : st.bursts[base.head]) {
        const float age = (float)((double)now / 1000.0 - hb.burst.tS);
        if (age < 0.0f || age >= kBurstS) {
            continue;
        }
        // The burst sits on the jet's axis at its height.
        const float along = hb.dir.y > 0.05f ? hb.burst.heightM / hb.dir.y : hb.burst.heightM;
        const EmitterPhysics::Vec3 at{ hb.dir.x * along, hb.burst.heightM, hb.dir.z * along };
        const float f = 1.0f - age / kBurstS;
        const xlColor c(hb.color.red, hb.color.green, hb.color.blue, (uint8_t)(230.0f * f));
        const int drops = BurstDrops(hb.burst.closing);
        for (int d = 0; d < drops; ++d) {
            EmitterPhysics::Vec3 off;
            if (!BurstDropOffset(hb.burst, d, age, drag, off)) {
                continue;
            }
            float x, y, z;
            ToUnitBox(base, { at.x + off.x, at.y + off.y, at.z + off.z }, x, y, z);
            tvac->AddVertex(x, y, z, c);
        }
    }
}

void DmxFountain::FindTimingEvents(int head, const std::vector<HeadState>& states, int frameMs, std::vector<TimingEvent>& out) const {
    // With a valve, the time from one opening to the next; without one,
    // how long the pump was off before it started again.
    const bool valve = _hasValve;
    const int64_t minGap = valve ? _minValveCycleMs : (int64_t)_minPumpRestartS * 1000;
    if (minGap <= 0) {
        return;
    }
    bool was = false;
    int lastOpen = -1;
    int lastStop = -1;
    for (size_t f = 0; f < states.size(); ++f) {
        const bool on = valve ? states[f].enabled : states[f].running;
        const int t = (int)f * frameMs;
        if (on && !was) {
            const int since = valve ? lastOpen : lastStop;
            if (since >= 0 && t - since < minGap) {
                out.push_back({ valve ? kValveCycle : kPumpCycle, head, t });
            }
            lastOpen = t;
        } else if (!on && was) {
            lastStop = t;
        }
        was = on;
    }
}

std::string DmxFountain::TimingRuleMessage(int rule) const {
    if (rule == kValveCycle) {
        return fmt::format("the valve opens again less than {} ms after it last opened. Switching a valve this fast causes water hammer and wears it out", _minValveCycleMs);
    }
    return fmt::format("the pump starts again less than {} s after it stopped. Restarting a pump this often overheats and wears it out; a valve channel is better for fast on/off", _minPumpRestartS);
}

void DmxFountain::SetColorMode(ColorMode m) {
    if (m != ColorMode::None && m != ColorMode::RGB && m != ColorMode::RGBW) {
        m = ColorMode::None;
    }
    if (m != _colorMode) {
        _colorMode = m;
        ChannelMapChanged();
    }
}

std::vector<DmxEmitter::ChannelGroup> DmxFountain::GetChannelGroups() const {
    std::vector<ChannelGroup> g;
    using R = ChannelRole;
    g.push_back(_height16Bit ? ChannelGroup{ { "Height", "-Height Fine" }, { R::Height, R::HeightFine } }
                             : ChannelGroup{ { "Height" }, { R::Height } });
    if (_hasValve) {
        g.push_back({ { "Valve" }, { R::Gate } });
    }
    AppendMotionGroups(g);
    if (_colorMode == ColorMode::RGB) {
        g.push_back({ { "Red", "Green", "Blue" }, { R::Red, R::Green, R::Blue } });
    } else if (_colorMode == ColorMode::RGBW) {
        g.push_back({ { "Red", "Green", "Blue", "White" }, { R::Red, R::Green, R::Blue, R::White } });
    }
    return g;
}

std::vector<DmxFountain::Region> DmxFountain::GetRegions() const {
    std::vector<Region> res;
    if (_numHeads <= 1) {
        return res;
    }
    if (_arrangement == Arrangement::RingCenter) {
        Region ring{ "Perimeter", {} };
        for (int h = 0; h < _numHeads - 1; ++h) {
            ring.heads.push_back(h);
        }
        res.push_back(std::move(ring));
        res.push_back({ "Center", { _numHeads - 1 } });
    } else if (_arrangement == Arrangement::Grid) {
        const int cols = GetGridColumns();
        const int rows = (_numHeads + cols - 1) / cols;
        auto rowSize = [&](int r) { return std::min(cols, _numHeads - r * cols); };
        // Round the edge from the front left: up the left side, along the
        // back, down the right side and back along the front.
        Region edge{ "Perimeter", {} };
        Region inner{ "Center", {} };
        for (int r = 0; r < rows - 1; ++r) {
            edge.heads.push_back(r * cols);
        }
        for (int c = 0; c < rowSize(rows - 1); ++c) {
            edge.heads.push_back((rows - 1) * cols + c);
        }
        for (int r = rows - 2; r >= 0 && cols > 1; --r) {
            edge.heads.push_back(r * cols + cols - 1);
        }
        for (int c = cols - 2; c > 0 && rows > 1; --c) {
            edge.heads.push_back(c);
        }
        for (int r = 1; r < rows - 1; ++r) {
            for (int c = 1; c < cols - 1; ++c) {
                inner.heads.push_back(r * cols + c);
            }
        }
        if (!inner.heads.empty()) {
            res.push_back(std::move(edge));
            res.push_back(std::move(inner));
        }
    } else if (_arrangement == Arrangement::Square) {
        // A corner nozzle is on both of its sides. Front and back run left to
        // right, left and right run front to back.
        struct Spot {
            int head;
            float x;
            float z;
        };
        std::vector<Spot> spots;
        float edge = 0.0f;
        for (int h = 0; h < _numHeads; ++h) {
            Spot s{ h, 0.0f, 0.0f };
            GetHeadPosition(h, s.x, s.z);
            edge = std::max({ edge, std::abs(s.x), std::abs(s.z) });
            spots.push_back(s);
        }
        edge -= 0.001f;
        auto side = [&](const char* name, auto on, auto along) {
            std::vector<Spot> in;
            std::copy_if(spots.begin(), spots.end(), std::back_inserter(in), on);
            std::stable_sort(in.begin(), in.end(), [&](const Spot& a, const Spot& b) { return along(a) < along(b); });
            Region r{ name, {} };
            for (const auto& s : in) {
                r.heads.push_back(s.head);
            }
            if (!r.heads.empty()) {
                res.push_back(std::move(r));
            }
        };
        side("Front", [&](const Spot& s) { return s.z >= edge; }, [](const Spot& s) { return s.x; });
        side("Back", [&](const Spot& s) { return s.z <= -edge; }, [](const Spot& s) { return s.x; });
        side("Left", [&](const Spot& s) { return s.x <= -edge; }, [](const Spot& s) { return -s.z; });
        side("Right", [&](const Spot& s) { return s.x >= edge; }, [](const Spot& s) { return -s.z; });
    }
    return res;
}

std::vector<Model::DefaultSubModel> DmxFountain::GetDefaultSubModels() const {
    std::vector<Region> regions = GetRegions();
    Region all;
    for (int h = 0; h < _numHeads; ++h) {
        all.heads.push_back(h);
    }
    regions.insert(regions.begin(), std::move(all));

    std::map<ChannelRole, std::vector<int>> channels; // by nozzle
    const auto info = GetChannelInfo();
    for (int ch = 0; ch < (int)info.size(); ++ch) {
        if (info[ch].head >= 0) {
            auto& c = channels[info[ch].role];
            c.resize(_numHeads, -1);
            c[info[ch].head] = ch;
        }
    }

    std::vector<DefaultSubModel> res;
    for (const auto& region : regions) {
        for (const auto& job : SubModelJobs()) {
            DefaultSubModel d{ region.name.empty() ? job.name : region.name + " " + job.name, {}, STACKED_STRANDS };
            for (ChannelRole role : job.roles) {
                const auto it = channels.find(role);
                if (it == channels.end()) {
                    continue;
                }
                std::string line;
                for (int h : region.heads) {
                    line += (line.empty() ? "" : ",") + std::to_string(it->second[h] + 1);
                }
                d.lines.push_back(NodeUtils::CompressNodes(line));
            }
            if (!d.lines.empty()) {
                res.push_back(std::move(d));
            }
        }
    }
    return res;
}

std::vector<DmxChannelNode::Kind> DmxFountain::GetSubModelChannelKinds() const {
    using Kind = DmxChannelNode::Kind;
    auto kinds = DmxEmitter::GetSubModelChannelKinds();
    const auto info = GetChannelInfo();
    for (size_t ch = 0; ch < kinds.size() && ch < info.size(); ++ch) {
        if (info[ch].role == ChannelRole::Height) {
            kinds[ch] = _height16Bit ? Kind::HeightCoarse : Kind::Height;
        } else if (info[ch].role == ChannelRole::HeightFine) {
            kinds[ch] = Kind::HeightFine;
        }
    }
    return kinds;
}

void DmxFountain::PrepareSubModels() {
    auto heights = std::make_shared<DmxChannelNode::HeightTable>();
    for (int b = 0; b < (int)heights->size(); ++b) {
        (*heights)[b] = (uint16_t)HeightValueForLevel(b, _height16Bit);
    }
    _subModelHeights = std::move(heights);
    DmxEmitter::PrepareSubModels();
}

NodeBaseClass* DmxFountain::CreateSubModelNode(size_t idx) const {
    const auto kind = idx < _subModelKinds.size() ? _subModelKinds[idx] : DmxChannelNode::Kind::Level;
    // A submodel made before the first Setup has no table yet; Setup makes its nodes again.
    return new DmxChannelNode(*Nodes[idx], _subModelHeights || !DmxChannelNode::IsHeightKind(kind) ? kind : DmxChannelNode::Kind::Level, 255, _subModelHeights);
}

std::list<std::string> DmxFountain::CheckModelSettings() {
    std::list<std::string> res;
    // A submodel that was edited, or whose part of the arrangement is gone,
    // doesn't follow a change to the channels. Only a light on a pump or
    // valve submodel, or the reverse, is sure to be wrong.
    auto isLight = [](ChannelRole r) {
        return r == ChannelRole::Red || r == ChannelRole::Green || r == ChannelRole::Blue || r == ChannelRole::White;
    };
    const auto info = GetChannelInfo();
    std::vector<std::string> prefixes{ "" };
    for (const char* r : kRegionNames) {
        prefixes.push_back(std::string(r) + " ");
    }
    for (const auto& prefix : prefixes) {
        for (const auto& job : SubModelJobs()) {
            const auto* sm = dynamic_cast<const SubModel*>(GetSubModel(prefix + job.name));
            if (sm == nullptr) {
                continue;
            }
            const bool wantLight = isLight(job.roles.front());
            for (const auto& [node, idx] : sm->GetNodeIndexMap()) {
                if (node >= 0 && node < (int)info.size() && isLight(info[node].role) != wantLight) {
                    res.push_back(fmt::format("    WARN: Fountain '{}' submodel '{}' holds channel {}, which is {} light channel. Fix or delete the submodel after changing the nozzles or channels.",
                                              GetName(), sm->GetName(), node + 1, wantLight ? "not a" : "a"));
                    break;
                }
            }
        }
    }
    res.splice(res.end(), DmxEmitter::CheckModelSettings());
    return res;
}

DmxFountain::NozzleChannels DmxFountain::GetNozzleChannels(int nozzle) const {
    NozzleChannels ch;
    if (nozzle < 0 || nozzle >= _numHeads) {
        return ch;
    }
    ch.height = GetRoleChannel(nozzle, ChannelRole::Height);
    ch.heightFine = GetRoleChannel(nozzle, ChannelRole::HeightFine);
    ch.valve = GetRoleChannel(nozzle, ChannelRole::Gate);
    ch.pan = GetRoleChannel(nozzle, ChannelRole::Pan);
    ch.tilt = GetRoleChannel(nozzle, ChannelRole::Tilt);
    ch.red = GetRoleChannel(nozzle, ChannelRole::Red);
    ch.green = GetRoleChannel(nozzle, ChannelRole::Green);
    ch.blue = GetRoleChannel(nozzle, ChannelRole::Blue);
    ch.white = GetRoleChannel(nozzle, ChannelRole::White);
    return ch;
}

DmxEmitter::HeadState DmxFountain::ReadHeadState(int head, const ChannelSource& value) const {
    NozzleChannels ch = GetNozzleChannels(head);
    HeadState hs;
    hs.target = ReadHeightCommand(ch.height, ch.heightFine, value, &hs.running);
    hs.enabled = !_hasValve || value(ch.valve) >= 128;
    hs.color = xlColor(200, 220, 255);
    if (_colorMode != ColorMode::None) {
        int w = ch.white >= 0 ? value(ch.white) : 0;
        // Unlit water still catches some ambient light.
        hs.color = xlColor((uint8_t)std::min(255, value(ch.red) + w + 25),
                           (uint8_t)std::min(255, value(ch.green) + w + 30),
                           (uint8_t)std::min(255, value(ch.blue) + w + 40));
    }
    return hs;
}

EmitterPhysics::Vec3 DmxFountain::MeetKick(const JetMeet& m, float r1, float r2) {
    using EmitterPhysics::Vec3;
    // Two unit vectors square to the axis and to each other.
    const Vec3& a = m.axis;
    const Vec3 ref = std::abs(a.y) < 0.9f ? Vec3{ 0.0f, 1.0f, 0.0f } : Vec3{ 1.0f, 0.0f, 0.0f };
    Vec3 p{ a.y * ref.z - a.z * ref.y, a.z * ref.x - a.x * ref.z, a.x * ref.y - a.y * ref.x };
    const float lp = std::sqrt(p.x * p.x + p.y * p.y + p.z * p.z);
    p = { p.x / lp, p.y / lp, p.z / lp };
    const Vec3 q{ a.y * p.z - a.z * p.y, a.z * p.x - a.x * p.z, a.x * p.y - a.y * p.x };
    const float psi = 2.0f * kPi * r1;
    const float s = kMeetSheet * m.closing * std::sqrt(r2);
    const float c = std::cos(psi) * s, sn = std::sin(psi) * s;
    return { m.vel.x + c * p.x + sn * q.x, m.vel.y + c * p.y + sn * q.y, m.vel.z + c * p.z + sn * q.z };
}

DmxFountain::MeetFall DmxFountain::MeetFallFor(const JetMeet* meet, float k) {
    MeetFall f;
    if (meet == nullptr) {
        return f;
    }
    // The merged water, with the most upward kick a drop can get.
    const float up = meet->vel.y + kMeetSheet * meet->closing;
    const float drop = EmitterPhysics::QuadDropTime(up, k, meet->at.y);
    const float centre = EmitterPhysics::QuadDropTime(meet->vel.y, k, meet->at.y);
    const EmitterPhysics::Vec3 q = EmitterPhysics::QuadPositionAt(meet->vel, k, centre);
    f.landS = meet->tS + drop;
    f.at = { meet->at.x + q.x, 0.0f, meet->at.z + q.z };
    return f;
}

int64_t DmxFountain::GetMaxParticleLifeMs() const {
    const float flight = FlightTimeFor(LaunchSpeedFor(GetBoxHeight()));
    // Water that met another jet can stay up a little longer.
    return (int64_t)((flight * 1.3f + (_splash ? kSplashS : 0.0f)) * 1000.0f);
}

bool DmxFountain::SplashOffset(const EmitterPhysics::Vec3& impact, float splashAgeS, float strength, float r1, float r2, float r3,
                               EmitterPhysics::Vec3& out) {
    using namespace EmitterPhysics;
    if (splashAgeS < 0.0f || splashAgeS >= kSplashS || strength <= 0.0f) {
        return false;
    }
    const float down = std::max(0.0f, -impact.y);
    const float h = std::sqrt(impact.x * impact.x + impact.z * impact.z);
    const float speed = std::sqrt(down * down + h * h);
    // Thrown back up by a fraction of the fall, and outward: mostly onward
    // for a drop that came in at a slant, all round for one that fell
    // straight down.
    const float up = strength * 0.5f * down * (0.4f + 0.6f * r1);
    const float outSpeed = strength * 0.25f * speed * (0.5f + r2);
    const float slant = speed > 0.0f ? std::min(1.0f, h / speed) : 0.0f;
    const float heading = h > 1e-4f ? std::atan2(impact.z, impact.x) : 0.0f;
    const float psi = heading + (r3 - 0.5f) * 2.0f * kPi * (1.0f - 0.6f * slant);
    const float s = splashAgeS;
    out = { outSpeed * std::cos(psi) * s, up * s - 0.5f * kGravity * s * s, outSpeed * std::sin(psi) * s };
    return out.y >= 0.0f || s == 0.0f;
}

void DmxFountain::EmitParticles(const Emission& e, xlVertexColorAccumulator* tvac) const {
    using namespace EmitterPhysics;
    const float h = e.command * GetHeadMaxHeight(e.head);
    const float k = GetWaterDrag();
    const float v0 = QuadLaunchSpeed(h, k);
    // The vertical jet stays up longest; a tilted one lands sooner.
    const float flight = QuadFlightTime(v0, k);
    const MeetFall fall = MeetFallFor(e.meet, k);
    if (e.ageS > std::max(flight * 1.05f, fall.landS) + (_splash ? kSplashS : 0.0f)) {
        return;
    }
    const float spray = SprayHalfAngle(_sprayAngle);
    const float fade = 1.0f - 0.7f * std::min(1.0f, e.ageS / std::max(flight, 0.001f));
    const xlColor dc(e.color.red, e.color.green, e.color.blue, (uint8_t)(220.0f * fade));
    const bool laminar = _streamStyle == StreamStyle::Laminar;
    // A drop launched at `v` and `ageS` old: in the air, or splashing where
    // it landed.
    auto drop = [&](const Vec3& v, float ageS, int d, float r1, float r2, float r3) {
        if (v.y <= 0.0f) {
            return;
        }
        float x, y, z;
        if (e.meet && ageS >= e.meet->tS) {
            // Met another jet: from where this drop got to, it carries on
            // with the merged water. Jets that hit spread into a sheet across
            // the line they met along, faster the harder they met.
            const float tS = e.meet->tS;
            const Vec3 p0 = QuadPositionAt(v, k, tS);
            const Vec3 w = MeetKick(*e.meet, Hash01(e.head, e.index, d * 3 + 300), Hash01(e.head, e.index, d * 3 + 301));
            const float after = ageS - tS;
            const float landAfter = QuadDropTime(w.y, k, p0.y);
            const Vec3 moved = QuadPositionAt(w, k, std::min(after, landAfter));
            if (after < landAfter) {
                ToUnitBox(e, { p0.x + moved.x, p0.y + moved.y, p0.z + moved.z }, x, y, z);
                tvac->AddVertex(x, y, z, dc);
                return;
            }
            Vec3 off;
            if (!_splash || !SplashOffset(QuadVelocity3At(w, k, landAfter), after - landAfter, laminar ? 0.4f : 1.0f, r1, r2, r3, off)) {
                return;
            }
            ToUnitBox(e, { p0.x + moved.x + off.x, off.y, p0.z + moved.z + off.z }, x, y, z);
            const float f = 1.0f - (after - landAfter) / kSplashS;
            tvac->AddVertex(x, y, z, xlColor(dc.red, dc.green, dc.blue, (uint8_t)(200.0f * f)));
            return;
        }
        const float landS = QuadFlightTime(v.y, k);
        if (ageS < landS) {
            Emission s = e;
            s.ageS = ageS;
            const Vec3 p = QuadPositionAt(v, k, ageS);
            ToUnitBox(s, p, x, y, z);
            tvac->AddVertex(x, y, z, dc);
            return;
        }
        // Drag has slowed it by the time it lands.
        const auto slowed = [&](float vh) { return vh / (1.0f + k * std::abs(vh) * landS); };
        const Vec3 impact{ slowed(v.x), QuadVelocityAt(v.y, k, landS), slowed(v.z) };
        Vec3 off;
        if (!_splash || !SplashOffset(impact, ageS - landS, laminar ? 0.4f : 1.0f, r1, r2, r3, off)) {
            return;
        }
        const Vec3 land = QuadPositionAt(v, k, landS);
        const Vec3 at{ land.x + off.x, off.y, land.z + off.z };
        ToUnitBox(e, at, x, y, z);
        const float f = 1.0f - (ageS - landS) / kSplashS;
        tvac->AddVertex(x, y, z, xlColor(dc.red, dc.green, dc.blue, (uint8_t)(200.0f * f)));
    };
    if (laminar) {
        // One unbroken rod: fill this emission's slice of launch times with
        // points on the jet's centre path, with no spray or speed jitter.
        const float slice = (float)kEmitIntervalMs / 1000.0f;
        const Vec3 v = ConeVelocity(e.dir, v0, 0.0f, 0.0f);
        for (int d = 0; d < e.particles; ++d) {
            const float age = e.ageS - slice * (float)d / (float)e.particles;
            if (age < 0.0f) {
                break;
            }
            drop(v, age, d, Hash01(e.head, e.index, d * 3), Hash01(e.head, e.index, d * 3 + 1), Hash01(e.head, e.index, d * 3 + 2));
        }
    } else {
        for (int d = 0; d < e.particles; ++d) {
            float r1 = Hash01(e.head, e.index, d * 3);
            float r2 = Hash01(e.head, e.index, d * 3 + 1);
            float r3 = Hash01(e.head, e.index, d * 3 + 2);
            const Vec3 v = ConeVelocity(e.dir, v0 * (1.0f - 0.06f * r3), spray * std::sqrt(r1), 2.0f * kPi * r2);
            drop(v, e.ageS, d, Hash01(e.head, e.index, d * 3 + 100), Hash01(e.head, e.index, d * 3 + 101), r3);
        }
    }
    if (!_splash) {
        return;
    }
    // Foam: rings spreading out on the surface where the jet comes down (or
    // where the merged water does).
    const Vec3 vc = ConeVelocity(e.dir, v0, 0.0f, 0.0f);
    float landS = vc.y > 0.0f ? QuadFlightTime(vc.y, k) : 0.0f;
    Vec3 landAt = QuadPositionAt(vc, k, landS);
    if (e.meet) {
        landS = fall.landS;
        landAt = fall.at;
    }
    const float s = e.ageS - landS;
    if (landS <= 0.0f || s < 0.0f || s >= kSplashS) {
        return;
    }
    const float f = 1.0f - s / kSplashS;
    const float radius = 0.03f * h + (laminar ? 0.2f : 0.5f) * s;
    for (int i = 0; i < 2; ++i) {
        const float a = 2.0f * kPi * Hash01(e.head, e.index, 200 + i);
        const Vec3 at{ landAt.x + radius * std::cos(a), 0.005f * h, landAt.z + radius * std::sin(a) };
        float x, y, z;
        ToUnitBox(e, at, x, y, z);
        tvac->AddVertex(x, y, z, xlColor(dc.red, dc.green, dc.blue, (uint8_t)(150.0f * f * f)));
    }
}
