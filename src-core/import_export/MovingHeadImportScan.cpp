/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

// Finds what there is to convert: the heads in the source layout that the
// sequence moves with DMX effects, and the user's heads.

#include "MovingHeadImportScan.h"

#include "../models/DMX/DmxBeamAbility.h"
#include "../models/DMX/DmxColorAbilityRGB.h"
#include "../models/DMX/DmxColorAbilityWheel.h"
#include "../models/DMX/DmxDimmerAbility.h"
#include "../models/DMX/DmxMotor.h"
#include "../models/DMX/DmxMovingHeadComm.h"
#include "../models/DMX/DmxShutterAbility.h"
#include "../effects/MovingHeadEffect.h"
#include "../models/ModelGroup.h"
#include "../models/ModelManager.h"
#include "../render/Effect.h"
#include "../render/EffectLayer.h"
#include "../render/Element.h"
#include "../render/SequenceElements.h"
#include "../render/SequencePackage.h"
#include "../render/xLightsShowContext.h"
#include "../utils/ExternalHooks.h"
#include "../utils/string_utils.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <memory>
#include <numbers>

namespace MovingHeadImport {

namespace {

// How much of the beams' sideways reach must agree before their average says
// which way the heads face: 1 = all one way, 0 = spread evenly.
constexpr double CLEAR_DIRECTION = 0.55;

// The channel that is red, green and blue at once: the only light of a head
// whose color is set some other way, so it dims the head. 0 for other heads.
int OneChannelLight(const Model& model, const Head& head) {
    const auto* dmx = dynamic_cast<const DmxModel*>(&model);
    const auto* rgb = dmx != nullptr && dmx->HasColorAbility() ? dynamic_cast<const DmxColorAbilityRGB*>(dmx->GetColorAbility()) : nullptr;
    if (rgb == nullptr) {
        return 0;
    }
    const int channel = (int)rgb->GetRedChannel();
    const std::set<int> moving{ head.pan.channel, head.pan.fine, head.tilt.channel, head.tilt.fine };
    return channel > 0 && channel <= head.channels && channel == (int)rgb->GetGreenChannel() && channel == (int)rgb->GetBlueChannel() && moving.count(channel) == 0 ? channel : 0;
}

// What a channel or model is for, from its name.
Role RoleFromName(const std::string& name) {
    const std::string n = Lower(name);
    auto has = [&n](const char* text) { return n.find(text) != std::string::npos; };
    if (has("speed") || has("pan") || has("tilt") || has("pan fine")) {
        return Role::None;
    }
    if (has("dimmer") || has("intensity")) {
        return Role::Dimmer;
    }
    return has("shutter") || has("strobe") ? Role::Shutter : Role::None;
}

// The same for the channels that only a name tells apart.
Role NamedRole(const std::string& name) {
    const std::string n = Lower(name);
    auto has = [&n](const char* text) { return n.find(text) != std::string::npos; };
    if (RoleFromName(name) != Role::None || has("speed") || has("pan") || has("tilt") || has("rot") || has("macro")) {
        return Role::None;
    }
    if (has("color") || has("colour")) {
        return Role::Color;
    }
    for (const auto& [text, role] : { std::pair{ "gobo", Role::Gobo }, std::pair{ "prism", Role::Prism }, std::pair{ "focus", Role::Focus }, std::pair{ "frost", Role::Frost } }) {
        if (has(text)) {
            return role;
        }
    }
    return Role::None;
}

Axis ReadAxis(const DmxMotor& motor) {
    Axis a;
    a.channel = motor.GetChannelCoarse();
    a.fine = motor.GetChannelFine();
    a.range = std::max(1.0f, std::abs(motor.GetRangeOfMotion()));
    a.home = motor.GetOrientHome();
    a.zero = motor.GetOrientZero();
    a.reverse = motor.GetReverse() ? -1 : 1;
    a.upsideDown = motor.GetUpsideDown() ? -1 : 1;
    // The effect hands the motor the negative of its position.
    a.minDegrees = std::max(-180.0, -(double)motor.GetMaxLimit());
    a.maxDegrees = std::min(180.0, -(double)motor.GetMinLimit());
    return a;
}

// "@MH 1:3" -> head "MH 1", channel 3
bool ParseHeadChannel(const std::string& start, std::string& head, int& channel) {
    const size_t colon = start.rfind(':');
    if (start.size() < 4 || start[0] != '@' || colon == std::string::npos) {
        return false;
    }
    head = start.substr(1, colon - 1);
    channel = (int)std::strtol(start.c_str() + colon + 1, nullptr, 10);
    return channel > 0;
}

bool AnyDmx(const LayerStack& layers) {
    return std::any_of(layers.begin(), layers.end(), [](EffectLayer* l) { return l->HasEffectsByType("DMX"); });
}

void AddLayers(Element* element, LayerStack& stack) {
    for (size_t l = 0; element != nullptr && l < element->GetEffectLayerCount(); ++l) {
        stack.push_back(element->GetEffectLayer((int)l));
    }
}

// Every DMX effect holds one and the same still setting: a parked head.
bool IsParked(const LayerStack& stack) {
    std::string first;
    bool any = false;
    for (EffectLayer* layer : stack) {
        for (Effect* e : layer->GetEffects()) {
            if (e->GetEffectName() != "DMX") {
                return false;
            }
            const std::string settings = e->GetSettingsAsString();
            if (settings.find("Active=TRUE") != std::string::npos || (any && settings != first)) {
                return false;
            }
            first = settings;
            any = true;
        }
    }
    return any;
}

double Wrap(double degrees) {
    return degrees - 360.0 * std::floor((degrees + 180.0) / 360.0);
}

struct AverageAim {
    Direction sum;
    double sideways = 0.0;
    double weight = 0.0;

