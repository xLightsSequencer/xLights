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
#include <cmath>
#include <spdlog/fmt/fmt.h>

#include <glm/mat4x4.hpp>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

#include "DmxModel.h"
#include "DmxBeamAbility.h"
#include "DmxColorAbility.h"
#include "DmxColorAbilityRGB.h"
#include "DmxColorAbilityCMY.h"
#include "DmxColorAbilityWheel.h"
#include "DmxPresetAbility.h"
#include "DmxShutterAbility.h"
#include "DmxDimmerAbility.h"
#include "DmxOpticsAbility.h"
#include "DmxGoboAbility.h"
#include "DmxGoboImages.h"
#include "DmxPrismAbility.h"
#include "Mesh.h"
#include "../SubModel.h"
#include "../ModelScreenLocation.h"
#include "../../graphics/IModelPreview.h"
#include "../ModelManager.h"
#include "../../graphics/xlGraphicsContext.h"
#include "../../graphics/xlGraphicsAccumulators.h"
#include "../../render/RenderBuffer.h"
#include "xLightsVersion.h"
#include "UtilFunctions.h"

DmxModel::DmxModel(const ModelManager &manager)
    : ModelWithScreenLocation(manager)
{
    preset_ability = std::make_unique<DmxPresetAbility>();
}

DmxModel::~DmxModel()
{
}

void DmxModel::GetBufferSize(const std::string& type, const std::string& camera, const std::string& transform, int& BufferWi, int& BufferHi, int stagger) const
{
    BufferHi = 1;
    BufferWi = GetNodeCount();
}

void DmxModel::InitRenderBufferNodes(const std::string& type, const std::string& camera, const std::string& transform,
    std::vector<NodeBaseClassPtr>& newNodes, int& BufferWi, int& BufferHi, int stagger, bool deep) const
{
    BufferHi = 1;
    BufferWi = GetNodeCount();

    // newNodes may already hold other models' nodes (a group's).
    const size_t first = newNodes.size();
    for (int cur = 0; cur < BufferWi; cur++) {
        newNodes.push_back(NodeBaseClassPtr(Nodes[cur]->clone()));
        for (auto& c : newNodes[first + cur]->Coords) {
            c.bufX = cur;
            c.bufY = 0;
        }
    }
}

void DmxModel::UpdateChannelCount(int num_channels, bool do_work)
{
    _dmxChannelCount = std::max(0, num_channels);
    if (do_work) {
        AddASAPWork(OutputModelManager::WORK_RELOAD_MODEL_CHANGE, "DmxModel::UpdateChannelCount::DMXChannelCount");
        AddASAPWork(OutputModelManager::WORK_RELOAD_MODELLIST |
                    OutputModelManager::WORK_CALCULATE_START_CHANNELS |
                    OutputModelManager::WORK_MODELS_REWORK_STARTCHANNELS, "DmxModel::UpdateChannelCount::DMXChannelCount");
    }
}

std::vector<DmxChannelNode::Kind> DmxModel::GetSubModelChannelKinds() const
{
    using Kind = DmxChannelNode::Kind;
    std::vector<Kind> kinds((size_t)std::max(0, _dmxChannelCount), Kind::Level);
    if (const auto* rgb = dynamic_cast<const DmxColorAbilityRGB*>(color_ability.get())) {
        auto set = [&kinds](uint32_t channel, Kind k) {
            if (channel >= 1 && channel <= kinds.size()) {
                kinds[channel - 1] = k;
            }
        };
        set(rgb->GetRedChannel(), Kind::Red);
        set(rgb->GetGreenChannel(), Kind::Green);
        set(rgb->GetBlueChannel(), Kind::Blue);
    }
    return kinds;
}

void DmxModel::PrepareSubModels()
{
    // before the default submodels, which are built with these
    _subModelKinds = GetSubModelChannelKinds();
    Model::PrepareSubModels();
}

