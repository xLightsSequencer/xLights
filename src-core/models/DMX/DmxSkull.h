#pragma once

/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "DmxModel.h"
#include "ServoMotion.h"
#include "Servo.h"
#include <functional>

#include "Mesh.h"

class DmxSkull : public DmxModel
{
public:
    DmxSkull(const ModelManager& manager);
    virtual ~DmxSkull();

    enum SERVO_TYPE {
        JAW,
        PAN,
        TILT,
        NOD,
        EYE_UD,
        EYE_LR
    };

    virtual void DisplayModelOnWindow(IModelPreview* preview, xlGraphicsContext *ctx,
                                  xlGraphicsProgram *solidProgram, xlGraphicsProgram *transparentProgram, bool is_3d = false,
                                  const xlColor* color = nullptr, bool allowSelected = false, bool wiring = false,
                                  bool highlightFirst = false, int highlightpixel = 0,
                                  float *boundingBox = nullptr) override;
    virtual void DisplayEffectOnWindow(IModelPreview* preview, double pointSize) override;
    void DrawModel(IModelPreview* preview, xlGraphicsContext *ctx, xlGraphicsProgram *sprogram, xlGraphicsProgram *tprogram, bool is3d, bool active, const xlColor *c);


    bool Is16Bit() const { return _16bit; }
    bool IsMeshOnly() const { return mesh_only; }
    bool HasJaw() const { return has_jaw; }
    bool HasPan() const { return has_pan; }
    bool HasTilt() const { return has_tilt; }
    bool HasNod() const { return has_nod; }
    bool HasEyeLR() const { return has_eye_lr; }
    bool HasEyeUD() const { return has_eye_ud; }
    bool HasColor() const { return has_color; }
    void SetSkulltronix() { setup_skulltronix = true; }

    Servo* CreateServo(const std::string& name);
    Mesh* CreateMesh(const std::string& name, bool add_path = false);

    int GetJawOrient() const { return jaw_orient; }
    int GetPanOrient() const { return pan_orient; }
    int GetTiltOrient() const { return tilt_orient; }
    int GetNodOrient() const { return nod_orient; }
    int GetEyeUDOrient() const { return eye_ud_orient; }
    int GetEyeLROrient() const { return eye_lr_orient; }

    int GetEyeBrightnessChannel() const { return eye_brightness_channel; }
    int GetPanChannel() const
    {
        return pan_servo == nullptr ? 0 : pan_servo->GetChannel();
    }
    int GetPanMinLimit() const
    {
        return pan_servo == nullptr ? 0 : pan_servo->GetMinLimit();
    }
    int GetPanMaxLimit() const
    {
        return pan_servo == nullptr ? 0 : pan_servo->GetMaxLimit();
    }
    int GetTiltChannel() const
    {
        return tilt_servo == nullptr ? 0 : tilt_servo->GetChannel();
    }
    int GetTiltMinLimit() const
    {
        return tilt_servo == nullptr ? 0 : tilt_servo->GetMinLimit();
    }
    int GetTiltMaxLimit() const
    {
        return tilt_servo == nullptr ? 0 : tilt_servo->GetMaxLimit();
    }
    int GetNodChannel() const
    {
        return nod_servo == nullptr ? 0 : nod_servo->GetChannel();
    }
    int GetNodMinLimit() const
    {
        return nod_servo == nullptr ? 0 : nod_servo->GetMinLimit();
    }
    int GetNodMaxLimit() const
    {
        return nod_servo == nullptr ? 0 : nod_servo->GetMaxLimit();
    }
    int GetJawChannel() const
    {
        return jaw_servo == nullptr ? 0 : jaw_servo->GetChannel();
    }
    int GetJawMinLimit() const
    {
        return jaw_servo == nullptr ? 0 : jaw_servo->GetMinLimit();
    }
    int GetJawMaxLimit() const
    {
        return jaw_servo == nullptr ? 0 : jaw_servo->GetMaxLimit();
    }
    int GetEyeUDChannel() const
    {
        return eye_ud_servo == nullptr ? 0 : eye_ud_servo->GetChannel();
    }
    int GetEyeUDMinLimit() const
    {
        return eye_ud_servo == nullptr ? 0 : eye_ud_servo->GetMinLimit();
    }
    int GetEyeUDMaxLimit() const
    {
        return eye_ud_servo == nullptr ? 0 : eye_ud_servo->GetMaxLimit();
    }
    int GetEyeLRChannel() const
    {
        return eye_lr_servo == nullptr ? 0 : eye_lr_servo->GetChannel();
    }
    int GetEyeLRMinLimit() const
    {
        return eye_lr_servo == nullptr ? 0 : eye_lr_servo->GetMinLimit();
    }
    int GetEyeLRMaxLimit() const
    {
        return eye_lr_servo == nullptr ? 0 : eye_lr_servo->GetMaxLimit();
    }

