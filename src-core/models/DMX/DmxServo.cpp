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

#include "DmxServo.h"
#include "DmxImage.h"
#include "Servo.h"

#include "../../graphics/IModelPreview.h"
#include "../ModelManager.h"
#include "../../graphics/xlGraphicsContext.h"
#include "../../graphics/xlGraphicsAccumulators.h"
#include "xLightsVersion.h"
#include "../../render/UICallbacks.h"
#include "UtilFunctions.h"
#include "../../XmlSerializer/XmlNodeKeys.h"
#include <log.h>
#include "../../graphics/IModelPreview.h"

static const int SUPPORTED_SERVOS = 24;

DmxServo::DmxServo(const ModelManager &manager)
    : DmxServoBase(manager)
{
    DisplayAs = DisplayAsType::DmxServo;
}

DmxServo::~DmxServo()
{
}

void DmxServo::SetNumServos(int val)
{
    num_servos = val;
    if ((int)servos.size() < num_servos) {
        servos.resize(num_servos);
    }
    if ((int)static_images.size() < num_servos) {
        static_images.resize(num_servos);
    }
    if ((int)motion_images.size() < num_servos) {
        motion_images.resize(num_servos);
    }
}

DmxImage* DmxServo::CreateStaticImage(const std::string& name, int idx)
{
    static_images[idx] = std::make_unique<DmxImage>(name);
    return static_images[idx].get();
}

DmxImage* DmxServo::CreateMotionImage(const std::string& name, int idx)
{
    motion_images[idx] = std::make_unique<DmxImage>(name);
    return motion_images[idx].get();
}

Servo* DmxServo::CreateServo(const std::string& name, int idx)
{
    servos[idx] = std::make_unique<Servo>(name, true);
    return servos[idx].get();
}

void DmxServo::InitModel()
{
    int min_channels = num_servos * (_16bit ? 2 : 1);

    if (_dmxChannelCount < min_channels) {
        UpdateChannelCount(min_channels, false);
        std::string msg = fmt::format("Channel count increased to {} to accommodate {} servos at {} bits.", min_channels, num_servos, _16bit ? 16 : 8);
        if (auto* ui = GetModelManager().GetUICallbacks()) {
            ui->ShowMessage(msg, "Minimum Channel Violation");
        }
    }

    DmxModel::InitModel();

    screenLocation.SetRenderSize(1, 1, 1);

    // resize vector arrays
    if ((int)static_images.size() != num_servos) {
        static_images.resize(num_servos);
    }
    if ((int)motion_images.size() != num_servos) {
        motion_images.resize(num_servos);
    }
    if ((int)servos.size() != num_servos) {
        servos.resize(num_servos);
    }

    // create any missing servos
    for (int i = 0; i < num_servos; ++i) {
        if (static_images[i] == nullptr) {
            std::string new_name = "StaticImage" + std::to_string(i + 1);
            static_images[i] = std::make_unique<DmxImage>(new_name);
        }
        if (motion_images[i] == nullptr) {
            std::string new_name = "MotionImage" + std::to_string(i + 1);
            motion_images[i] = std::make_unique<DmxImage>(new_name);
            motion_images[i]->SetOffsetZ(i * 0.01f); // offset on creation so its not hidden
        }
        if (servos[i] == nullptr) {
            std::string new_name = "Servo" + std::to_string(i + 1);
            servos[i] = std::make_unique<Servo>(new_name, true);
            servos[i]->SetChannel(_16bit ? i * 2 + 1 : i + 1);
        }
    }

    for (auto it = servos.begin(); it != servos.end(); ++it) {
        (*it)->Init(this);
        (*it)->Set16Bit(_16bit);
    }

    for (auto it = static_images.begin(); it != static_images.end(); ++it) {
        (*it)->Init(this);
    }

    for (auto it = motion_images.begin(); it != motion_images.end(); ++it) {
        (*it)->Init(this);
    }

    // create node names
    std::string names = "";
    int index = 1;
    for (auto it = servos.begin(); it != servos.end(); ++it) {
        if (!names.empty()) {
            names += ",";
        }
        if (_16bit) {
            names += "Servo" + std::to_string(index) + ",-Servo" + std::to_string(index);
        } else {
            names += "Servo" + std::to_string(index);
        }
        index++;
    }
    SetNodeNames(names, update_node_names);
    update_node_names = false;
}