NodeBaseClass* DmxModel::CreateSubModelNode(size_t idx) const
{
    const auto kind = idx < _subModelKinds.size() ? _subModelKinds[idx] : DmxChannelNode::Kind::Level;
    return new DmxChannelNode(*Nodes[idx], kind);
}

std::vector<Model::DefaultSubModel> DmxModel::PartSubModels(const std::vector<SubModelPart>& parts)
{
    std::vector<DefaultSubModel> res;
    for (const auto& part : parts) {
        if (part.channels.empty()) {
            continue;
        }
        DefaultSubModel d{ part.name, {}, STACKED_STRANDS };
        for (int ch : part.channels) {
            d.lines.push_back(std::to_string(ch));
        }
        res.push_back(std::move(d));
    }
    return res;
}

std::list<std::string> DmxModel::CheckPartSubModels(const std::vector<SubModelPart>& parts) const
{
    std::list<std::string> res;
    auto has = [](const SubModelPart& p, int ch) { return std::find(p.channels.begin(), p.channels.end(), ch) != p.channels.end(); };
    for (const auto& part : parts) {
        const auto* sm = dynamic_cast<const SubModel*>(GetSubModel(part.name));
        if (sm == nullptr) {
            continue;
        }
        bool own = part.channels.empty();
        bool stray = false;
        for (const auto& [node, idx] : sm->GetNodeIndexMap()) {
            const int ch = node + 1;
            if (has(part, ch)) {
                own = true;
                continue;
            }
            const auto other = std::find_if(parts.begin(), parts.end(), [&](const SubModelPart& p) { return has(p, ch); });
            if (other != parts.end()) {
                res.push_back(fmt::format("    WARN: Model '{}' submodel '{}' holds channel {}, which belongs to {}. Fix or delete the submodel after changing the channels.",
                                          GetName(), sm->GetName(), ch, other->name));
                stray = true;
                break;
            }
        }
        if (!own && !stray) {
            res.push_back(fmt::format("    WARN: Model '{}' submodel '{}' holds none of the channels of {}. Fix or delete the submodel after changing the channels.",
                                      GetName(), sm->GetName(), part.name));
        }
    }
    return res;
}

void DmxModel::InitModel()
{
    StringType = "Single Color White";

    int numChannels = _dmxChannelCount;
    SetNodeCount(numChannels, 1, rgbOrder);

    int curNode = 0;
    int32_t startChan = stringStartChan.empty() ? 0 : stringStartChan[0];
    for (int x = 0; x < numChannels; x++) {
        Nodes[curNode]->ActChan = startChan + curNode * GetNodeChannelCount(StringType);
        Nodes[curNode]->StringNum = 0;
        // the screenx/screeny positions are used to fake it into giving a bigger selection area
        if (x == 0) {
            Nodes[curNode]->Coords[0].screenX = -0.5f;
            Nodes[curNode]->Coords[0].screenY = -0.5f;
        }
        else if (x == 1) {
            Nodes[curNode]->Coords[0].screenX = 0.5f;
            Nodes[curNode]->Coords[0].screenY = 0.5f;
        }
        else {
            Nodes[curNode]->Coords[0].screenX = 0;
            Nodes[curNode]->Coords[0].screenY = 0;
        }
        Nodes[curNode]->Coords[0].bufX = 0;
        Nodes[curNode]->Coords[0].bufY = 0;
        curNode++;
    }
    SetBufferSize(1, _dmxChannelCount);
}

