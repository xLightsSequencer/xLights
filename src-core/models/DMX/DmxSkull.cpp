/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include <filesystem>
#include <memory>
#include <spdlog/fmt/fmt.h>

#include <glm/mat4x4.hpp>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

#include "DmxSkull.h"
#include "Mesh.h"
#include "Servo.h"
#include "DmxChannelNode.h"
#include "DmxColorAbilityRGB.h"
#include "../../graphics/IModelPreview.h"
#include "../ModelManager.h"
#include "../../graphics/xlGraphicsContext.h"
#include "../../graphics/xlGraphicsAccumulators.h"

#include "utils/FileUtils.h"
#include "../../XmlSerializer/XmlNodeKeys.h"

DmxSkull::DmxSkull(const ModelManager& manager) :
    DmxModel(manager)
{
    DisplayAs = DisplayAsType::DmxSkull;
    color_ability = std::make_unique<DmxColorAbilityRGB>();

    obj_path = FileUtils::GetResourcesDir() + "/meshobjects/Skull/";

    default_channels[JAW] = 1;
    default_channels[PAN] = 3;
    default_channels[TILT] = 5;
    default_channels[NOD] = 7;
    default_channels[EYE_UD] = 9;
    default_channels[EYE_LR] = 11;

    default_min_limit[JAW] = 500;
    default_min_limit[PAN] = 400;
    default_min_limit[TILT] = 442;
    default_min_limit[NOD] = 452;
    default_min_limit[EYE_UD] = 575;
    default_min_limit[EYE_LR] = 499;

    default_max_limit[JAW] = 750;
    default_max_limit[PAN] = 1100;
    default_max_limit[TILT] = 836;
    default_max_limit[NOD] = 745;
    default_max_limit[EYE_UD] = 1000;
    default_max_limit[EYE_LR] = 878;

    default_orient[JAW] = 0;
    default_orient[PAN] = 90;
    default_orient[TILT] = -20;
    default_orient[NOD] = 29;
    default_orient[EYE_UD] = 35;
    default_orient[EYE_LR] = -35;

    default_range_of_motion[JAW] = -20;
    default_range_of_motion[PAN] = 180;
    default_range_of_motion[TILT] = -40;
    default_range_of_motion[NOD] = 58;
    default_range_of_motion[EYE_UD] = 70;
    default_range_of_motion[EYE_LR] = -70;

    default_node_names = "Jaw,-Jaw Fine,Pan,-Pan Fine,Tilt,-Tilt Fine,Nod,-Nod Fine,Eye UD,-Eye UD Fine,Eye LR,-Eye LR Fine,-Torso,-Torso Fine,Eye Brightness,Eye Red,Eye Green,Eye Blue";

    screenLocation.CreateWithDepth(true);
}

DmxSkull::~DmxSkull()
{
}

class dmxPoint3 {

public:
    float x;
    float y;
    float z;

    dmxPoint3(float x_, float y_, float z_, int cx_, int cy_, float scale_, float pan_angle_, float tilt_angle_, float nod_angle_ = 0.0)
        : x(x_), y(y_), z(z_)
    {
        float pan_angle = glm::radians(pan_angle_);
        float tilt_angle = glm::radians(tilt_angle_);
        float nod_angle = glm::radians(nod_angle_);

        glm::vec4 position = glm::vec4(glm::vec3(x_, y_, z_), 1.0);

        glm::mat4 rotationMatrixPan = glm::rotate(glm::mat4(1.0f), pan_angle, glm::vec3(0.0f, 1.0f, 0.0f));
        glm::mat4 rotationMatrixTilt = glm::rotate(glm::mat4(1.0f), tilt_angle, glm::vec3(0.0f, 0.0f, 1.0f));
        glm::mat4 rotationMatrixNod = glm::rotate(glm::mat4(1.0f), nod_angle, glm::vec3(1.0f, 0.0f, 0.0f));
        glm::mat4 translateMatrix = glm::translate(glm::mat4(1.0f), glm::vec3((float)cx_, (float)cy_, 0.0f));
        glm::mat4 scaleMatrix = glm::scale(glm::mat4(1.0f), glm::vec3(scale_));
        glm::vec4 model_position = translateMatrix * rotationMatrixPan * rotationMatrixTilt * rotationMatrixNod * scaleMatrix * position;
        x = model_position.x;
        y = model_position.y;
    }
};

class dmxPoint3d
{
public:
    float x;
    float y;
    float z;

    dmxPoint3d(float x_, float y_, float z_, float cx_, float cy_, float cz_, float scale_, float pan_angle_, float tilt_angle_, float nod_angle_ = 0.0) :
        x(x_), y(y_), z(z_)
    {
        float pan_angle = glm::radians(pan_angle_);
        float tilt_angle = glm::radians(tilt_angle_);
        float nod_angle = glm::radians(nod_angle_);

        glm::vec4 position = glm::vec4(glm::vec3(x_, y_, z_), 1.0);

        glm::mat4 rotationMatrixPan = glm::rotate(glm::mat4(1.0f), pan_angle, glm::vec3(0.0f, 1.0f, 0.0f));
        glm::mat4 rotationMatrixTilt = glm::rotate(glm::mat4(1.0f), tilt_angle, glm::vec3(0.0f, 0.0f, 1.0f));
        glm::mat4 rotationMatrixNod = glm::rotate(glm::mat4(1.0f), nod_angle, glm::vec3(1.0f, 0.0f, 0.0f));
        glm::mat4 translateMatrix = glm::translate(glm::mat4(1.0f), glm::vec3(cx_, cy_, cz_));
        glm::mat4 scaleMatrix = glm::scale(glm::mat4(1.0f), glm::vec3(scale_));
        glm::vec4 model_position = translateMatrix * rotationMatrixPan * rotationMatrixTilt * rotationMatrixNod * scaleMatrix * position;
        x = model_position.x;
        y = model_position.y;
        z = model_position.z;
    }
};