void DmxServo::DisplayModelOnWindow(IModelPreview* preview, xlGraphicsContext* ctx,
                                    xlGraphicsProgram* solidProgram, xlGraphicsProgram* transparentProgram, bool is_3d,
                                    const xlColor* c, bool allowSelected, bool wiring,
                                    bool highlightFirst, int highlightpixel,
                                    float* boundingBox)
{
    if (!IsActive())
        return;

    screenLocation.PrepareToDraw(is_3d, allowSelected);
    PreparePreviewMotion(is_3d, allowSelected, preview);
    screenLocation.UpdateBoundingBox(Nodes);
    if (boundingBox) {
        boundingBox[0] = -0.5;
        boundingBox[1] = -0.5;
        boundingBox[2] = -0.5;
        boundingBox[3] = 0.5;
        boundingBox[4] = 0.5;
        boundingBox[5] = 0.5;
    }

    xlGraphicsProgram* program = transparentProgram;
    program->addStep([is_3d, this](xlGraphicsContext* ctx) {
        ctx->PushMatrix();
        if (!is_3d) {
            //not 3d, flatten to the 0 plane
            ctx->Scale(1.0, 1.0, 0.0);
        }
        GetModelScreenLocation().ApplyModelViewMatrices(ctx);
    });
    DrawModel(preview, ctx, program, c, !allowSelected);
    program->addStep([=](xlGraphicsContext* ctx) {
        ctx->PopMatrix();
    });
    if ((Selected()|| (Highlighted() && is_3d)) && c != nullptr && allowSelected) {
        if (is_3d) {
            GetModelScreenLocation().DrawHandles(transparentProgram, preview->GetCameraZoomForHandles(), preview->GetHandleScale(), Highlighted(), IsFromBase());
        } else {
            GetModelScreenLocation().DrawHandles(transparentProgram, preview->GetCameraZoomForHandles(), preview->GetHandleScale(), IsFromBase());
        }
    }
}

void DmxServo::DisplayEffectOnWindow(IModelPreview* preview, double pointSize)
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
        float scaleX = float(w) * 0.95 / GetModelScreenLocation().RenderWi;
        float scaleY = float(h) * 0.95 / GetModelScreenLocation().RenderHt;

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
            ctx->Translate(w / 2.0f - (ml < 0.0f ? ml : 0.0f),
                           h / 2.0f - (mb < 0.0f ? mb : 0.0f), 0.0f);
            ctx->Scale(scaleX, scaleY, 1.0);
        });
        DrawModel(preview, ctx, preview->getCurrentTransparentProgram(), nullptr, true);
        preview->getCurrentTransparentProgram()->addStep([=](xlGraphicsContext* ctx) {
            ctx->PopMatrix();
        });
    }
    if (mustEnd) {
        preview->EndDrawing();
    }
}

std::list<std::string> DmxServo::CheckModelSettings()
{
    std::list<std::string> res;

    int nodeCount = Nodes.size();
    int min_channels = num_servos * (_16bit ? 2 : 1);

    if (min_channels > nodeCount) {
        res.push_back(fmt::format("    ERR: Model {} requires more channels {} than have been allocated to it {}.", GetName(), min_channels, nodeCount));
    }
    if ((int)motion_images.size() < num_servos) {
        res.push_back(fmt::format("    ERR: Model {} Insufficient images defined {} when {} required.", GetName(), motion_images.size(), num_servos));
    }
    int i = 1;
    for (const auto& it : servos) {
        if (it->GetChannel() > nodeCount) {
            res.push_back(fmt::format("    ERR: Model {} servo {} is assigned to channel {} but the model only has {} channels.", GetName(), i, it->GetChannel(), nodeCount));
        }
        if (it->GetDrive() == Servo::Drive::PneumaticDouble) {
            if (it->GetRetractChannel() <= 0) {
                res.push_back(fmt::format("    ERR: Model {} servo {} is a double-acting cylinder but has no retract channel.", GetName(), i));
            } else if (it->GetRetractChannel() > nodeCount) {
                res.push_back(fmt::format("    ERR: Model {} servo {} retract valve is assigned to channel {} but the model only has {} channels.", GetName(), i, it->GetRetractChannel(), nodeCount));
            }
        }
        i++;
    }

    res.splice(res.end(), CheckServoSubModels());
    res.splice(res.end(), Model::CheckModelSettings());
    return res;
}