    int GetDefaultOrient(SERVO_TYPE type) const { return default_orient[type]; }
    void SetEyeBrightnessChannel(int val) { eye_brightness_channel = val; }
    void SetJawOrient(int val) { jaw_orient = val; }
    void SetPanOrient(int val) { pan_orient = val; }
    void SetTiltOrient(int val) { tilt_orient = val; }
    void SetNodOrient(int val) { nod_orient = val; }
    void SetEyeUDOrient(int val) { eye_ud_orient = val; }
    void SetEyeLROrient(int val) { eye_lr_orient = val; }
    void SetHasJaw(bool val) {has_jaw = val; }
    void SetHasPan(bool val) {has_pan = val; }
    void SetHasTilt(bool val) {has_tilt = val; }
    void SetHasNod(bool val) {has_nod = val; }
    void SetHasEyeUD(bool val) {has_eye_ud = val; }
    void SetHasEyeLR(bool val) {has_eye_lr = val; }
    void SetHasColor(bool val) {has_color = val; }
    void SetIs16Bit(bool val) { _16bit = val; }
    void SetMeshOnly(bool val) { mesh_only = val; }

    Servo* GetJawServo() const { return jaw_servo.get(); }
    Servo* GetPanServo() const { return pan_servo.get(); }
    Servo* GetTiltServo() const { return tilt_servo.get(); }
    Servo* GetNodServo() const { return nod_servo.get(); }
    Servo* GetEyeUDServo() const { return eye_ud_servo.get(); }
    Servo* GetEyeLRServo() const { return eye_lr_servo.get(); }

    Mesh* GetHeadMesh() const { return head_mesh.get(); }
    Mesh* GetJawMesh() const { return jaw_mesh.get(); }
    Mesh* GetEyeLMesh() const { return eye_l_mesh.get(); }
    Mesh* GetEyeRMesh() const { return eye_r_mesh.get(); }

    virtual void GetPWMOutputs(std::map<uint32_t, PWMOutput> &channels) const override;

    void Accept(BaseObjectVisitor &visitor) const override { return visitor.Visit(*this); }

    virtual std::vector<std::string> GenerateNodeNames() const override;