// The default limits of a skull are all above 255. Clamped to 8 bits both would
// be 255, which leaves the servo no range to move in.
static void SetServoBits(Servo& servo, bool is16bit)
{
    if (!is16bit && servo.GetMinLimit() >= 255 && servo.GetMaxLimit() > 255) {
        servo.SetMinLimit(1);
        servo.SetMaxLimit(255);
    }
    servo.Set16Bit(is16bit);
}

std::unique_ptr<Servo> DmxSkull::CreateServo(const std::string& name, int type, const std::string& style)
{
    std::unique_ptr<Servo> servo = std::make_unique<Servo>(name, false);
    servo->SetMinLimit(default_min_limit[type]);
    servo->SetMaxLimit(default_max_limit[type]);
    servo->SetRangeOfMotion(default_range_of_motion[type]);
    servo->SetStyle(style);
    servo->SetChannel(default_channels[type]);
    servo->Init(this);
    SetServoBits(*servo, _16bit);
    return servo;
}

Servo* DmxSkull::CreateServo(const std::string& name)
{
    if ("JawServo" == name) {
        jaw_servo = CreateServo("JawServo", JAW, "Rotate X");
        return jaw_servo.get();
    }
    else if ("PanServo" == name) {
        pan_servo = CreateServo("PanServo", PAN, "Rotate Y");
        return pan_servo.get();
    }
    else if ("TiltServo" == name) {
        tilt_servo = CreateServo("TiltServo", TILT, "Rotate Z");
        return tilt_servo.get();
    }
    else if ("NodServo" == name) {
        nod_servo = CreateServo("NodServo", NOD, "Rotate X");
        return nod_servo.get();
    }
    else if ("EyeUpDownServo" == name) {
        eye_ud_servo = CreateServo("EyeUpDownServo", EYE_UD, "Rotate X");
        return eye_ud_servo.get();
    }
    else if ("EyeLeftRightServo" == name) {
        eye_lr_servo = CreateServo("EyeLeftRightServo", EYE_LR, "Rotate Y");
        return eye_lr_servo.get();
    }
    return nullptr;
}

std::unique_ptr<Mesh> DmxSkull::CreateMesh(const std::string& name, const std::string& objfile)
{
    std::unique_ptr<Mesh> mesh = std::make_unique<Mesh>(name);
    mesh->SetObjFile(FileUtils::FixFile("", objfile));
    mesh->Init(this, false);
    return mesh;
}

Mesh* DmxSkull::CreateMesh(const std::string& name, bool add_path)
{
    if ("HeadMesh" == name) {
        head_mesh = CreateMesh("HeadMesh", (add_path ? obj_path : "") + "SkullHead.obj");
        return head_mesh.get();
    }
    else if ("JawMesh" == name) {
        jaw_mesh = CreateMesh("JawMesh", (add_path ? obj_path : "") +  "SkullJaw.obj");
        return jaw_mesh.get();
    }
    else if ("EyeMeshL" == name) {
        eye_l_mesh = CreateMesh("EyeMeshL", (add_path ? obj_path : "") +  "Eyeball.obj");
        return eye_l_mesh.get();
    }
    else if ("EyeMeshR" == name) {
        eye_r_mesh = CreateMesh("EyeMeshR", (add_path ? obj_path : "") +  "Eyeball.obj");
        return eye_r_mesh.get();
    }
    return nullptr;
}

void DmxSkull::SetIs16Bit(bool val)
{
    _16bit = val;
    for (Servo* servo : { jaw_servo.get(), pan_servo.get(), tilt_servo.get(), nod_servo.get(), eye_ud_servo.get(), eye_lr_servo.get() }) {
        if (servo != nullptr) {
            SetServoBits(*servo, val);
        }
    }
}

