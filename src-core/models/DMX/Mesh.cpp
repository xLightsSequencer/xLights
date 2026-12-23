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
#include <filesystem>

#include "DmxModel.h"
#include "Mesh.h"
#include "UtilFunctions.h"
#include "utils/ExternalHooks.h"
#include "../../graphics/IModelPreview.h"
#include <log.h>

#include <glm/gtc/quaternion.hpp>
#include <glm/gtx/quaternion.hpp>

#include "../../graphics/tiny_obj_loader.h"
#include "../../graphics/xlMesh.h"
#include "../../graphics/xlGraphicsContext.h"

Mesh::Mesh(const std::string _name)
: base_name(_name)
{
}

Mesh::~Mesh()
{
}

void Mesh::SetRenderScaling(float s) {
    rscale = s;
}

void Mesh::Init(BaseObject* base, bool set_size) {

    if (brightness > 100) {
        brightness = 100;
    } else if (brightness < 0) {
        brightness = 0;
    }

    if (scalex < 0) {
        scalex = 1.0f;
    }
    if (scaley < 0) {
        scaley = 1.0f;
    }
    if (scalez < 0) {
        scalez = 1.0f;
    }

    if (rotatex < -180.0f || rotatex > 180.0f) {
        rotatex = 0.0f;
    }
    if (rotatey < -180.0f || rotatey > 180.0f) {
        rotatey = 0.0f;
    }
    if (rotatez < -180.0f || rotatez > 180.0f) {
        rotatez = 0.0f;
    }

    controls_size = set_size;
    if (controls_size) {
        width = render_width;
        height = render_height;
        depth = render_depth;
        // Skip until the obj is actually loaded (render_width/height/depth
        // are still Mesh's 1.0f defaults before then), and scale by this
        // mesh's own ScaleX/Y/Z to match the formula Draw()'s recalc block
        // feeds into AdjustRenderSize(). InitModel() re-runs this on
        // essentially every property-grid edit; any mismatch with Draw()'s
        // numbers reads as a genuine resize and silently wipes the model's
        // own ScaleX/Y/Z back to 1.0.
        if (obj_loaded) {
            base->GetBaseObjectScreenLocation().SetRenderSize(width * scalex, height * scaley * half_height, depth * scalez);
        }
    }
}

void Mesh::loadObject(BaseObject* base, xlGraphicsContext *ctx) {
    if (!prefetch) {
        prefetch = std::make_unique<xlMeshFilePrefetch>();
    }
    waiting_for_file = !prefetch->Ready(_objFile);
    if (waiting_for_file) {
        return;
    }
    if (FileExists(_objFile)) {
        
        obj_exists = true;
                
        spdlog::debug("Loading mesh model file {}.", _objFile);
        mesh3d = ctx->loadMeshFromObjFile(_objFile);
        color_applied = false;
        obj_bounds.reset();
        // An empty or damaged file leaves the bounds inside out: keep the size we had.
        if (mesh3d->GetXMax() >= mesh3d->GetXMin() && mesh3d->GetYMax() >= mesh3d->GetYMin() && mesh3d->GetZMax() >= mesh3d->GetZMin()) {
            width = mesh3d->GetXMax() - mesh3d->GetXMin();
            height = mesh3d->GetYMax() - mesh3d->GetYMin();
            depth = mesh3d->GetZMax() - mesh3d->GetZMin();
            min_y = mesh3d->GetYMin();
            obj_bounds.emplace(glm::vec3(mesh3d->GetXMin(), mesh3d->GetYMin(), mesh3d->GetZMin()),
                               glm::vec3(mesh3d->GetXMax(), mesh3d->GetYMax(), mesh3d->GetZMax()));
        } else if (width < 0.0f || height < 0.0f || depth < 0.0f) {
            // Saved by a version that took the size from those bounds.
            width = height = depth = 1.0f;
        }
        obj_loaded = true;
        
        std::string name = base->GetName() + ":" + base_name;
        mesh3d->SetName(name);
    }
}
bool Mesh::IsWaitingForFile() const {
    return waiting_for_file && prefetch && !prefetch->Failed();
}

void Mesh::AppendCorners(std::vector<glm::vec3>& points) const {
    if (!obj_loaded || !obj_bounds) {
        return;
    }
    const auto& [lo, hi] = *obj_bounds;
    // As Draw places it
    const glm::mat4 Identity(1.0f);
    const glm::mat4 rx = glm::rotate(Identity, glm::radians(rotatex), glm::vec3(1.0f, 0.0f, 0.0f));
    const glm::mat4 ry = glm::rotate(Identity, glm::radians(rotatey), glm::vec3(0.0f, 1.0f, 0.0f));
    const glm::mat4 rz = glm::rotate(Identity, glm::radians(rotatez), glm::vec3(0.0f, 0.0f, 1.0f));
    const glm::mat4 m = glm::translate(Identity, glm::vec3(offset_x, offset_y, offset_z)) * rz * ry * rx *
                        glm::scale(Identity, glm::vec3(scalex * rscale, scaley * rscale, scalez * rscale));
    for (float x : { lo.x, hi.x }) {
        for (float y : { lo.y, hi.y }) {
            for (float z : { lo.z, hi.z }) {
                points.emplace_back(m * glm::vec4(x, y, z, 1.0f));
            }
        }
    }
}

bool Mesh::GetExists(BaseObject* base, xlGraphicsContext *ctx) {
    if (!obj_loaded) {
        loadObject(base, ctx);
        base->GetBaseObjectScreenLocation().SetSupportsZScaling(true);  // set here instead of constructor so model creation doesn't go up like a tree
    }
    return mesh3d != nullptr;
}