void DmxModel::GetPreviewExtent(std::vector<glm::vec3>& points) const
{
    const ModelScreenLocation& loc = GetModelScreenLocation();
    const float w = loc.GetRenderWi() / 2.0f;
    const float h = loc.GetRenderHt() / 2.0f;
    const float d = loc.GetRenderDp() / 2.0f;
    std::vector<glm::vec3> local;
    for (float x : { -w, w }) {
        for (float y : { -h, h }) {
            for (float z : { -d, d }) {
                local.emplace_back(x, y, z);
            }
        }
    }
    std::vector<glm::vec3> corners;
    for (const Mesh* m : GetMeshes()) {
        m->AppendCorners(corners);
    }
    const glm::mat4 place = GetMeshPlacement();
    for (const glm::vec3& p : corners) {
        local.emplace_back(place * glm::vec4(p, 1.0f));
    }
    AppendPreviewReach(local);
    for (const glm::vec3& p : local) {
        float x = p.x;
        float y = p.y;
        float z = p.z;
        loc.TranslatePoint(x, y, z);
        points.emplace_back(x, y, z);
    }
}

bool DmxModel::IsWaitingForFiles() const
{
    const auto meshes = GetMeshes();
    return std::any_of(meshes.begin(), meshes.end(), [](const Mesh* m) { return m->IsWaitingForFile(); });
}

bool DmxModel::GetPartMotion(const std::string& part, bool is_3d, const std::string& preview, glm::mat4& motion) const
{
    const std::vector<std::string> parts = GetMotionParts();
    auto it = std::find(parts.begin(), parts.end(), part);
    if (it == parts.end()) {
        return false;
    }
    glm::mat4 local;
    if (!GetPartLocalMotion((int)(it - parts.begin()), is_3d, preview, local)) {
        return false;
    }
    const glm::mat4 world = screenLocation.GetModelViewMatrix(is_3d);
    if (std::abs(glm::determinant(world)) < 1e-12f) {
        return false;
    }
    motion = world * local * glm::inverse(world);
    return true;
}

int DmxModel::GetChannelValue(int channel, bool bits16) const
{
    xlColor color_angle;
    int lsb = 0;
    int msb = 0;
    int ret_val = 0;

    if (channel < 0) {
        return 0;
    }
    if (bits16) {
        if ((int)Nodes.size() > channel + 1) {
            Nodes[channel]->GetColor(color_angle);
            msb = color_angle.red;
            Nodes[channel + 1]->GetColor(color_angle);
            lsb = color_angle.red;
            ret_val = ((msb << 8) | lsb);
        }
    }
    else {
        if ((int)Nodes.size() > channel) {
            Nodes[channel]->GetColor(color_angle);
            ret_val = color_angle.red;
        }
    }
    return ret_val;
}

// support for moving heads or devices where coarse and fine channels are not contiguous
int DmxModel::GetChannelValue(int channel_coarse, int channel_fine) const
{
    xlColor color_angle;
    int lsb = 0;
    int msb = 0;
    int ret_val = 0;

    if (channel_coarse >= 0 && channel_coarse < (int)Nodes.size()) {
        Nodes[channel_coarse]->GetColor(color_angle);
        msb = color_angle.red;
    }
    if (channel_fine >= 0 && channel_fine < (int)Nodes.size()) {
        Nodes[channel_fine]->GetColor(color_angle);
        lsb = color_angle.red;
    }
    ret_val = ((msb << 8) | lsb);

    return ret_val;
}

void DmxModel::SetNodeNames(const std::string& default_names, bool force)
{
    if (nodeNames.size() == 0 || force) {
        nodeNames.clear();
        std::string tempstr = default_names;
        while (!tempstr.empty()) {
            std::string t2;
            if (tempstr[0] == ',') {
                t2 = "";
                tempstr = tempstr.substr(1);
            } else if (auto pos = tempstr.find(','); pos != std::string::npos) {
                t2 = tempstr.substr(0, pos);
                tempstr = tempstr.substr(pos + 1);
            } else {
                t2 = tempstr;
                tempstr = "";
            }
            nodeNames.push_back(t2);
        }
    }
}