    void Add(const Direction& d, double w) {
        sum.x += d.x * w;
        sum.y += d.y * w;
        sum.z += d.z * w;
        sideways += std::hypot(d.x, d.z) * w;
        weight += w;
    }
    // Degrees the average beam is off the front; 0 when it has no side.
    [[nodiscard]] double OffFront() const {
        if (weight <= 0.0 || std::hypot(sum.x, sum.z) / weight <= 0.05) {
            return 0.0;
        }
        return Wrap(FRONT - std::atan2(-sum.z, sum.x) * 180.0 / std::numbers::pi);
    }
    [[nodiscard]] double Clarity() const { return sideways / std::max(weight, 1e-9) > 0.05 ? std::hypot(sum.x, sum.z) / sideways : 0.0; }
};

Direction SourceBeam(const Head& h, double pan, double tilt) {
    // Half of the tilt's DMX range is straight up.
    return BeamDirection(h.panLine.At(pan / 255.0), 90.0 + h.tiltLine.slope * (tilt / 255.0 - 0.5));
}

// Which way a head's beam points on average over all its moves.
AverageAim MeasureMoves(const ScanResult& scan, const Head& head, int frameMS) {
    AverageAim aim;
    const LayerStack stack = SourceStack(scan, head.name);
    for (size_t l = 0; l < stack.size(); ++l) {
        for (Effect* e : stack[l]->GetEffects()) {
            std::optional<Signal> pan;
            std::optional<Signal> tilt;
            if (e->GetEffectName() == "DMX") {
                pan = ReadSignal(stack, l, e, head.pan.channel, frameMS);
                tilt = ReadSignal(stack, l, e, head.tilt.channel, frameMS);
            } else if (std::optional<Move> move; e->GetEffectName() == "Moving Head" && ReadPosition(e, head, e->GetStartTimeMS(), e->GetEndTimeMS(), frameMS, move) && move) {
                pan = std::move(move->pan);
                tilt = std::move(move->tilt);
            }
            for (size_t i = 0; pan && tilt && i < SAMPLES; i += (SAMPLES - 1) / 4) {
                aim.Add(SourceBeam(head, pan->At(i), tilt->At(i)), e->GetEndTimeMS() - e->GetStartTimeMS());
            }
        }
    }
    for (const AxisMove& m : ReadAxisRows(scan, head, frameMS).moves) {
        for (size_t i = 0; i < SAMPLES; i += (SAMPLES - 1) / 4) {
            aim.Add(SourceBeam(head, m.move.pan.At(i), m.move.tilt.At(i)), m.endMS - m.startMS);
        }
    }
    return aim;
}

// The same for what is seen: only the move on top, and only while it is lit.
AverageAim MeasureLitMoves(const ScanResult& scan, const Head& head, int frameMS) {
    struct Shown {
        int start;
        int end;
        std::optional<Signal> pan;
        std::optional<Signal> tilt;
        std::optional<std::vector<double>> light;
    };
    auto find = [](const std::vector<std::vector<Shown>>& layers, int ms) -> const Shown* {
        for (const auto& layer : layers) {
            for (const Shown& s : layer) {
                if (s.start <= ms && ms < s.end) {
                    return &s;
                }
            }
        }
        return nullptr;
    };
    const LayerStack stack = SourceStack(scan, head.name);
    const EffectColors colors(stack, head, frameMS);
    std::vector<std::vector<Shown>> own(stack.size());
    int endMS = 0;
    for (size_t l = 0; l < stack.size(); ++l) {
        for (Effect* e : stack[l]->GetEffects()) {
            if (e->GetEffectName() == "DMX") {
                own[l].push_back({ e->GetStartTimeMS(), e->GetEndTimeMS(), ReadSignal(stack, l, e, head.pan.channel, frameMS),
                                   ReadSignal(stack, l, e, head.tilt.channel, frameMS), ReadLight(stack, l, e, head, head.shutter > 0, colors, frameMS) });
                endMS = std::max(endMS, e->GetEndTimeMS());
            }
        }
    }
    std::vector<std::vector<Shown>> separate(1);
    for (AxisMove& m : ReadAxisRows(scan, head, frameMS).moves) {
        separate[0].push_back({ m.startMS, m.endMS, std::move(m.move.pan), std::move(m.move.tilt), std::nullopt });
        endMS = std::max(endMS, m.endMS);
    }
    const auto dimmer = scan.sourceChannelRows.find({ head.name, head.dimmer });
    const Timeline lights(dimmer != scan.sourceChannelRows.end() ? dimmer->second : ChannelStack{}, frameMS);
    AverageAim aim;
    for (int ms = 0; ms < endMS; ms += frameMS) {
        const Shown* under = find(own, ms);
        const Shown* top = find(separate, ms);
        top = top != nullptr ? top : under;
        if (top == nullptr || !top->pan || !top->tilt) {
            continue;
        }
        auto sample = [&](const Shown* s) { return (size_t)((double)(ms - s->start) / std::max(1, s->end - s->start) * (SAMPLES - 1)); };
        const double pan = top->pan->At(sample(top));
        const double tilt = top->tilt->At(sample(top));
        // Both at 0 is a head nobody has aimed.
        if (pan < 1.0 && tilt < 1.0) {
            continue;
        }
        const double light = under != nullptr && under->light ? (under->light->size() == 1 ? under->light->front() : (*under->light)[sample(under)]) : 0.0;
        if (const auto row = lights.At(ms); row ? *row >= 1.0 : light > 0.0) {
            aim.Add(SourceBeam(head, pan, tilt), 1.0);
        }
    }
    return aim;
}

// The average over heads, each counting the same.
void AddHead(AverageAim& total, const AverageAim& head) {
    if (head.weight > 0.0) {
        total.sum.x += head.sum.x / head.weight;
        total.sum.y += head.sum.y / head.weight;
        total.sum.z += head.sum.z / head.weight;
        total.sideways += head.sideways / head.weight;
        total.weight += 1.0;
    }
}

// A layout only used with DMX effects may never have had its pan set up. The
// sequence shows it: its beams should on average face the audience.
void CheckPanAgainstSequence(ScanResult& scan, int frameMS) {
    std::map<std::vector<double>, std::vector<Head*>> kinds;
    for (Head& h : scan.sourceHeads) {
        kinds[{ (double)h.pan.channel, (double)h.tilt.channel, h.pan.range, h.tilt.range, h.advanced ? 1.0 : 0.0 }].push_back(&h);
    }
    for (auto& [key, heads] : kinds) {
        AverageAim all;
        for (const Head* h : heads) {
            AddHead(all, MeasureMoves(scan, *h, frameMS));
        }
        double off = all.OffFront();
        if (std::abs(off) <= 60.0) {
            continue;
        }
        // Heads parked in the dark count too, so look again at the lit ones only.
        AverageAim lit;
        for (const Head* h : heads) {
            AddHead(lit, MeasureLitMoves(scan, *h, frameMS));
        }
        if (lit.weight > 0.0) {
            off = lit.Clarity() >= CLEAR_DIRECTION ? lit.OffFront() : 0.0;
        }
        if (std::abs(off) <= 60.0) {
            continue;
        }
        // Facing the back: turned round, left and right would swap as seen from
        // the front, so the beams are mirrored front to back instead.
        const bool back = std::abs(off) > 120.0;
        for (Head* h : heads) {
            if (back) {
                h->panLine = { -h->panLine.zero, -h->panLine.slope };
            } else {
                h->panLine.zero += std::copysign(90.0, off);
            }
        }
        scan.notes.push_back(back ? "The other layout's heads face away from the audience in this sequence, so their moves were mirrored front to back."
                                  : "The other layout's heads face sideways in this sequence, so their moves were turned a quarter turn to the audience.");
    }
}

// Some layouts were saved with a second, untouched pan and tilt motor after the
// real one, and loading a model keeps the last. The source is never driven from
// here, so what counts is how its heads were really set up: the first.
std::unique_ptr<Model> LoadSourceHead(const ModelManager& models, pugi::xml_node node) {
    pugi::xml_document copy;
    pugi::xml_node head = copy.append_copy(node);
    for (const char* motor : { "PanMotor", "TiltMotor" }) {
        while (pugi::xml_node extra = head.child(motor).next_sibling(motor)) {
            head.remove_child(extra);
        }
    }
    return std::unique_ptr<Model>(models.CreateModel(head));
}

std::vector<SourceRow> ReadSourceRows(pugi::xml_node root, const std::map<std::string, Head>& heads) {
    // Submodels of one channel, such as a head's dimmer. A DMX head's nodes are white.
    std::map<std::string, SourceRow> submodels;
    std::map<std::string, std::pair<std::string, int>> channels;
    for (pugi::xml_node node : root.child("models").children("model")) {
        const std::string head = node.attribute("name").as_string();
        for (pugi::xml_node sub : node.children("subModel")) {
            const std::string line = sub.attribute("line0").as_string();
            char* end = nullptr;
            const int channel = (int)std::strtol(line.c_str(), &end, 10);
            if (heads.count(head) == 0 || channel <= 0 || *end != 0 || !sub.attribute("line1").empty()) {
                continue;
            }
            const std::string name = sub.attribute("name").as_string();
            channels[head + "/" + name] = { head, channel };
            SourceRow& row = submodels[name];
            row.name = name;
            row.stringType = "Single Color White";
            row.submodels.push_back(head + "/" + name);
            row.nodes.emplace_back(head, channel);
        }
    }
    // What is drawn last comes first.
    std::vector<SourceRow> result;
    for (auto& [name, row] : submodels) {
        result.push_back(std::move(row));
    }
    for (pugi::xml_node node : root.child("modelGroups").children("modelGroup")) {
        SourceRow m;
        m.name = node.attribute("name").as_string();
        m.stringType = "Single Color White";
        for (const std::string& member : Split(node.attribute("models").as_string(), ',')) {
            if (const auto it = channels.find(member); it != channels.end()) {
                m.nodes.push_back(it->second);
            } else {
                m.nodes.clear();
                break;
            }
        }
        if (!m.nodes.empty()) {
            result.push_back(std::move(m));
        }
    }
    for (pugi::xml_node node : root.child("models").children("model")) {
        SourceRow m;
        m.name = node.attribute("name").as_string();
        m.stringType = node.attribute("StringType").as_string("RGB Nodes");
        if (heads.count(m.name) != 0 || node.attribute("NodesPerString").as_int(node.attribute("parm2").as_int(1)) != 1) {
            continue;
        }
        bool any = false;
        auto add = [&](const std::string& start) {
            std::string head;
            int channel = 0;
            if (!ParseHeadChannel(start, head, channel) || heads.count(head) == 0) {
                head.clear();
            }
            any = any || !head.empty();
            m.nodes.emplace_back(head, channel);
        };
        if (node.attribute("Advanced").as_int(0) != 0) {
            for (int i = 1; !node.attribute(("String" + std::to_string(i)).c_str()).empty(); ++i) {
                add(node.attribute(("String" + std::to_string(i)).c_str()).as_string());
            }
        } else {
            add(node.attribute("StartChannel").as_string());
        }
        if (any) {
            result.push_back(std::move(m));
        }
    }
    return result;
}

// The user's models that put a node on one of a head's channels.
void FindChannelModels(ScanResult& scan, const ModelManager& models) {
    struct Span {
        uint32_t first;
        uint32_t last;
        const Head* head;
    };
    std::vector<Span> spans;
    for (const Head& h : scan.heads) {
        if (const Model* m = models.GetModel(h.name); m != nullptr) {
            spans.push_back({ m->GetFirstChannel(), m->GetLastChannel(), &h });
        }
    }
    for (const auto& [name, model] : models) {
        if (model->GetDisplayAs() == DisplayAsType::ModelGroup || dynamic_cast<const DmxModel*>(model) != nullptr) {
            continue;
        }
        const uint32_t first = model->GetFirstChannel();
        const uint32_t last = model->GetLastChannel();
        if (std::none_of(spans.begin(), spans.end(), [&](const Span& s) { return first <= s.last && last >= s.first; })) {
            continue;
        }
        for (uint32_t n = 0; n < model->GetNodeCount(); ++n) {
            const int32_t start = model->NodeStartChannel(n);
            for (const Span& s : spans) {
                if (start >= (int32_t)s.first && start <= (int32_t)s.last) {
                    scan.channelModels.try_emplace({ s.head->name, start - (int32_t)s.first + 1 }, ChannelModel{ name, model->GetStringType(), (int)n });
                }
            }
        }
    }
}

bool LeftToRight(const Head& a, const Head& b) {
    return a.x != b.x ? a.x < b.x : a.name < b.name;
}

int CountMoves(const LayerStack& stack) {
    int n = 0;
    for (EffectLayer* layer : stack) {
        n += (int)std::count_if(layer->GetEffects().begin(), layer->GetEffects().end(), [](Effect* e) { return e->GetEffectName() == "DMX"; });
    }
    return n;
}

} // namespace

std::vector<EffectLayer*> NodeLayers(SequenceElements& source, const SourceRow& row, size_t node) {
    std::vector<EffectLayer*> layers;
    auto add = [&](EffectLayer* layer) {
        if (layer != nullptr && layer->HasEffects()) {
            layers.push_back(layer);
        }
    };
    if (!row.submodels.empty()) {
        if (Element* submodel = source.GetElement(row.submodels[node]); submodel != nullptr) {
            for (size_t l = 0; l < submodel->GetEffectLayerCount(); ++l) {
                add(submodel->GetEffectLayer((int)l));
            }
        }
    } else if (auto* element = dynamic_cast<ModelElement*>(source.GetElement(row.name)); element != nullptr) {
        if (StrandElement* strand = element->GetStrand(0); strand != nullptr && (int)node < strand->GetNodeLayerCount()) {
            add(strand->GetNodeLayer((int)node));
        }
    }
    return layers;
}

std::vector<EffectLayer*> WholeRowLayers(SequenceElements& source, const SourceRow& row) {
    std::vector<EffectLayer*> layers;
    auto* element = row.submodels.empty() ? dynamic_cast<ModelElement*>(source.GetElement(row.name)) : nullptr;
    if (element != nullptr) {
        for (Element* part : { (Element*)element->GetStrand(0), (Element*)element }) { // the strand is drawn over the model
            for (size_t l = 0; part != nullptr && l < part->GetEffectLayerCount(); ++l) {
                if (EffectLayer* layer = part->GetEffectLayer((int)l); layer->HasEffects()) {
                    layers.push_back(layer);
                }
            }
        }
    }
    return layers;
}

int Head::ChannelOf(Role role) const {
    if (role == Role::Dimmer) {
        return dimmer;
    }
    if (role == Role::Shutter) {
        return shutter;
    }
    if (role == Role::Color && colorWheel > 0) {
        return colorWheel;
    }
    const auto it = named.find(role);
    return it != named.end() ? it->second : 0;
}

bool ReadHead(const Model* model, Head& head) {
    const auto* mh = dynamic_cast<const DmxMovingHeadComm*>(model);
    if (mh == nullptr || mh->GetPanMotor() == nullptr || mh->GetTiltMotor() == nullptr) {
        return false;
    }
    head = Head();
    head.name = mh->GetName();
    head.fixture = std::clamp(mh->GetFixtureVal(), 1, 8);
    head.x = mh->GetModelScreenLocation().GetWorldPosition().x;
    head.advanced = mh->GetDisplayAs() == DisplayAsType::DmxMovingHeadAdv;
    head.channels = mh->GetDmxChannelCount();
    head.pan = ReadAxis(*mh->GetPanMotor());
    head.tilt = ReadAxis(*mh->GetTiltMotor());
    const double beam = head.advanced && mh->HasBeamAbility() ? mh->GetBeamAbility()->GetBeamOrient() : 0.0;
    head.panLine = { head.pan.zero + beam, -head.pan.reverse * head.pan.range };
    head.tiltLine = { -head.tilt.zero, head.tilt.reverse * head.tilt.range };
    if (mh->HasDimmerAbility()) {
        head.dimmer = std::max(0, mh->GetDimmerAbility()->GetDimmerChannel());
    }
    if (mh->HasShutterAbility()) {
        head.shutter = std::max(0, mh->GetShutterAbility()->GetShutterChannel());
        head.shutterThreshold = mh->GetShutterAbility()->GetShutterThreshold();
        if (const int open = mh->GetShutterAbility()->GetOpenValue(); open > 0 && open <= 255) {
            head.shutterOpen = open;
        }
    }
    const std::vector<std::string> channelNames = mh->GetNodeNameList();
    for (int c = 1; c <= (int)channelNames.size() && c <= head.channels; ++c) {
        if (const Role role = NamedRole(channelNames[c - 1]); role != Role::None) {
            head.named.try_emplace(role, c);
        }
    }
    if (mh->HasColorAbility()) {
        if (const auto* wheel = dynamic_cast<const DmxColorAbilityWheel*>(mh->GetColorAbility()); wheel != nullptr) {
            head.colorWheel = (int)wheel->GetWheelChannel();
            head.wheelDims = wheel->GetDimmerChannel() > 0;
            for (const WheelColor& c : wheel->GetWheelColorSettings()) {
                head.wheel.push_back({ c.dmxValue, { c.color.red, c.color.green, c.color.blue } });
            }
            std::stable_sort(head.wheel.begin(), head.wheel.end(), [](const WheelSlot& a, const WheelSlot& b) { return a.dmx < b.dmx; });
            if (head.dimmer == 0) {
                head.dimmer = (int)wheel->GetDimmerChannel();
            }
        } else if (const auto* rgb = dynamic_cast<const DmxColorAbilityRGB*>(mh->GetColorAbility()); rgb != nullptr) {
            const std::array<int, 4> c{ (int)rgb->GetRedChannel(), (int)rgb->GetGreenChannel(), (int)rgb->GetBlueChannel(), (int)rgb->GetWhiteChannel() };
            // A head nobody gave a color type still has red, green and blue on 1, 2
            // and 3, where its pan, tilt or dimmer usually is.
            std::set<int> used{ head.pan.channel, head.pan.fine, head.tilt.channel, head.tilt.fine, head.dimmer, head.shutter };
            const std::vector<std::string> names = mh->GetNodeNameList();
            auto valid = [&](int channel) {
                return channel >= 1 && channel <= head.channels && used.insert(channel).second &&
                       (channel > (int)names.size() || RoleFromName(names[channel - 1]) == Role::None);
            };
            if (valid(c[0]) && valid(c[1]) && valid(c[2])) {
                head.rgbw = c;
            }
        }
    }
    return true;
}

Timeline::Timeline(const ChannelStack& rows, int frameMS) : _frameMS(frameMS) {
    for (size_t l = 0; l < rows.size(); ++l) {
        _layers.emplace_back();
        for (Effect* e : rows[l].layer->GetEffects()) {
            // On a head's own row other effects are drawn on all of the head.
            if (rows[l].stringType.empty() && e->GetEffectName() != "DMX") {
                continue;
            }
            _layers.back().push_back({ e->GetStartTimeMS(), e->GetEndTimeMS(), ReadSpan(rows, l, e, e->GetStartTimeMS(), e->GetEndTimeMS(), frameMS) });
            unreadable += !_layers.back().back().signal;
            endMS = std::max(endMS, e->GetEndTimeMS());
        }
    }
}

std::optional<double> Timeline::At(int ms) const {
    for (const auto& layer : _layers) {
        auto s = std::upper_bound(layer.begin(), layer.end(), ms, [](int t, const Span& span) { return t < span.start; });
        if (s == layer.begin() || ms >= (--s)->end) {
            continue;
        }
        const int first = s->start / _frameMS;
        const int last = std::max(first + 1, (s->end - 1) / _frameMS);
        const double at = std::clamp((double)(ms / _frameMS - first) / (last - first), 0.0, 1.0);
        return s->signal ? s->signal->At((size_t)std::lround(at * (SAMPLES - 1))) : 255.0;
    }
    return std::nullopt;
}

LayerStack SourceStack(const ScanResult& scan, const std::string& head) {
    // The row further down the sequence is drawn last, so it is on top.
    LayerStack stack;
    for (int i = (int)scan.source->GetElementCount() - 1; i >= 0; --i) {
        Element* element = scan.source->GetElement(i);
        if (element == nullptr || element->GetType() != ElementType::ELEMENT_TYPE_MODEL) {
            continue;
        }
        bool drives = element->GetName() == head;
        if (auto it = scan.sourceGroups.find(element->GetName()); it != scan.sourceGroups.end()) {
            drives = drives || std::find(it->second.begin(), it->second.end(), head) != it->second.end();
        }
        if (drives) {
            AddLayers(element, stack);
        }
    }
    return stack;
}

bool ReadPosition(Effect* effect, const Head& head, int startMS, int endMS, int frameMS, std::optional<Move>& move) {
    const std::string& commands = effect->GetSettings().Get("E_TEXTCTRL_MH" + std::to_string(head.fixture) + "_Settings", "");
    const int from = effect->GetStartTimeMS();
    const int to = effect->GetEndTimeMS();
    float pan = 0.0f;
    float tilt = 0.0f;
    move.reset();
    if (commands.empty() || !MovingHeadEffect::GetHeadPosition(commands, head.fixture, from, to, 0.0, pan, tilt)) {
        return false;
    }
    double cycles = 1.0;
    for (const std::string& part : Split(commands, ';')) {
        std::string key;
        std::string value;
        MovingHeadEffect::SplitCommand(part, key, value);
        if (key == "Cycles") {
            cycles = std::strtod(value.c_str(), nullptr);
        } else if (value.find("Type=Music") != std::string::npos || value.find("Type=Inverted Music") != std::string::npos ||
                   value.find("Type=Timing Track") != std::string::npos) {
            return true;
        }
    }
    if (cycles <= 0.0) {
        cycles = 1.0;
    }
    const int frames = std::max(1, (to - from) / frameMS);
    const double first = (startMS - from) / frameMS;
    const double last = std::max(first, (double)((endMS - 1 - from) / frameMS));
    Move result;
    result.pan.values.resize(SAMPLES);
    result.tilt.values.resize(SAMPLES);
    for (size_t i = 0; i < SAMPLES; ++i) {
        const double frame = first + (double)i / (SAMPLES - 1) * (last - first);
        const double x = frames > 1 ? (cycles == 1.0 ? frame : std::round(frame)) / (frames - 1) : 0.0;
        MovingHeadEffect::GetHeadPosition(commands, head.fixture, from, to, RunPosition(x, frames, cycles), pan, tilt);
        result.pan.values[i] = std::clamp(head.pan.FractionAt(pan), 0.0, 1.0) * 255.0;
        result.tilt.values[i] = std::clamp(head.tilt.FractionAt(tilt), 0.0, 1.0) * 255.0;
    }
    for (Signal* axis : { &result.pan, &result.tilt }) {
        const auto [low, high] = std::minmax_element(axis->values.begin(), axis->values.end());
        if (*high - *low < 1e-3) {
            axis->values.resize(1);
        }
    }
    move = std::move(result);
    return true;
}

AxisMoves ReadAxisRows(const ScanResult& scan, const Head& head, int frameMS) {
    static const ChannelStack none;
    auto rowsOf = [&](int channel) -> const ChannelStack& {
        const auto it = scan.sourceChannelRows.find({ head.name, channel });
        return it != scan.sourceChannelRows.end() ? it->second : none;
    };
    AxisMoves result;
    const ChannelStack& panRows = rowsOf(head.pan.channel);
    const ChannelStack& tiltRows = rowsOf(head.tilt.channel);
    if (panRows.empty() && tiltRows.empty()) {
        return result;
    }
    const LayerStack own = SourceStack(scan, head.name);
    std::set<int> edges;
    auto addEdges = [&](EffectLayer* layer) {
        for (Effect* e : layer->GetEffects()) {
            edges.insert(e->GetStartTimeMS());
            edges.insert(e->GetEndTimeMS());
        }
    };
    for (const ChannelStack* rows : { &panRows, &tiltRows }) {
        for (const ChannelLayer& row : *rows) {
            addEdges(row.layer);
        }
    }
    std::for_each(own.begin(), own.end(), addEdges);

    auto effectAt = [](EffectLayer* layer, int ms) -> Effect* {
        const auto& effects = layer->GetEffects();
        const auto it = std::find_if(effects.begin(), effects.end(), [&](Effect* e) { return e->GetStartTimeMS() <= ms && ms < e->GetEndTimeMS(); });
        return it != effects.end() ? *it : nullptr;
    };
    // The rows' own effects cover the head's row, unless model blending mixes the two.
    auto stackFor = [&](const ChannelStack& rows, int channel, bool blend) {
        ChannelStack stack = rows;
        for (EffectLayer* l : own) {
            if (blend) {
                stack.push_back({ l, channel, {} });
            }
        }
        return stack;
    };
    struct Reader {
        ChannelStack rows;
        ChannelStack under;
    };
    const bool blending = scan.source->SupportsModelBlending();
    const Reader pan{ stackFor(panRows, head.pan.channel, blending), stackFor({}, head.pan.channel, true) };
    const Reader tilt{ stackFor(tiltRows, head.tilt.channel, blending), stackFor({}, head.tilt.channel, true) };
    auto read = [&](const Reader& axis, Signal Move::*which, size_t separate, int start, int end, bool& any) -> std::optional<Signal> {
        for (size_t l = 0; l < separate; ++l) {
            if (Effect* e = effectAt(axis.rows[l].layer, start); e != nullptr) {
                any = true;
                return ReadSpan(axis.rows, l, e, start, end, frameMS);
            }
        }
        for (size_t l = 0; l < axis.under.size(); ++l) {
            Effect* e = effectAt(axis.under[l].layer, start);
            if (e != nullptr && e->GetEffectName() == "DMX") {
                return ReadSpan(axis.under, l, e, start, end, frameMS);
            }
            if (e != nullptr && e->GetEffectName() == "Moving Head") {
                if (std::optional<Move> move; ReadPosition(e, head, start, end, frameMS, move)) {
                    return move ? std::optional<Signal>((*move).*which) : std::nullopt;
                }
            }
        }
        return Signal();
    };
    for (auto it = edges.begin(); it != edges.end() && std::next(it) != edges.end(); ++it) {
        const int start = *it;
        const int end = *std::next(it);
        bool any = false;
        auto panSignal = read(pan, &Move::pan, panRows.size(), start, end, any);
        auto tiltSignal = read(tilt, &Move::tilt, tiltRows.size(), start, end, any);
        if (!any) {
            continue;
        }
        if (!panSignal || !tiltSignal) {
            ++result.unreadable;
            continue;
        }
        if (!result.moves.empty()) {
            AxisMove& before = result.moves.back();
            if (before.endMS == start && before.move.pan.IsFixed() && before.move.tilt.IsFixed() && panSignal->IsFixed() && tiltSignal->IsFixed() &&
                before.move.pan.values == panSignal->values && before.move.tilt.values == tiltSignal->values) {
                before.endMS = end;
                continue;
            }
        }
        result.moves.push_back({ start, end, { std::move(*panSignal), std::move(*tiltSignal) } });
    }
    return result;
}

EffectColors::EffectColors(const LayerStack& stack, const Head& head, int frameMS) : _frameMS(frameMS) {
    if (!head.MixesColor()) {
        return;
    }
    bool any = false;
    for (EffectLayer* layer : stack) {
        auto& spans = _layers.emplace_back();
        for (Effect* e : layer->GetEffects()) {
            Span span{ e->GetStartTimeMS(), e->GetEndTimeMS(), 1.0, {} };
            if (e->GetEffectName() == "Moving Head") {
                for (const std::string& part : Split(e->GetSettings().Get("E_TEXTCTRL_MH" + std::to_string(head.fixture) + "_Settings", ""), ';')) {
                    std::string key;
                    std::string value;
                    MovingHeadEffect::SplitCommand(part, key, value);
                    if (key == "Cycles") {
                        span.cycles = std::strtod(value.c_str(), nullptr);
                    } else if (key == "Color") {
                        const std::vector<std::string> hsv = Split(value, ',');
                        for (size_t i = 0; i + 2 < hsv.size(); i += 3) {
                            const xlColor c(HSVValue(std::strtod(hsv[i].c_str(), nullptr), std::strtod(hsv[i + 1].c_str(), nullptr), std::strtod(hsv[i + 2].c_str(), nullptr)));
                            span.colors.push_back({ (double)c.red, (double)c.green, (double)c.blue });
                        }
                    }
                }
                if (span.colors.empty()) {
                    continue;
                }
                span.cycles = span.cycles > 0.0 ? span.cycles : 1.0;
                endMS = std::max(endMS, span.end);
                any = true;
            } else if (e->GetEffectName() != "DMX") {
                continue;
            }
            spans.push_back(std::move(span));
        }
    }
    if (!any) {
        _layers.clear();
    }
}

std::optional<std::array<double, 3>> EffectColors::At(int ms, size_t layers) const {
    for (size_t l = 0; l < layers && l < _layers.size(); ++l) {
        const auto& spans = _layers[l];
        auto s = std::upper_bound(spans.begin(), spans.end(), ms, [](int t, const Span& span) { return t < span.start; });
        if (s == spans.begin() || ms >= (--s)->end) {
            continue;
        }
        if (s->colors.empty()) {
            return std::nullopt;
        }
        const int first = s->start / _frameMS;
        const int frames = std::max(first, (s->end - 1) / _frameMS) - first + 1;
        const double x = frames > 1 ? (double)(ms / _frameMS - first) / (frames - 1) : 0.0;
        const double at = RunPosition(x, frames, s->cycles) * (double)(s->colors.size() - 1);
        const size_t from = std::min((size_t)at, s->colors.size() - 1);
        const size_t to = std::min(from + 1, s->colors.size() - 1);
        std::array<double, 3> c{};
        for (size_t i = 0; i < 3; ++i) {
            c[i] = s->colors[from][i] + (s->colors[to][i] - s->colors[from][i]) * (at - (double)from);
        }
        return c;
    }
    return std::nullopt;
}

std::optional<std::vector<double>> ReadLight(const LayerStack& stack, size_t layer, Effect* effect, const Head& head, bool useShutter, const EffectColors& effectColors,
                                             int frameMS) {
    std::vector<Signal> parts;
    auto read = [&](int channel) {
        auto s = ReadSignal(stack, layer, effect, channel, frameMS);
        if (s) {
            parts.push_back(std::move(*s));
        }
        return s.has_value();
    };
    if (head.dimmer > 0 && !read(head.dimmer)) {
        return std::nullopt;
    }
    const size_t colors = parts.size();
    if (head.MixesColor()) {
        for (int channel : head.rgbw) {
            if (!read(channel)) {
                return std::nullopt;
            }
        }
    }
    const size_t shutter = parts.size();
    if (useShutter && head.shutter > 0 && !read(head.shutter)) {
        return std::nullopt;
    }
    // A Moving Head effect on top may give the color, and this one only the light.
    const bool colored = head.MixesColor() && effectColors.Any();
    const bool still = !colored && std::all_of(parts.begin(), parts.end(), [](const Signal& s) { return s.IsFixed(); });
    const int firstFrame = effect->GetStartTimeMS() / frameMS;
    const int lastFrame = std::max(firstFrame, (effect->GetEndTimeMS() - 1) / frameMS);
    std::vector<double> light(still ? 1 : SAMPLES);
    for (size_t i = 0; i < light.size(); ++i) {
        double level = colors > 0 ? parts[0].At(i) / 255.0 : 1.0;
        if (shutter > colors) {
            const double white = parts[colors + 3].At(i);
            double brightest = std::max({ parts[colors].At(i), parts[colors + 1].At(i), parts[colors + 2].At(i) }) + white;
            if (colored) {
                const int frame = firstFrame + (int)std::lround((double)i / (SAMPLES - 1) * (lastFrame - firstFrame));
                if (const auto c = effectColors.At(frame * frameMS, layer); c) {
                    brightest = std::max({ (*c)[0], (*c)[1], (*c)[2] });
                }
            }
            level *= std::min(255.0, brightest) / 255.0;
        }
        if (parts.size() > shutter && !head.ShutterOpen(parts[shutter].At(i))) {
            level = 0.0;
        }
        light[i] = std::clamp(level, 0.0, 1.0);
    }
    if (std::all_of(light.begin(), light.end(), [&](double v) { return v == light.front(); })) {
        light.resize(1);
    }
    return light;
}

ScanResult Scan(SequenceElements& source, SequencePackage& package, xLightsShowContext& context) {
    if (package.HasRGBEffects()) {
        return Scan(source, package.GetRgbEffectsFile().document_element(), context);
    }
    ScanResult scan;
    scan.source = &source;
    scan.problem = "The sequence came without its layout, so there is no telling how its heads are set up.";
    bool dmx = false;
    for (size_t i = 0; i < source.GetElementCount() && !dmx; ++i) {
        const Element* row = source.GetElement(i);
        for (size_t l = 0; l < row->GetEffectLayerCount(); ++l) {
            dmx = dmx || row->GetEffectLayer((int)l)->HasEffectsByType("DMX");
        }
    }
    Head head;
    scan.needsLayout = dmx && std::any_of(context.AllModels.begin(), context.AllModels.end(), [&](const auto& m) { return ReadHead(m.second, head); });
    return scan;
}

ScanResult ScanWithLayoutFile(SequenceElements& source, const std::string& layoutFile, xLightsShowContext& context) {
    ObtainAccessToURL(layoutFile, false);
    pugi::xml_document layout;
    if (!layout.load_file(layoutFile.c_str()) || !layout.document_element().child("models")) {
        ScanResult scan;
        scan.source = &source;
        scan.problem = "That file is not an xLights layout.";
        scan.needsLayout = true;
        return scan;
    }
    return Scan(source, layout.document_element(), context);
}

ScanResult Scan(SequenceElements& source, const pugi::xml_node& root, xLightsShowContext& context) {
    ScanResult scan;
    scan.source = &source;
    const int frameMS = std::max(1, source.GetFrameMS());
    std::map<std::string, Head> sourceHeads;
    std::map<std::string, int> namedShutters; // of heads without the setting, or with one that is another channel's
    for (pugi::xml_node node : root.child("models").children("model")) {
        if (std::string(node.attribute("DisplayAs").as_string()).find("MovingHead") == std::string::npos) {
            continue;
        }
        const std::unique_ptr<Model> model = LoadSourceHead(context.AllModels, node);
        Head head;
        if (!ReadHead(model.get(), head)) {
            continue;
        }
        // Channel names say more than the dimmer and shutter settings of a head
        // that is only ever driven by DMX effects.
        const std::vector<std::string> names = model->GetNodeNameList();
        int dimmer = 0;
        int shutter = 0;
        for (int c = 1; c <= (int)names.size(); ++c) {
            const Role role = RoleFromName(names[c - 1]);
            int& channel = role == Role::Dimmer ? dimmer : shutter;
            if (role != Role::None && channel == 0) {
                channel = c;
            }
        }
        // Names and settings that disagree both ways round: the settings light the preview.
        const bool swapped = dimmer != 0 && dimmer == head.shutter && shutter != 0 && shutter == head.dimmer;
        if (dimmer != 0 && !swapped) {
            head.dimmer = dimmer;
        }
        if (head.dimmer == 0) {
            head.dimmer = OneChannelLight(*model, head);
        }
        // The setting may be on the channel of the dimmer, pan or tilt, and the real shutter on
        // another. One named strobe may be open at 0, so then only the word shutter will do.
        const bool notItsOwn = head.shutter == head.dimmer || head.shutter == head.pan.channel || head.shutter == head.tilt.channel;
        if (shutter != 0 && (head.shutter == 0 || (notItsOwn && Lower(names[shutter - 1]).find("shutter") != std::string::npos))) {
            namedShutters[node.attribute("name").as_string()] = shutter;
        }
        head.name = node.attribute("name").as_string();
        sourceHeads[head.name] = head;
    }
    if (sourceHeads.empty()) {
        scan.problem = "The sequence's layout has no moving heads.";
        return scan;
    }

    for (pugi::xml_node node : root.child("modelGroups").children("modelGroup")) {
        std::vector<std::string> members;
        bool onlyHeads = true;
        for (const std::string& member : Split(node.attribute("models").as_string(), ',')) {
            const std::string name = Trim(member);
            if (!name.empty()) {
                members.push_back(name);
                onlyHeads = onlyHeads && sourceHeads.count(name) != 0;
            }
        }
        if (onlyHeads && !members.empty()) {
            scan.sourceGroups[node.attribute("name").as_string()] = members;
        }
    }

    scan.sourceRows = ReadSourceRows(root, sourceHeads);
    for (const SourceRow& m : scan.sourceRows) {
        for (size_t n = 0; n < m.nodes.size(); ++n) {
            if (m.nodes[n].first.empty()) {
                continue;
            }
            ChannelStack stack;
            for (EffectLayer* l : NodeLayers(source, m, n)) {
                stack.push_back({ l, 1, m.stringType });
            }
            for (EffectLayer* l : WholeRowLayers(source, m)) {
                stack.push_back({ l, (int)n + 1, m.stringType });
            }
            if (stack.empty()) {
                continue;
            }
            const Head& head = sourceHeads[m.nodes[n].first];
            if (m.nodes[n].second == head.pan.channel || m.nodes[n].second == head.tilt.channel) {
                scan.sourceAxisRows.insert(m.submodels.empty() ? m.name : m.submodels[n]);
            }
            ChannelStack& all = scan.sourceChannelRows[m.nodes[n]];
            all.insert(all.end(), stack.begin(), stack.end());
        }
    }

    // Only a row of its own says that a channel with no more than a name is used as the shutter.
    for (const auto& [name, channel] : namedShutters) {
        if (scan.sourceChannelRows.count({ name, channel }) != 0) {
            sourceHeads[name].shutter = channel;
        }
    }

    // Heads that hold still all song, or that only a whole pan or tilt row moves
    // while the dimmer row lights others, are spares of a larger layout.
    std::vector<std::string> parked;
    const bool dimmerRow = std::any_of(sourceHeads.begin(), sourceHeads.end(), [&](const auto& h) { return scan.sourceChannelRows.count({ h.first, h.second.dimmer }) != 0; });
    for (const auto& [name, head] : sourceHeads) {
        const LayerStack stack = SourceStack(scan, name);
        const bool separate = scan.sourceChannelRows.count({ name, head.pan.channel }) != 0 || scan.sourceChannelRows.count({ name, head.tilt.channel }) != 0;
        if (!AnyDmx(stack) && !separate) {
            continue;
        }
        const bool anyOfItsOwn = std::any_of(stack.begin(), stack.end(), [](EffectLayer* l) { return l->HasEffects(); });
        const bool dark = !anyOfItsOwn && dimmerRow && head.dimmer > 0 && scan.sourceChannelRows.count({ name, head.dimmer }) == 0;
        if (separate ? dark : IsParked(stack)) {
            parked.push_back(name);
        }
        scan.sourceHeads.push_back(head);
    }
    if (parked.size() < scan.sourceHeads.size()) {
        std::erase_if(scan.sourceHeads, [&](const Head& h) { return std::find(parked.begin(), parked.end(), h.name) != parked.end(); });
    }
    std::erase_if(scan.sourceHeads, [](const Head& h) { return h.pan.channel <= 0 || h.tilt.channel <= 0 || h.pan.channel == h.tilt.channel; });
    if (scan.sourceHeads.empty()) {
        scan.problem = "The sequence doesn't move its heads with DMX values.";
        return scan;
    }
    std::sort(scan.sourceHeads.begin(), scan.sourceHeads.end(), LeftToRight);
    for (const Head& h : scan.sourceHeads) {
        scan.moves += CountMoves(SourceStack(scan, h.name)) + (int)ReadAxisRows(scan, h, frameMS).moves.size();
    }

    for (const auto& [name, model] : context.AllModels) {
        Head head;
        if (ReadHead(model, head)) {
            scan.heads.push_back(head);
        }
    }
    if (scan.heads.empty()) {
        scan.problem = "Not compatible with your head setup. This converter needs your heads to be Moving Head or Moving Head Adv models.";
        scan.layoutProblem = true;
        return scan;
    }
    std::sort(scan.heads.begin(), scan.heads.end(), LeftToRight);
    FindChannelModels(scan, context.AllModels);
    for (const auto& [name, model] : context.AllModels) {
        const auto* group = dynamic_cast<const ModelGroup*>(model);
        if (group != nullptr && !group->ModelNames().empty() && std::all_of(group->ModelNames().begin(), group->ModelNames().end(), [&](const std::string& member) {
                return std::any_of(scan.heads.begin(), scan.heads.end(), [&](const Head& h) { return h.name == member; });
            })) {
            scan.groups[name] = group->ModelNames();
        }
    }
    CheckPanAgainstSequence(scan, frameMS);

    // Layouts made for several head counts have a group for each: one as large
    // as the user's set was arranged for it.
    std::vector<int> pool;
    int most = -1;
    for (const auto& [name, members] : scan.sourceGroups) {
        const std::set<std::string> unique(members.begin(), members.end());
        std::vector<int> indexes;
        for (size_t i = 0; i < scan.sourceHeads.size(); ++i) {
            if (unique.count(scan.sourceHeads[i].name) != 0) {
                indexes.push_back((int)i);
            }
        }
        if (unique.size() != scan.heads.size() || indexes.size() != unique.size()) {
            continue;
        }
        LayerStack stack;
        AddLayers(source.GetElement(name), stack);
        if (const int moves = CountMoves(stack); moves > most) {
            most = moves;
            pool = indexes;
        }
    }
    scan.suggestedFromGroup = !pool.empty() && pool.size() != scan.sourceHeads.size();
    if (scan.suggestedFromGroup) {
        scan.suggested = pool;
    } else {
        scan.suggested = FillPattern((int)scan.sourceHeads.size(), (int)scan.heads.size(), Fill::Spread);
    }
    return scan;
}

}
