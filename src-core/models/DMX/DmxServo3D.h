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

#include "ServoMotion.h"

class Mesh;
class Servo;

class DmxServo3d : public DmxServoBase
{
public:
    DmxServo3d(const ModelManager& manager);
    [[nodiscard]] std::vector<const Servo*> GetServoList() const override;
    virtual ~DmxServo3d();

    virtual void DisplayModelOnWindow(IModelPreview* preview, xlGraphicsContext *ctx,
                                      xlGraphicsProgram *solidProgram, xlGraphicsProgram *transparentProgram, bool is_3d = false,
                                      const xlColor* color = nullptr, bool allowSelected = false, bool wiring = false,
                                      bool highlightFirst = false, int highlightpixel = 0,
                                      float *boundingBox = nullptr) override;
    virtual void DisplayEffectOnWindow(IModelPreview* preview, double pointSize) override;

    virtual std::list<std::string> CheckModelSettings() override;

    const Servo* GetAxis(int num) { return num < num_servos ? servos[num].get() : servos[0].get(); }
    Servo* GetServo(int num) const { return num < num_servos ? servos[num].get() : servos[0].get(); }
    Mesh* GetStaticMesh(int num) const { return num < num_static ? static_meshs[num].get() : static_meshs[0].get(); }
    Mesh* GetMotionMesh(int num) const { return num < num_motion ? motion_meshs[num].get() : motion_meshs[0].get(); }
    int GetNumServos() const { return num_servos; }
    int GetNumStatic() const { return num_static; }
    int GetNumMotion() const { return num_motion; }
    void UpdateNodeNames() { update_node_names = true; }
    void UpdateBits() { update_bits = true; }
    bool Is16Bit() const { return _16bit; }
    float GetBrightness() const { return brightness; }
    int GetMeshLink(int idx) const { return mesh_links[idx]; }
    int GetServoLink(int idx) const { return servo_links[idx]; }

    void SetNumServos(int val);
    void SetNumStatic(int val);
    void SetNumMotion(int val);
    void SetIs16Bit(bool val) { _16bit = val; }
    void SetBrightness(float val) {brightness = val; }
    bool GetShowPivot() const { return show_pivot; }
    void SetShowPivot(bool val) { show_pivot = val; }

    Mesh* CreateStaticMesh(const std::string& name, int idx);
    Mesh* CreateMotionMesh(const std::string& name, int idx);
    Servo* CreateServo(const std::string& name, int idx);
    void SetMeshLink(int idx, int val) { mesh_links[idx] = val; }
    void SetServoLink(int idx, int val) { servo_links[idx] = val; }

    void GetPWMOutputs(std::map<uint32_t, PWMOutput> &channels) const override;

    [[nodiscard]] std::vector<std::string> GetMotionParts() const override;

    void Accept(BaseObjectVisitor &visitor) const override { return visitor.Visit(*this); }

protected:
    virtual void InitModel() override;
    void DrawModel(IModelPreview* preview, xlGraphicsContext *ctx, xlGraphicsProgram *sprogram, xlGraphicsProgram *tprogram, bool active);
    bool GetPartLocalMotion(int index, bool is_3d, const std::string& preview, glm::mat4& motion) const override;
    [[nodiscard]] std::vector<const Mesh*> GetMeshes() const override;
    bool HasValidServoSetup() const;
    // From the servo positions, fills for each motion mesh the motion its own
    // servos give it (own, following Servo Linkage) and the motion of the
    // meshes it hangs from (carried, following Mesh Linkage). Mesh i is drawn
    // at carried[i] * offset * pivot * own[i] * pivot^-1, so a linked mesh
    // swings about each parent's pivot as well as turning about its own.
    void ComputeMotionMatrices(const float* servo_pos, glm::mat4* own, glm::mat4* carried) const;
    // A mesh's own motion in model space: own about its pivot, at its offset.
    glm::mat4 MeshMotion(int mesh, const glm::mat4& own) const;

    float brightness = 100.0f;

private:
    static constexpr int SUPPORTED_SERVOS = 24;

    bool update_node_names = false;
    bool update_bits = false;
    int num_servos = 1;
    int num_static = 1;
    int num_motion = 1;
    bool _16bit = true;
    bool show_pivot = false;
    std::vector<std::unique_ptr<Mesh>> static_meshs;
    std::vector<std::unique_ptr<Mesh>> motion_meshs;
    std::vector<std::unique_ptr<Servo>> servos;
    int servo_links[SUPPORTED_SERVOS];
    int mesh_links[SUPPORTED_SERVOS];
};