bool DmxServo::HasValidServoSetup() const
{
    int min_channels = num_servos * (_16bit ? 2 : 1);
    if (min_channels > (int)Nodes.size()) {
        return false;
    }
    if ((int)motion_images.size() < num_servos) {
        return false;
    }
    for (const auto& it : servos) {
        if (it->GetChannel() > (int)Nodes.size()) {
            return false;
        }
    }
    return true;
}

std::vector<std::string> DmxServo::GetMotionParts() const
{
    std::vector<std::string> parts;
    for (int i = 0; i < num_servos && i < (int)servos.size(); ++i) {
        parts.push_back("Servo " + std::to_string(i + 1));
    }
    return parts;
}

bool DmxServo::GetPartLocalMotion(int index, bool is_3d, const std::string& preview, glm::mat4& motion) const
{
    if (index < 0 || index >= (int)servos.size() || !HasValidServoSetup()) {
        return false;
    }
    const Servo* servo = servos[index].get();
    float servo_pos = 0.0f;
    if (servo->GetChannel() > 0) {
        servo_pos = LastPosition(preview, index, *servo);
    }
    glm::mat4 servoMatrix(1.0f);
    servo->FillMotionMatrix(servo_pos, servoMatrix);

    // DmxImage::Draw applies the motion inside the image's own transform,
    // around the pivot when rotating.
    const glm::mat4 image = motion_images[index]->GetBaseMatrix();
    if (std::abs(glm::determinant(image)) < 1e-12f) {
        return false;
    }
    if (servo->IsRotate()) {
        glm::mat4 Identity(1.0f);
        glm::mat4 pivotToZero = glm::translate(Identity, glm::vec3(-servo->GetPivotOffsetX(), -servo->GetPivotOffsetY(), 0.0f));
        glm::mat4 pivotBack = glm::translate(Identity, glm::vec3(servo->GetPivotOffsetX(), servo->GetPivotOffsetY(), 0.0f));
        servoMatrix = pivotBack * servoMatrix * pivotToZero;
    }
    motion = image * servoMatrix * glm::inverse(image);
    return true;
}

void DmxServo::DrawModel(IModelPreview* preview, xlGraphicsContext* ctx, xlGraphicsProgram* program, const xlColor* c, bool active)
{
    // crash protection
    if (!HasValidServoSetup()) {
        DmxModel::DrawInvalid(program, &(GetModelScreenLocation()), false, false);
        return;
    }

    float servo_pos[SUPPORTED_SERVOS] = { 0.0f };

    for (int i = 0; i < (int)servos.size(); ++i) {
        //need to layer the images via slight Z offsets or they blend together and don't appear.
        glm::mat4 motionMatrix = glm::mat4(1.0f);
        motionMatrix = glm::translate(motionMatrix, glm::vec3(0, 0, 0.2 * float(i)));
        static_images[i]->Draw(this, preview, program, motionMatrix, transparency, brightness, !motion_images[i]->GetExists(), 0, 0, false, false);
        if (servos[i]->GetChannel() > 0 && active) {
            servo_pos[i] = PreviewPosition(preview, i, *servos[i]);
        }
        servos[i]->FillMotionMatrix(servo_pos[i], motionMatrix);
        motionMatrix = glm::translate(motionMatrix, glm::vec3(0, 0, 0.2 * float(i) + 0.1));
        motion_images[i]->Draw(this, preview, program, motionMatrix,
                               transparency, brightness, !static_images[i]->GetExists(),
                               servos[i]->GetPivotOffsetX(), servos[i]->GetPivotOffsetY(),
                               servos[i]->IsRotate(), !active);
    }
}

void DmxServo::GetPWMOutputs(std::map<uint32_t, PWMOutput> &channels) const {
    DmxModel::GetPWMOutputs(channels);
    for (auto &s : servos) {
        s->GetPWMOutputs(channels);
    }
}

std::vector<const Servo*> DmxServo::GetServoList() const {
    std::vector<const Servo*> list;
    for (int i = 0; i < num_servos && i < (int)servos.size(); ++i) {
        list.push_back(servos[i].get());
    }
    return list;
}