std::list<std::string> DmxModel::GetFileReferences()
{
    std::list<std::string> res = Model::GetFileReferences();
    if (gobo_ability != nullptr) {
        for (int w = 0; w < DmxGoboAbility::WHEEL_COUNT; ++w) {
            for (const auto& s : gobo_ability->GetWheel(w).slots) {
                if (!s.image.empty() && DmxGoboImages::BuiltinName(s.image).empty()) {
                    res.push_back(s.image);
                }
            }
        }
    }
    return res;
}

bool DmxModel::CleanupFileLocations(RenderContext* ctx)
{
    bool rc = false;
    if (gobo_ability != nullptr && ctx != nullptr) {
        for (int w = 0; w < DmxGoboAbility::WHEEL_COUNT; ++w) {
            for (auto& s : gobo_ability->GetWheel(w).slots) {
                std::string moved = DmxGoboImages::ImportFile(*ctx, s.image);
                if (moved != s.image) {
                    s.image = moved;
                    rc = true;
                }
            }
        }
    }
    if (rc) {
        IncrementChangeCount();
        AddASAPWork(OutputModelManager::WORK_RGBEFFECTS_CHANGE, "DmxModel::CleanupFileLocations");
    }
    return Model::CleanupFileLocations(ctx) || rc;
}

std::list<std::string> DmxModel::CheckModelSettings()
{
    std::list<std::string> res;

    if (nullptr != color_ability) {
        res = color_ability->CheckModelSettings(this);
    }

    if (nullptr != preset_ability) {
        res.splice(res.end(), preset_ability->CheckModelSettings(this));
    }

    if (nullptr != optics_ability) {
        res.splice(res.end(), optics_ability->CheckModelSettings(this, (int)Nodes.size()));
    }
    if (nullptr != prism_ability) {
        res.splice(res.end(), prism_ability->CheckModelSettings(this, (int)Nodes.size()));
    }
    if (nullptr != gobo_ability) {
        res.splice(res.end(), gobo_ability->CheckModelSettings(this, (int)Nodes.size()));
    }

    if (nullptr != shutter_ability && shutter_ability->GetShutterChannel() > 0) {
        for (const auto& r : shutter_ability->GetRanges()) {
            if (r.dmx_max < r.dmx_min) {
                res.push_back(fmt::format("    WARN: Model '{}' has a {} shutter range {}-{} that ends before it starts, so it never applies.", GetName(),
                                          DmxShutterAbility::RangeTypeName((DmxShutterAbility::RangeType)r.type), r.dmx_min, r.dmx_max));
            }
        }
    }

    if (nullptr != shutter_ability && shutter_ability->GetShutterChannel() != 0 && shutter_ability->GetShutterOnValue() == 0 &&
        DmxChannelRange::FindType(shutter_ability->GetRanges(), (int)DmxShutterAbility::RangeType::Open) == nullptr) {
        res.push_back(fmt::format("    WARN: Model '{}' has a shutter channel ({}) but its Shutter On Value is 0, so the shutter is never held open. The beam may stay dark and Auto Shutter will not work. Set the Shutter On Value to the fixture's 'shutter open' DMX value.", GetName(), shutter_ability->GetShutterChannel()));
    }

    res.splice(res.end(), Model::CheckModelSettings());
    return res;
}