    [[nodiscard]] std::vector<std::string> GetMotionParts() const override;
    // The skull's servos (pan, tilt, nod, jaw, eye up/down, eye left/right),
    // nullptr for the ones it doesn't have.
    [[nodiscard]] std::vector<const Servo*> GetServoList() const;
    // Eyes and the servos, with no channels for the ones it doesn't have.
    [[nodiscard]] std::vector<SubModelPart> GetSubModelParts() const;
    // One for each servo it has, and Eyes: their colour and brightness on one
    // pixel.
    [[nodiscard]] std::vector<DefaultSubModel> GetDefaultSubModels() const override;
    [[nodiscard]] NodeBaseClass* CreateSubModelNode(size_t idx) const override;
    // SFX effect: the skull is one head. Its level is its main motion, the
    // jaw (else nod, else tilt, else pan); pan and tilt take the aim, the
    // other servos rest at the middle of their limits, and the eyes are its
    // lights.
    [[nodiscard]] int GetSfxHeadCount() const override { return SfxMainServo() != nullptr ? 1 : 0; }
    [[nodiscard]] SfxHeadInfo GetSfxHeadInfo(int head) const override;
    void WriteSfxHead(int head, const SfxHeadCommand& cmd, const SfxChannelSetter& set) const override;
    void InitGroupMemberNodes(const std::string& type, const std::string& camera, const std::string& transform,
                              std::vector<NodeBaseClassPtr>& newNodes, int& BufferWi, int& BufferHi, int stagger) const override;
    // Servos and cylinders with a travel time keep moving between frames.
    [[nodiscard]] int64_t GetPreviewMemoryMs() const override;
    void AdvancePreviewState(IModelPreview* preview) override;
    // Check Sequence: `channel(frame, ch)` reads 0-based channel `ch` of
    // this model at `frame`.
    [[nodiscard]] std::vector<ServoTimingIssue> CheckOutputTiming(int numFrames, int frameMs,
                                                                  const std::function<int(int frame, int ch)>& channel) const;
protected:
    virtual void InitModel() override;

    // A servo's position in the preview called `preview` at `nowMs`, after
    // its travel time; LastServoPos reads the last one drawn there.
    float PreviewServoPos(const std::string& preview, int64_t nowMs, const Servo* servo, bool active);
    [[nodiscard]] float LastServoPos(const std::string& preview, const Servo* servo, bool active) const;
    [[nodiscard]] int ServoIndex(const Servo* servo) const;
    [[nodiscard]] const Servo* SfxMainServo() const;
    bool HasValidServoChannels() const;
    void ComputeServoMatrices(bool active, const std::function<float(Servo*, bool)>& servoPos,
                              glm::mat4& head_matrix, glm::mat4& jaw_matrix, glm::mat4& eye_matrix) const;
    [[nodiscard]] std::vector<const Mesh*> GetMeshes() const override;
    [[nodiscard]] glm::mat4 GetMeshPlacement() const override;
    bool GetPartLocalMotion(int index, bool is_3d, const std::string& preview, glm::mat4& motion) const override;

    virtual std::list<std::string> CheckModelSettings() override;

    std::unique_ptr<Mesh> head_mesh = nullptr;
    std::unique_ptr<Mesh> jaw_mesh = nullptr;
    std::unique_ptr<Mesh> eye_l_mesh = nullptr;
    std::unique_ptr<Mesh> eye_r_mesh = nullptr;
    std::unique_ptr<Servo> pan_servo = nullptr;
    std::unique_ptr<Servo> tilt_servo = nullptr;
    std::unique_ptr<Servo> nod_servo = nullptr;
    std::unique_ptr<Servo> jaw_servo = nullptr;
    std::unique_ptr<Servo> eye_ud_servo = nullptr;
    std::unique_ptr<Servo> eye_lr_servo = nullptr;
    ServoPreviewMotion _motion;
    bool _16bit = true;
    std::string obj_path;
    int eye_brightness_channel {0};
    int default_channels[6];
    int default_min_limit[6];
    int default_max_limit[6];
    float default_orient[6];
    int jaw_orient {0};
    int pan_orient {90};
    int tilt_orient {-20};
    int nod_orient {29};
    int eye_ud_orient {35};
    int eye_lr_orient {-35};
    bool has_jaw {true};
    bool has_pan {true};
    bool has_tilt{true};
    bool has_nod{true};
    bool has_eye_ud{true};
    bool has_eye_lr{true};
    bool has_color{true};
    bool setup_skulltronix {false};
    bool mesh_only {false};
    float default_range_of_motion[6];
    std::string default_node_names;

private:
    void SetupSkulltronix();
    void SetupServo(Servo* _servo, int channel, float min_limit, float max_limit, float range_of_motion, bool _16bit);
    std::unique_ptr<Servo> CreateServo(const std::string& name, int type, const std::string& style);
    std::unique_ptr<Mesh> CreateMesh(const std::string& name, const std::string& objfile);
};