void DmxSkull::InitModel()
{
    DmxModel::InitModel();
    screenLocation.SetRenderSize(1, 1, 1);

    SetNodeNames(default_node_names);

    // create any missing servos
    if (has_jaw && jaw_servo == nullptr)
        CreateServo("JawServo");
    if (has_pan && pan_servo == nullptr)
        CreateServo("PanServo");
    if (has_tilt && tilt_servo == nullptr)
        CreateServo("TiltServo");
    if (has_nod && nod_servo == nullptr)
        CreateServo("NodServo");
    if (has_eye_ud && eye_ud_servo == nullptr)
        CreateServo("EyeUpDownServo");
    if (has_eye_lr && eye_lr_servo == nullptr)
        CreateServo("EyeLeftRightServo");

    // create any missing meshes
    if (head_mesh == nullptr)
        CreateMesh("HeadMesh", true);
    if (jaw_mesh == nullptr)
        CreateMesh("JawMesh", true);
    if (eye_l_mesh == nullptr)
        CreateMesh("EyeMeshL", true);
    if (eye_r_mesh == nullptr)
        CreateMesh("EyeMeshR", true);
    head_mesh->SetHalfHeight(); // obj file is shifted up so its twice as tall as it need to be

    head_mesh->SetMeshOnly(mesh_only);
    jaw_mesh->SetMeshOnly(mesh_only);
    eye_l_mesh->SetMeshOnly(mesh_only);
    eye_r_mesh->SetMeshOnly(mesh_only);

    if (setup_skulltronix) {
        SetupSkulltronix();
    }
}

std::vector<const Servo*> DmxSkull::GetServoList() const
{
    return { has_pan ? pan_servo.get() : nullptr, has_tilt ? tilt_servo.get() : nullptr, has_nod ? nod_servo.get() : nullptr,
             has_jaw ? jaw_servo.get() : nullptr, has_eye_ud ? eye_ud_servo.get() : nullptr, has_eye_lr ? eye_lr_servo.get() : nullptr };
}

std::vector<DmxModel::SubModelPart> DmxSkull::GetSubModelParts() const
{
    const int channels = (int)Nodes.size();
    SubModelPart eyes{ "Eyes", {} };
    if (const auto* rgb = dynamic_cast<const DmxColorAbilityRGB*>(color_ability.get()); has_color && rgb != nullptr) {
        for (const int ch : { (int)rgb->GetRedChannel(), (int)rgb->GetGreenChannel(), (int)rgb->GetBlueChannel() }) {
            if (ch > 0 && ch <= channels) {
                eyes.channels.push_back(ch);
            }
        }
        if (!eyes.channels.empty() && eye_brightness_channel > 0 && eye_brightness_channel <= channels) {
            eyes.channels.push_back(eye_brightness_channel);
        }
    }
    auto servo = [channels](const char* name, bool has, const std::unique_ptr<Servo>& s) {
        return SubModelPart{ name, ServoSlots::Channels(has ? s.get() : nullptr, channels) };
    };
    return { std::move(eyes), servo("Jaw", has_jaw, jaw_servo), servo("Pan", has_pan, pan_servo), servo("Tilt", has_tilt, tilt_servo),
             servo("Nod", has_nod, nod_servo), servo("Eye U-D", has_eye_ud, eye_ud_servo), servo("Eye L-R", has_eye_lr, eye_lr_servo) };
}

std::vector<Model::DefaultSubModel> DmxSkull::GetDefaultSubModels() const
{
    return PartSubModels(GetSubModelParts());
}

NodeBaseClass* DmxSkull::CreateSubModelNode(size_t idx) const
{
    if (NodeBaseClass* n = ServoSlots::SubModelNode(GetServoList(), *Nodes[idx], idx)) {
        return n;
    }
    if (has_color && (int)idx + 1 == eye_brightness_channel) {
        // Full on when lit, as the colour channels already carry the level. A
        // table rather than a Gate, so the DMX effect still writes raw values.
        static const auto lit = [] {
            auto t = std::make_shared<DmxChannelNode::HeightTable>();
            t->fill(255);
            (*t)[0] = 0;
            return std::shared_ptr<const DmxChannelNode::HeightTable>(t);
        }();
        return new DmxChannelNode(*Nodes[idx], DmxChannelNode::Kind::Height, 255, lit);
    }
    return DmxModel::CreateSubModelNode(idx);
}

const Servo* DmxSkull::SfxMainServo() const
{
    const std::pair<bool, const Servo*> order[] = { { has_jaw, jaw_servo.get() }, { has_nod, nod_servo.get() }, { has_tilt, tilt_servo.get() }, { has_pan, pan_servo.get() } };
    for (const auto& [has, servo] : order) {
        if (has && servo != nullptr && servo->GetChannel() > 0) {
            return servo;
        }
    }
    return nullptr;
}

SfxHeadInfo DmxSkull::GetSfxHeadInfo(int head) const
{
    SfxHeadInfo info;
    const Servo* main = SfxMainServo();
    if (head != 0 || main == nullptr) {
        return info;
    }
    info.variable = true;
    info.hasPan = has_pan && pan_servo.get() != main && pan_servo->GetChannel() > 0;
    info.hasTilt = has_tilt && tilt_servo.get() != main && tilt_servo->GetChannel() > 0;
    info.hasLights = has_color;
    info.x = screenLocation.GetWorldPos_X();
    info.y = screenLocation.GetWorldPos_Y();
    info.z = screenLocation.GetWorldPos_Z();
    return info;
}

