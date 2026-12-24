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

#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>
#include <glm/glm.hpp>
#include "../../graphics/tiny_obj_loader.h"
#include "Color.h"

class BaseObject;

class IModelPreview;
class xlGraphicsContext;
class xlGraphicsProgram;
class xlMesh;
class xlMeshFilePrefetch;

class Mesh
{
public:
    Mesh(const std::string _name);
    virtual ~Mesh();

    void Init(BaseObject* base, bool set_size);
    bool GetExists(BaseObject* base, xlGraphicsContext *ctx);
    bool HasObjFile() const { return !_objFile.empty(); }
    // Its file is still downloading, so a later draw will load it.
    bool IsWaitingForFile() const;
    // The corners of the box around what Draw draws with nothing moved, once the mesh is loaded.
    void AppendCorners(std::vector<glm::vec3>& points) const;

    void Draw(BaseObject* base, IModelPreview* preview, xlGraphicsProgram *sprogram, xlGraphicsProgram *tprogram,
            glm::mat4& base_matrix, glm::mat4& motion_matrix,
            bool show_empty, float pivot_offset_x = 0, float pivot_offset_y = 0, float pivot_offset_z = 0,
            bool rotation = false, bool use_pivot = false);

    void Draw(BaseObject* base, IModelPreview* preview, xlGraphicsProgram *sprogram, xlGraphicsProgram *tprogram,     glm::mat4& base_matrix, glm::mat4& trans_matrix, float xrot, float yrot, float zrot,
            bool show_empty, float pivot_offset_x, float pivot_offset_y, float pivot_offset_z,
            bool rotation, bool use_pivot);

    void SetLink(Mesh* val) { link = val; }
    Mesh* GetLink() { return link; }

    float GetWidth() const { return width; }
    float GetHeight() const { return height; }
    float GetDepth() const { return depth; }
    float GetMinY() const { return min_y; }
    void SetHalfHeight() { half_height = 0.5f; }

    std::string GetName() const { return base_name; }
    std::string GetObjFile() const { return _objFile; }
    float GetBrightness() const { return brightness; }
    bool GetMeshOnly() const { return mesh_only; }
    float GetScaleX() const { return scalex; }
    float GetScaleY() const { return scaley; }
    float GetScaleZ() const { return scalez; }
    float GetRotateX() const { return rotatex; }
    float GetRotateY() const { return rotatey; }
    float GetRotateZ() const { return rotatez; }
    float GetOffsetX() const { return offset_x; }
    float GetOffsetY() const { return offset_y; }
    float GetOffsetZ() const { return offset_z; }

    float GetRenderWidth() const { return render_width; }
    float GetRenderHeight() const { return render_height; }
    float GetRenderDepth() const { return render_depth; }
    void SetRenderWidth(float w) { render_width = w; }
    void SetRenderHeight(float h) { render_height = h; }
    void SetRenderDepth(float d) { render_depth = d; }

    void SetRenderScaling(float s);
    float GetRenderScaling() const { return rscale; }
    void SetMeshOnly(bool val) { mesh_only = val; }
    void SetBrightness(float bright) { brightness = bright; }

    void SetObjFile(const std::string& file) { _objFile = file; }
    void NotifyObjFileChanged() { obj_loaded = false; obj_exists = false; if (controls_size) { recalc_size = true; } }
    void SetScaleX(float val) { scalex = val; }
    void SetScaleY(float val) { scaley = val; }
    void SetScaleZ(float val) { scalez = val; }
    void SetRotateX(float val) { rotatex = val; }
    void SetRotateY(float val) { rotatey = val; }
    void SetRotateZ(float val) { rotatez = val; }
    void SetOffsetX(float val) { offset_x = val; }
    void SetOffsetY(float val) { offset_y = val; }
    void SetOffsetZ(float val) { offset_z = val; }

    void SetColor(const xlColor& _color, const std::string _name) { new_color = _color; update_color = true; color_name = _name; }

protected:

    void loadObject(BaseObject* base, xlGraphicsContext *ctx);

private:
    std::string _objFile {""};
    float width = 1.0f;
    float height = 1.0f;
    float depth = 1.0f;
    float min_y = 0.0f;
    float render_width = 1.0f;
    float render_height = 1.0f;
    float render_depth = 1.0f;
    float brightness = 100.0f;
    bool obj_loaded = false;
    bool mesh_only = false;
    bool obj_exists = false;
    bool controls_size = false;
    bool recalc_size = true;
    bool update_color = false;
    std::string color_name;
    xlColor new_color = xlBLACK;
    xlColor last_color = xlBLACK;
    bool color_applied = false;
    float offset_x = 0.0f;
    float offset_y = 0.0f;
    float offset_z = 0.0f;
    float scalex = 1.0f;
    float scaley = 1.0f;
    float scalez = 1.0f;
    float rotatex = 0.0f;
    float rotatey = 0.0f;
    float rotatez = 0.0f;
    float half_height = 1.0f;
    float rscale = 1.0f;
    std::string base_name;

    // The OBJ's own box, which needn't be centred; none until a usable file is loaded
    std::optional<std::pair<glm::vec3, glm::vec3>> obj_bounds;
    bool waiting_for_file = false;

    Mesh* link = nullptr;
    std::unique_ptr<xlMesh> mesh3d {nullptr};
    std::unique_ptr<xlMeshFilePrefetch> prefetch;
};