void DmxModel::DrawInvalid(xlGraphicsProgram* pg, ModelScreenLocation* msl, bool is_3d, bool applyTransform)
{
    if (applyTransform) {
        pg->addStep([msl, is_3d](xlGraphicsContext* ctx) {
            ctx->PushMatrix();
            if (!is_3d) {
                //not 3d, flatten to the 0.5 plane
                ctx->Translate(0, 0, 0.5f);
                ctx->ScaleViewMatrix(1.0f, 1.0f, 0.001f);
            }
            msl->ApplyModelViewMatrices(ctx);
        });
    }
    auto vac = pg->getAccumulator();
    int start = vac->getCount();
    vac->PreAlloc(12);
    vac->AddVertex(-0.5, -0.5, 0, xlRED);
    vac->AddVertex(-0.5, 0.5, 0, xlRED);
    vac->AddVertex(-0.5, 0.5, 0, xlRED);
    vac->AddVertex(0.5, 0.5, 0, xlRED);
    vac->AddVertex(0.5, 0.5, 0, xlRED);
    vac->AddVertex(0.5, -0.5, 0, xlRED);
    vac->AddVertex(0.5, -0.5, 0, xlRED);
    vac->AddVertex(-0.5, -0.5, 0, xlRED);
    vac->AddVertex(-0.5, -0.5, 0, xlRED);
    vac->AddVertex(0.5, 0.5, 0, xlRED);
    vac->AddVertex(-0.5, 0.5, 0, xlRED);
    vac->AddVertex(0.5, -0.5, 0, xlRED);
    int end = vac->getCount();
    pg->addStep([=](xlGraphicsContext* ctx) {
        ctx->drawLines(vac, start, end - start);
    });
    if (applyTransform) {
        pg->addStep([=](xlGraphicsContext* ctx) {
            ctx->PopMatrix();
        });
    }
}

std::vector<std::string> DmxModel::GenerateNodeNames() const
{
    std::vector<std::string> names;
    for (int i=0; i< _dmxChannelCount; ++i) {
        names.push_back("");
    }
    if (nullptr != color_ability) {
        color_ability->SetNodeNames(names);
    }
    if (nullptr != optics_ability) {
        optics_ability->SetNodeNames(names);
    }
    if (nullptr != prism_ability) {
        prism_ability->SetNodeNames(names);
    }
    if (nullptr != gobo_ability) {
        gobo_ability->SetNodeNames(names);
    }
    if (nullptr != preset_ability) {
        preset_ability->SetNodeNames(names);
    }
    return names;
}

std::vector<std::string> DmxModel::GenerateValidNodeNames(std::set<std::string> taken) const
{
    std::vector<std::string> names = GenerateNodeNames();
    for (auto& name : names) {
        // The description of a preset is free text.
        const std::string base = Trim(SafeModelName(name));
        name = base;
        for (int n = 2; !name.empty() && !taken.insert(name).second; ++n) {
            name = base + " " + std::to_string(n);
        }
    }
    return names;
}

void DmxModel::EnableFixedChannels(xlColorVector& pixelVector) const
{
    if (nullptr != preset_ability) {
         preset_ability->SetPresetValues(pixelVector);
    }
}

void DmxModel::GetPWMOutputs(std::map<uint32_t, PWMOutput> &channels) const {
    if (nullptr != color_ability) {
        color_ability->GetPWMOutputs(channels);
    }
}
std::vector<PWMOutput> DmxModel::GetPWMOutputs() const {
    std::map<uint32_t, PWMOutput> channels;
    GetPWMOutputs(channels);
    std::vector<PWMOutput> ret;
    uint32_t startChannel = GetFirstChannel();
    for (auto &a : channels) {
        if ((a.first - 1) < nodeNames.size() && !nodeNames[a.first - 1].empty()) {
            a.second.label = nodeNames[a.first - 1];
        }
        ret.emplace_back(a.second);
        ret.back().startChannel += startChannel - 1;
    }
    return ret;
}

void DmxModel::InitColorAbility(int type)
{
    if (type == static_cast<int>(DmxColorAbility::DMX_COLOR_TYPE::DMX_COLOR_RGBW)) {
        color_ability = std::make_unique<DmxColorAbilityRGB>();
    } else if (type == static_cast<int>(DmxColorAbility::DMX_COLOR_TYPE::DMX_COLOR_WHEEL)) {
        color_ability = std::make_unique<DmxColorAbilityWheel>();
    } else if (type == static_cast<int>(DmxColorAbility::DMX_COLOR_TYPE::DMX_COLOR_CMYW)) {
        color_ability = std::make_unique<DmxColorAbilityCMY>();
    } else {
        color_ability = nullptr;
    }
}