void Mesh::Draw(BaseObject* base, IModelPreview* preview, xlGraphicsProgram *sprogram, xlGraphicsProgram *tprogram, glm::mat4& base_matrix, glm::mat4& motion_matrix, bool show_empty, float pivot_offset_x, float pivot_offset_y, float pivot_offset_z, bool rotation, bool use_pivot)
{
    Draw(base, preview, sprogram, tprogram, base_matrix, motion_matrix, 0, 0, 0, show_empty, pivot_offset_x, pivot_offset_y, pivot_offset_z, rotation, use_pivot);
}

void Mesh::Draw(BaseObject* base, IModelPreview* preview, xlGraphicsProgram *sprogram, xlGraphicsProgram *tprogram, glm::mat4& base_matrix, glm::mat4& trans_matrix, float xrot, float yrot, float zrot, bool show_empty, float pivot_offset_x, float pivot_offset_y, float pivot_offset_z, bool rotation, bool use_pivot)
{
    if (!obj_loaded) {
        loadObject(base, preview->getCurrentGraphicsContext());
        base->GetBaseObjectScreenLocation().SetSupportsZScaling(true);  // set here instead of constructor so model creation doesn't go up like a tree
    }

    if (obj_loaded) {
        glm::mat4 Identity = glm::mat4(1.0f);
        glm::mat4 scalingMatrix = glm::scale(Identity, glm::vec3(scalex * rscale, scaley * rscale, scalez * rscale));
        glm::mat4 rx = glm::rotate(Identity, glm::radians(rotatex + xrot), glm::vec3(1.0f, 0.0f, 0.0f));
        glm::mat4 ry = glm::rotate(Identity, glm::radians(rotatey + yrot), glm::vec3(0.0f, 1.0f, 0.0f));
        glm::mat4 rz = glm::rotate(Identity, glm::radians(rotatez + zrot), glm::vec3(0.0f, 0.0f, 1.0f));
        glm::mat4 rotationMatrix = rz * ry * rx;
        glm::mat4 translationMatrix = glm::translate(Identity, glm::vec3(offset_x, offset_y, offset_z));
        glm::mat4 m;
        if (rotation) {
            glm::mat4 pivotToZero = glm::translate(Identity, glm::vec3(-pivot_offset_x, -pivot_offset_y, -pivot_offset_z));
            glm::mat4 pivotBack = glm::translate(Identity, glm::vec3(pivot_offset_x, pivot_offset_y, pivot_offset_z));
            m = base_matrix * translationMatrix * pivotBack * trans_matrix * pivotToZero * rotationMatrix * scalingMatrix;
        } else {
            m = base_matrix * translationMatrix * trans_matrix * rotationMatrix * scalingMatrix;
        }

        if (controls_size) {
            if (recalc_size) {
                base->GetBaseObjectScreenLocation().AdjustRenderSize(width * scalex, height * scaley * half_height, depth * scalez);
                render_width = width;
                render_height = height;
                render_depth = depth;
            }
            base->GetBaseObjectScreenLocation().UpdateBoundingBox(width, height, depth);  // FIXME: Modify to only call this when position changes
        }

        // skip updating color if it hasn't changed.
        if (update_color) {
            if (!color_applied || new_color != last_color) {
                last_color = new_color;
                color_applied = true;
            } else {
                update_color = false;
            }
        }
        if (update_color) {
            mesh3d->SetMaterialColor(color_name, &new_color);
        }

        sprogram->addStep([=, this](xlGraphicsContext *ctx) {
            ctx->PushMatrix();
            ctx->ApplyMatrix(m);
            if (mesh_only) {
                ctx->drawMeshWireframe(mesh3d.get(), this->brightness);
            } else {
                ctx->drawMeshSolids(mesh3d.get(), this->brightness, preview->Is3D());
            }
            ctx->PopMatrix();
        });
        if (!mesh_only) {
            tprogram->addStep([=, this](xlGraphicsContext *ctx) {
                ctx->PushMatrix();
                ctx->ApplyMatrix(m);
                ctx->drawMeshTransparents(mesh3d.get(), this->brightness);
                ctx->PopMatrix();
            });
        }
        if (use_pivot && rotation) {
            // Axes through the pivot, in the frame the mesh turns in, so they
            // stay put while the mesh rotates. About 10 world units each way.
            glm::vec3 scale = base->GetBaseObjectScreenLocation().GetScaleMatrix();
            auto half = [](float s) { return 10.0f / std::max(std::abs(s), 0.001f); };
            const float hx = half(scale.x), hy = half(scale.y), hz = half(scale.z);
            const float px = pivot_offset_x, py = pivot_offset_y, pz = pivot_offset_z;
            const xlColor pink(255, 0, 255);
            auto vac = sprogram->getAccumulator();
            int start = vac->getCount();
            vac->AddVertex(px - hx, py, pz, pink);
            vac->AddVertex(px + hx, py, pz, pink);
            vac->AddVertex(px, py - hy, pz, pink);
            vac->AddVertex(px, py + hy, pz, pink);
            vac->AddVertex(px, py, pz - hz, pink);
            vac->AddVertex(px, py, pz + hz, pink);
            glm::mat4 pm = base_matrix * translationMatrix;
            sprogram->addStep([=](xlGraphicsContext *ctx) {
                ctx->PushMatrix();
                ctx->ApplyMatrix(pm);
                ctx->drawLines(vac, start, 6);
                ctx->PopMatrix();
            });
        }
    } else if( show_empty ) {
        DmxModel::DrawInvalid(sprogram, nullptr, false, false);
    }
}