void DmxSkull::WriteSfxHead(int head, const SfxHeadCommand& cmd, const SfxChannelSetter& set) const
{
    const Servo* main = SfxMainServo();
    if (head != 0 || main == nullptr) {
        return;
    }
    // `at` 0..1 across the servo's limits.
    auto move = [&](const Servo* s, float at) {
        if (s == nullptr || s->GetChannel() <= 0) {
            return;
        }
        const int lo = s->GetMinLimit();
        const int hi = std::max(lo, s->GetMaxLimit());
        // 0 tells a servo to stay where it is, so a limit of 0 is never sent as 0.
        const int raw = std::max(1, lo + (int)std::lround(std::clamp(at, 0.0f, 1.0f) * (float)(hi - lo)));
        const int ch = s->GetChannel() - 1;
        if (s->Is16Bit()) {
            set(ch, (uint8_t)std::clamp(raw >> 8, 0, 255));
            set(ch + 1, (uint8_t)(raw & 0xFF));
        } else {
            set(ch, (uint8_t)std::clamp(raw, 0, 255));
        }
    };
    const std::pair<bool, const Servo*> all[] = { { has_pan, pan_servo.get() }, { has_tilt, tilt_servo.get() }, { has_nod, nod_servo.get() },
                                                  { has_jaw, jaw_servo.get() }, { has_eye_ud, eye_ud_servo.get() }, { has_eye_lr, eye_lr_servo.get() } };
    for (const auto& [has, servo] : all) {
        if (!has) {
            continue;
        }
        if (servo == main) {
            move(servo, cmd.level);
        } else if (servo == pan_servo.get()) {
            move(servo, cmd.pan);
        } else if (servo == tilt_servo.get()) {
            move(servo, cmd.tilt);
        } else {
            move(servo, 0.5f);
        }
    }
    if (has_color && cmd.lights) {
        auto put = [&](int channel, uint8_t v) {
            if (channel > 0) {
                set(channel - 1, v);
            }
        };
        // The colour as the model's colour ability writes it (RGB, RGBW, a
        // wheel, ...); a channel it leaves alone keeps alpha 0.
        xlColorVector channels((size_t)GetNodeCount(), xlColor(0, 0, 0, 0));
        color_ability->SetColorPixels(cmd.color, channels);
        for (size_t ch = 0; ch < channels.size(); ++ch) {
            if (channels[ch].alpha != 0) {
                set((int)ch, channels[ch].red);
            }
        }
        put(eye_brightness_channel, (cmd.color.red | cmd.color.green | cmd.color.blue) != 0 ? 255 : 0);
    }
}

void DmxSkull::InitGroupMemberNodes(const std::string& type, const std::string& camera, const std::string& transform,
                                    std::vector<NodeBaseClassPtr>& newNodes, int& BufferWi, int& BufferHi, int stagger) const
{
    if (type != SFX_CHANNELS_BUFFER_STYLE) {
        DmxModel::InitGroupMemberNodes(type, camera, transform, newNodes, BufferWi, BufferHi, stagger);
        return;
    }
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
}

int DmxSkull::ServoIndex(const Servo* servo) const
{
    const Servo* all[] = { pan_servo.get(), tilt_servo.get(), nod_servo.get(), jaw_servo.get(), eye_ud_servo.get(), eye_lr_servo.get() };
    for (int i = 0; i < 6; ++i) {
        if (all[i] == servo) {
            return i;
        }
    }
    return -1;
}

float DmxSkull::PreviewServoPos(const std::string& preview, int64_t nowMs, const Servo* servo, bool active)
{
    const int index = ServoIndex(servo);
    if (!active || servo == nullptr || servo->GetChannel() <= 0 || index < 0) {
        return 0.0f;
    }
    float pos = _motion.Advance(preview, nowMs, index, *servo, [this](int ch) { return ch > 0 ? GetChannelValue(ch - 1, false) : 0; });
    if (servo->IsTranslate()) {
        pos /= GetBaseObjectScreenLocation().GetScaleMatrix().x;
    }
    return pos;
}

float DmxSkull::LastServoPos(const std::string& preview, const Servo* servo, bool active) const
{
    const int index = ServoIndex(servo);
    if (!active || servo == nullptr || servo->GetChannel() <= 0 || index < 0) {
        return 0.0f;
    }
    float pos = _motion.Last(preview, index, *servo, [this](int ch) { return ch > 0 ? GetChannelValue(ch - 1, false) : 0; });
    if (servo->IsTranslate()) {
        pos /= GetBaseObjectScreenLocation().GetScaleMatrix().x;
    }
    return pos;
}

int64_t DmxSkull::GetPreviewMemoryMs() const
{
    return ServoPreviewMotion::MemoryMs(GetServoList());
}

void DmxSkull::AdvancePreviewState(IModelPreview* preview)
{
    if (!HasValidServoChannels()) {
        return;
    }
    const std::string name = preview->getName();
    const int64_t now = preview->getCurrentFrameTime();
    for (const Servo* s : GetServoList()) {
        if (s != nullptr) {
            PreviewServoPos(name, now, s, true);
        }
    }
}

std::vector<ServoTimingIssue> DmxSkull::CheckOutputTiming(int numFrames, int frameMs,
                                                          const std::function<int(int frame, int ch)>& channel) const
{
    static const char* const kNames[] = { "pan", "tilt", "nod", "jaw", "eye up/down", "eye left/right" };
    std::vector<const Servo*> servos;
    std::vector<std::string> names;
    const auto all = GetServoList();
    for (size_t i = 0; i < all.size(); ++i) {
        if (all[i] != nullptr) {
            servos.push_back(all[i]);
            names.emplace_back(kNames[i]);
        }
    }
    return CheckServoTiming("Skull model", GetName(), servos, numFrames, frameMs,
                            [&channel](int frame, int ch) { return ch <= 0 ? 0 : channel(frame, ch - 1); }, names);
}

bool DmxSkull::HasValidServoChannels() const
{
    const int count = (int)Nodes.size();
    return !((has_jaw && jaw_servo->GetChannel() > count) ||
             (has_pan && pan_servo->GetChannel() > count) ||
             (has_tilt && tilt_servo->GetChannel() > count) ||
             (has_nod && nod_servo->GetChannel() > count) ||
             (has_eye_ud && eye_ud_servo->GetChannel() > count) ||
             (has_eye_lr && eye_lr_servo->GetChannel() > count));
}

void DmxSkull::ComputeServoMatrices(bool active, const std::function<float(Servo*, bool)>& servoPos,
                                    glm::mat4& head_matrix, glm::mat4& jaw_matrix, glm::mat4& eye_matrix) const
{
    float pan_pos = servoPos(pan_servo.get(), active && has_pan) + (active ? pan_orient : 0.0f);
    float tilt_pos = servoPos(tilt_servo.get(), active && has_tilt) + (active ? tilt_orient : 0.0f);
    float nod_pos = servoPos(nod_servo.get(), active && has_nod) + (active ? nod_orient : 0.0f);
    float jaw_pos = servoPos(jaw_servo.get(), active && has_jaw) + (active ? jaw_orient : 0.0f);
    float eye_x_pos = servoPos(eye_lr_servo.get(), active && has_eye_lr) + (active ? eye_lr_orient : 0.0f);
    float eye_y_pos = servoPos(eye_ud_servo.get(), active && has_eye_ud) + (active ? eye_ud_orient : 0.0f);

    glm::mat4 Identity = glm::mat4(1.0f);
    glm::mat4 pan_matrix = Identity;
    glm::mat4 tilt_matrix = Identity;
    glm::mat4 nod_matrix = Identity;
    glm::mat4 eye_x_matrix = Identity;
    glm::mat4 eye_y_matrix = Identity;
    jaw_matrix = Identity;

    if (has_jaw)
        jaw_servo->FillMotionMatrix(jaw_pos, jaw_matrix);
    if (has_pan)
        pan_servo->FillMotionMatrix(pan_pos, pan_matrix);
    if (has_tilt)
        tilt_servo->FillMotionMatrix(tilt_pos, tilt_matrix);
    if (has_nod)
        nod_servo->FillMotionMatrix(nod_pos, nod_matrix);
    if (has_eye_lr)
        eye_lr_servo->FillMotionMatrix(eye_x_pos, eye_x_matrix);
    if (has_eye_ud)
        eye_ud_servo->FillMotionMatrix(eye_y_pos, eye_y_matrix);

    head_matrix = pan_matrix * tilt_matrix * nod_matrix;
    eye_matrix = eye_x_matrix * eye_y_matrix;
}

std::vector<std::string> DmxSkull::GetMotionParts() const
{
    return { "Head", "Jaw" };
}

std::vector<const Mesh*> DmxSkull::GetMeshes() const
{
    std::vector<const Mesh*> res;
    for (const Mesh* m : { head_mesh.get(), jaw_mesh.get(), eye_l_mesh.get(), eye_r_mesh.get() }) {
        if (m != nullptr) {
            res.push_back(m);
        }
    }
    return res;
}

glm::mat4 DmxSkull::GetMeshPlacement() const
{
    // As DisplayModelOnWindow scales and shifts them in 3D
    return glm::translate(glm::scale(glm::mat4(1.0f), glm::vec3(0.7f)), glm::vec3(0.0f, -0.7f, 0.0f));
}

bool DmxSkull::GetPartLocalMotion(int index, bool is_3d, const std::string& preview, glm::mat4& motion) const
{
    if (index < 0 || index > 1 || !HasValidServoChannels()) {
        return false;
    }
    glm::mat4 head_matrix;
    glm::mat4 jaw_matrix;
    glm::mat4 eye_matrix;
    ComputeServoMatrices(true, [this, &preview](Servo* s, bool a) { return LastServoPos(preview, s, a); }, head_matrix, jaw_matrix, eye_matrix);

    // Same composition Mesh::Draw uses for the head and the jaw in DrawModel.
    glm::mat4 Identity(1.0f);
    glm::mat4 local;
    if (index == 0) {
        glm::vec3 offset(head_mesh->GetOffsetX(), head_mesh->GetOffsetY(), head_mesh->GetOffsetZ());
        local = glm::translate(Identity, offset) * head_matrix * glm::translate(Identity, -offset);
    } else {
        glm::vec3 offset(jaw_mesh->GetOffsetX(), jaw_mesh->GetOffsetY(), jaw_mesh->GetOffsetZ());
        glm::vec3 pivot(0.0f, 3.3f * jaw_mesh->GetRenderScaling(), 0.4f * jaw_mesh->GetRenderScaling());
        local = head_matrix * glm::translate(Identity, offset) * glm::translate(Identity, pivot) * jaw_matrix *
                glm::translate(Identity, -pivot) * glm::translate(Identity, -offset);
    }
    // DisplayModelOnWindow scales and shifts the skull meshes inside the model box.
    glm::mat4 place = glm::translate(glm::scale(Identity, glm::vec3(0.7f)), glm::vec3(0.0f, -0.7f, is_3d ? 0.0f : 0.5f));
    motion = place * local * glm::inverse(place);
    return true;
}

void DmxSkull::DisplayModelOnWindow(IModelPreview* preview, xlGraphicsContext* ctx,
                                    xlGraphicsProgram* sprogram, xlGraphicsProgram* tprogram, bool is_3d,
                                    const xlColor* c, bool allowSelected, bool wiring,
                                    bool highlightFirst, int highlightpixel,
                                    float* boundingBox)
{
    if (!IsActive())
        return;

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
    sprogram->addStep([this, is_3d](xlGraphicsContext* ctx) {
        ctx->PushMatrix();
        if (!is_3d) {
            //not 3d, flatten to the 0 plane
            ctx->ScaleViewMatrix(1.0, 1.0, 0.001f);
        }
        GetModelScreenLocation().ApplyModelViewMatrices(ctx);
        ctx->Scale(0.7f, 0.7f, 0.7f);
        ctx->Translate(0, -0.7f, is_3d ? 0 : 0.5f);
    });
    tprogram->addStep([this, is_3d](xlGraphicsContext* ctx) {
        ctx->PushMatrix();
        if (!is_3d) {
            //not 3d, flatten to the 0 plane
            ctx->ScaleViewMatrix(1.0f, 1.0f, 0.001f);
        }
        GetModelScreenLocation().ApplyModelViewMatrices(ctx);
        ctx->Scale(0.7f, 0.7f, 0.7f);
        ctx->Translate(0, -0.7f, is_3d ? 0 : 0.5f);
    });
    DrawModel(preview, ctx, sprogram, tprogram, is_3d, !allowSelected, c);
    sprogram->addStep([=](xlGraphicsContext* ctx) {
        ctx->PopMatrix();
    });
    tprogram->addStep([=](xlGraphicsContext* ctx) {
        ctx->PopMatrix();
    });
    if ((Selected() || (Highlighted() && is_3d)) && c != nullptr && allowSelected) {
        if (is_3d) {
            GetModelScreenLocation().DrawHandles(tprogram, preview->GetCameraZoomForHandles(), preview->GetHandleScale(), Highlighted(), IsFromBase());
        } else {
            GetModelScreenLocation().DrawHandles(tprogram, preview->GetCameraZoomForHandles(), preview->GetHandleScale(), IsFromBase());
        }
    }
}

void DmxSkull::DisplayEffectOnWindow(IModelPreview* preview, double pointSize)
{
    if (!IsActive() && preview->IsNoCurrentModel()) {
        return;
    }

    bool mustEnd = false;
    xlGraphicsContext* ctx = preview->getCurrentGraphicsContext();
    if (ctx == nullptr) {
        bool success = preview->StartDrawing(pointSize);
        if (success) {
            ctx = preview->getCurrentGraphicsContext();
            mustEnd = true;
        }
    }
    if (ctx) {
        int w, h;
        w = preview->getWidth(); h = preview->getHeight();
        float scaleX = float(w) * 0.95f / GetModelScreenLocation().RenderWi;
        float scaleY = float(h) * 0.95f / GetModelScreenLocation().RenderHt;

        float aspect = screenLocation.GetScaleX();
        aspect /= screenLocation.GetScaleY();
        if (scaleY < scaleX) {
            scaleX = scaleY * aspect;
        } else {
            scaleY = scaleX / aspect;
        }
        float ml, mb;
        GetMinScreenXY(ml, mb);
        ml += GetModelScreenLocation().RenderWi / 2;
        mb += GetModelScreenLocation().RenderHt / 2;

        preview->getCurrentTransparentProgram()->addStep([=](xlGraphicsContext* ctx) {
            ctx->PushMatrix();
            ctx->ScaleViewMatrix(1.0f, 1.0f, 0.001f);
            ctx->TranslateViewMatrix(w / 2.0f - (ml < 0.0f ? ml : 0.0f),
                                     h / 2.0f - (mb < 0.0f ? mb : 0.0f), 0.0f);
            ctx->ScaleViewMatrix(scaleX, scaleY, 1.0f);
            ctx->ScaleViewMatrix(0.5f, 0.5f, 0.5f);
            ctx->TranslateViewMatrix(0, -0.7f, 0.5f);
        });
        preview->getCurrentSolidProgram()->addStep([=](xlGraphicsContext* ctx) {
            ctx->PushMatrix();
            ctx->ScaleViewMatrix(1.0f, 1.0f, 0.0001f);
            ctx->TranslateViewMatrix(w / 2.0f - (ml < 0.0f ? ml : 0.0f),
                                     h / 2.0f - (mb < 0.0f ? mb : 0.0f), 0.0f);
            ctx->ScaleViewMatrix(scaleX, scaleY, 1.0f);
            ctx->ScaleViewMatrix(0.5f, 0.5f, 1.0f);
            ctx->TranslateViewMatrix(0, -0.7f, 0.5f);
        });
        DrawModel(preview, ctx, preview->getCurrentSolidProgram(), preview->getCurrentTransparentProgram(), false, true, nullptr);
        preview->getCurrentTransparentProgram()->addStep([=](xlGraphicsContext* ctx) {
            ctx->PopMatrix();
        });
        preview->getCurrentSolidProgram()->addStep([=](xlGraphicsContext* ctx) {
            ctx->PopMatrix();
        });
    }
    if (mustEnd) {
        preview->EndDrawing();
    }
}

std::list<std::string> DmxSkull::CheckModelSettings()
{
    std::list<std::string> res;

    int nodeCount = Nodes.size();

    if (has_color && eye_brightness_channel > nodeCount) {
        res.push_back(fmt::format("    ERR: Model {} eye brightness channel refers to a channel ({}) not present on the model which only has {} channels.", GetName(), eye_brightness_channel, nodeCount));
    }

    if (has_jaw && jaw_servo->GetChannel() > nodeCount) {
        res.push_back(fmt::format("    ERR: Model {} jaw servo channel refers to a channel ({}) not present on the model which only has {} channels.", GetName(), jaw_servo->GetChannel(), nodeCount));
    }
    if (has_pan && pan_servo->GetChannel() > nodeCount) {
        res.push_back(fmt::format("    ERR: Model {} pan servo channel refers to a channel ({}) not present on the model which only has {} channels.", GetName(), pan_servo->GetChannel(), nodeCount));
    }
    if (has_tilt && tilt_servo->GetChannel() > nodeCount) {
        res.push_back(fmt::format("    ERR: Model {} tilt servo channel refers to a channel ({}) not present on the model which only has {} channels.", GetName(), tilt_servo->GetChannel(), nodeCount));
    }
    if (has_nod && nod_servo->GetChannel() > nodeCount) {
        res.push_back(fmt::format("    ERR: Model {} nod servo channel refers to a channel ({}) not present on the model which only has {} channels.", GetName(), nod_servo->GetChannel(), nodeCount));
    }
    if (has_eye_ud && eye_ud_servo->GetChannel() > nodeCount) {
        res.push_back(fmt::format("    ERR: Model {} eye up/down servo channel refers to a channel ({}) not present on the model which only has {} channels.", GetName(), eye_ud_servo->GetChannel(), nodeCount));
    }
    if (has_eye_lr && eye_lr_servo->GetChannel() > nodeCount) {
        res.push_back(fmt::format("    ERR: Model {} eye left/right servo channel refers to a channel ({}) not present on the model which only has {} channels.", GetName(), eye_lr_servo->GetChannel(), nodeCount));
    }

    res.splice(res.end(), CheckPartSubModels(GetSubModelParts()));
    res.splice(res.end(), DmxModel::CheckModelSettings());
    return res;
}

void DmxSkull::DrawModel(IModelPreview* preview, xlGraphicsContext* ctx, xlGraphicsProgram* sprogram, xlGraphicsProgram* tprogram, bool is3d, bool active, const xlColor* c)
{
    size_t NodeCount = Nodes.size();

    // crash protection
    if (has_color && (eye_brightness_channel > (int)NodeCount ||
        !color_ability->IsValidModelSettings(this)))
    {
        DmxModel::DrawInvalid(sprogram, &(GetModelScreenLocation()), false, false);
        return;
    }

    if (!HasValidServoChannels()) {
        DmxModel::DrawInvalid(sprogram, &(GetModelScreenLocation()), false, false);
        return;
    }

    xlColor ccolor(xlWHITE);
    xlColor eye_color(xlWHITE);
    xlColor base_color(200, 200, 200);
    xlColor base_color2(150, 150, 150);
    xlColor color;
    if (c != nullptr) {
        color = *c;
    }

    xlColor color_angle;
    if( has_color && nullptr != color_ability ) {
        color_ability->GetColor(eye_color, transparency, blackTransparency, !active, c, Nodes);
    } else {
        eye_color = xlBLACK;
        Model::ApplyTransparency(eye_color, blackTransparency, blackTransparency);
    }

    int trans = color == xlBLACK ? blackTransparency : transparency;
    ApplyTransparency(ccolor, trans, trans);
    ApplyTransparency(base_color, trans, trans);
    ApplyTransparency(base_color2, trans, trans);

    glm::mat4 Identity = glm::mat4(1.0f);
    glm::mat4 head_matrix;
    glm::mat4 jaw_matrix;
    glm::mat4 eye_x_matrix;
    const std::string previewName = preview != nullptr ? preview->getName() : std::string();
    const int64_t now = preview != nullptr ? (int64_t)preview->getCurrentFrameTime() : 0;
    ComputeServoMatrices(active, [&](Servo* s, bool a) { return PreviewServoPos(previewName, now, s, a); }, head_matrix, jaw_matrix, eye_x_matrix);

    // Adjust scaling to render size of 1
    float jaw_pivot_y = 3.3f;
    float jaw_pivot_z = 0.4f;
    if (head_mesh->GetExists(this, ctx)) {
        float w = head_mesh->GetWidth();
        float scale = 1.0f / w;
        head_mesh->SetRenderScaling(scale);
        jaw_mesh->SetRenderScaling(scale);
        eye_l_mesh->SetRenderScaling(scale);
        eye_r_mesh->SetRenderScaling(scale);
        eye_l_mesh->SetOffsetX(-1.0f * scale);
        eye_l_mesh->SetOffsetY(4.5f * scale);
        eye_l_mesh->SetOffsetZ(3.2f * scale);
        eye_r_mesh->SetOffsetX(1.0f * scale);
        eye_r_mesh->SetOffsetY(4.5f * scale);
        eye_r_mesh->SetOffsetZ(3.2f * scale);
        jaw_pivot_y *= scale;
        jaw_pivot_z *= scale;
    }

    // Draw Meshs
    eye_l_mesh->SetColor(eye_color, "EyeColor");
    eye_r_mesh->SetColor(eye_color, "EyeColor");
    head_mesh->Draw(this, preview, sprogram, tprogram, Identity, head_matrix, false, 0, 0, 0, false, false);
    jaw_mesh->Draw(this, preview, sprogram, tprogram, head_matrix, jaw_matrix, false, 0, jaw_pivot_y, jaw_pivot_z, true, false);
    eye_l_mesh->Draw(this, preview, sprogram, tprogram, head_matrix, eye_x_matrix, false, 0, 0, 0, false, false);
    eye_r_mesh->Draw(this, preview, sprogram, tprogram, head_matrix, eye_x_matrix, false, 0, 0, 0, false, false);
}

void DmxSkull::SetupServo(Servo* _servo, int channel, float min_limit, float max_limit, float range_of_motion, bool _16bit)
{
    if (_servo != nullptr) {
        _servo->SetMinLimit(min_limit);
        _servo->SetMaxLimit(max_limit);
        _servo->SetRangeOfMotion(range_of_motion);
        _servo->Set16Bit(_16bit);
        _servo->SetChannel(channel);
    }
}

void DmxSkull::SetupSkulltronix()
{
    SetupServo(jaw_servo.get(), 9, 500, 750, -20, true);
    SetupServo(pan_servo.get(), 13, 400, 1100, 180, true);
    SetupServo(tilt_servo.get(), 19, 442, 836, -40, true);
    SetupServo(nod_servo.get(), 11, 452, 745, 58, true);
    SetupServo(eye_ud_servo.get(), 15, 575, 1000, 70, true);
    SetupServo(eye_lr_servo.get(), 17, 499, 878, -70, true);

    eye_brightness_channel = 23;
    jaw_orient = 0;
    pan_orient = 90;
    tilt_orient = -45;
    nod_orient = 29;
    eye_ud_orient = 35;
    eye_lr_orient = -35;

    SetNodeNames(",,,,,,,Power,Jaw,-Jaw Fine,Nod,-Nod Fine,Pan,-Pan Fine,Eye UD,-Eye UD Fine,Eye LR,-Eye LR Fine,Tilt,-Tilt Fine,-Torso,-Torso Fine,Eye Brightness,Eye Red,Eye Green,Eye Blue", true);
    setup_skulltronix = false;
}

void DmxSkull::GetPWMOutputs(std::map<uint32_t, PWMOutput> &channels) const {
    if (has_jaw) {
        jaw_servo->GetPWMOutputs(channels);
    }
    if (has_pan) {
        pan_servo->GetPWMOutputs(channels);
    }
    if (has_tilt) {
        tilt_servo->GetPWMOutputs(channels);
    }
    if (has_nod) {
        nod_servo->GetPWMOutputs(channels);
    }
    if (has_eye_ud) {
        eye_ud_servo->GetPWMOutputs(channels);
    }
    if (has_eye_lr) {
        eye_lr_servo->GetPWMOutputs(channels);
    }
    if (has_color) {
        color_ability->GetPWMOutputs(channels);
        if (eye_brightness_channel > 0) {
            channels[eye_brightness_channel] = PWMOutput(eye_brightness_channel, PWMOutput::Type::LED, 1, "Eye Brightness");
        }
    }
}

std::vector<std::string> DmxSkull::GenerateNodeNames() const {
    std::vector<std::string> names = DmxModel::GenerateNodeNames();

    auto nameServo = [&names](const Servo* servo, const char* name) {
        if (nullptr == servo || servo->GetChannel() <= 0 || servo->GetChannel() > (int)names.size()) {
            return;
        }
        names[servo->GetChannel() - 1] = name;
        if (servo->Is16Bit() && servo->GetChannel() < (int)names.size()) {
            names[servo->GetChannel()] = std::string(name) + " Fine";
        }
    };
    nameServo(pan_servo.get(), "Pan");
    nameServo(tilt_servo.get(), "Tilt");
    nameServo(nod_servo.get(), "Nod");
    nameServo(jaw_servo.get(), "Jaw");
    nameServo(eye_ud_servo.get(), "Eye U-D");
    nameServo(eye_lr_servo.get(), "Eye L-R");
    if (nullptr != color_ability) {
        color_ability->SetNodeNames(names, "Eye ");
    }
    if (eye_brightness_channel > 0 && eye_brightness_channel <= (int)names.size()) {
        names[eye_brightness_channel - 1] = "Eye Bright";
    }
    return names;
}

