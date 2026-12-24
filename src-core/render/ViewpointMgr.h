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
#include <string>
#include <vector>
#include <glm/glm.hpp>
#include <pugixml.hpp>

#include "XmlSerializer/BaseSerializingVisitor.h"

class ViewpointMgr;

class PreviewCamera
{
public:
    friend class ViewpointMgr;

    void Reset();

    PreviewCamera(bool is_3d_);
    virtual ~PreviewCamera();
    PreviewCamera(const PreviewCamera &cam);
    PreviewCamera& operator= (const PreviewCamera& rhs);
    glm::mat4& GetViewMatrix();
    // 3D only: the projection that goes with GetViewMatrix, for a window of this
    // width / height. Orthographic shows the plane through the orbit pivot at the
    // size perspective does, so switching keeps the framing.
    glm::mat4 GetProjectionMatrix(float aspect) const;
    void PanBy(float dx, float dy, float dz);
    // 3D only: pans so what is at the orbit pivot's depth follows a pointer moved by dx, dy pixels (y down),
    // whatever the rotation.
    void PanByScreenDelta(float dx, float dy, float windowHeight);
    // 3D only: multiplies the distance to the orbit pivot by factor (under 1 zooms in), holding still what is
    // dx, dy pixels (y down) from the window's centre at the pivot's depth. In perspective, once the pivot is
    // close the camera pushes it ahead rather than closing in on it, so it can go on through the scene.
    // Zooming out then backs away from where the pivot has got to; it does not retrace the way in.
    void ZoomBy(float factor, float dx, float dy, float windowHeight);
    // 2D only: the size of the window that shows the view, and of the layout fitted into it (0 if none is),
    // whose x = 0 is in the middle with center2D0. The 2D pan is in that window's pixels, so when a size
    // changes this converts it, keeping the same thing in the middle. A camera that has not been given a
    // size, such as a loaded viewpoint, takes the first one as it is; drawing gives it one.
    void SetWindow2D(float width, float height, float layoutW, float layoutH, bool center2D0);
    bool HasWindow2D() const { return windowWidth > 0.0f && windowHeight > 0.0f; }
    // The same as ZoomBy for 2D, in the window given to SetWindow2D.
    void ZoomBy2D(float factor, float dx, float dy);
    // Back to a zoom of 1, undoing how far zooming has moved the view but not pans made since it was placed.
    void ResetZoom();
    // The view is now where something put it, so there is no zooming for ResetZoom to undo.
    void MarkPlaced() { zoomPan = glm::vec3(0.0f); StopPushing(); }

    float GetPosX() const { return posX; }
    float GetPosY() const { return posY; }
    float GetPosZ() const { return posZ; }
    float GetAngleX() const { return angleX; }
    float GetAngleY() const { return angleY; }
    float GetAngleZ() const { return angleZ; }
    float GetDistance() const { return distance; }
    float GetZoom() const { return zoom; }
    float GetPanX() const { return panx; }
    float GetPanY() const { return pany; }
    float GetPanZ() const { return panz; }
    float GetZoomCorrX() const { return zoom_corrx; }
    float GetZoomCorrY() const { return zoom_corry; }
    float GetIs3D() const { return is_3d; }
    bool IsOrthographic() const { return orthographic; }
    const std::string& GetName() const { return name; }

    void SetPosX(float value) { posX = value; mat_valid = false; }
    void SetPosY(float value) { posY = value; mat_valid = false; }
    void SetAngleX(float value);
    void SetAngleY(float value);
    void SetAngleZ(float value);
    void SetDistance(float value) { distance = value; mat_valid = false; }
    void SetZoom(float value) { zoom = value; StopPushing(); mat_valid = false; }
    void SetPanX(float value) { panx = value; zoomPan.x = 0.0f; StopPushing(); mat_valid = false; }
    void SetPanY(float value) { pany = value; zoomPan.y = 0.0f; StopPushing(); mat_valid = false; }
    void SetPanZ(float value) { panz = value; zoomPan.z = 0.0f; StopPushing(); mat_valid = false; }
    void SetZoomCorrX(float value) { zoom_corrx = value; mat_valid = false; }
    void SetZoomCorrY(float value) { zoom_corry = value; mat_valid = false; }
    void SetIs3D(bool value) { is_3d = value; mat_valid = false; }
    // Reset leaves this alone: it moves the camera, not what kind of view it gives.
    void SetOrthographic(bool value) { orthographic = value; }
    void SetName(std::string name_) { name = name_; mat_valid = false; }

protected:
    float posX;
    float posY;
    float posZ;
    float angleX;
    float angleY;
    float angleZ;
    float distance;
    float zoom;
    float panx;
    float pany;
    float panz;
    float zoom_corrx;
    float zoom_corry;
    bool is_3d;
    bool orthographic = false;
    float windowWidth = 0.0f; // the 2D pan and zoom_corr are for a window this size; 0 if not known
    float windowHeight = 0.0f;
    float layoutWidth = 0.0f;
    float layoutHeight = 0.0f;
    glm::vec3 zoomPan{ 0.0f }; // how much of the pan came from zooming; setting the pan clears it
    // Zoom at which the pivot starts moving ahead of a perspective camera
    static constexpr float PUSH_ZOOM = 0.1f;
    bool pushing = false;      // the last zoom moved the pivot ahead
    float pushZoom = PUSH_ZOOM; // where it did, when that was closer than PUSH_ZOOM
    void StopPushing() { pushing = false; pushZoom = PUSH_ZOOM; }
    float UnitsPerPixel(float windowHeight) const;

    std::string name;
    bool mat_valid;
    glm::mat4 view_matrix;
};

class ViewpointMgr
{
public:
    ViewpointMgr();
    virtual ~ViewpointMgr();

    void Save(BaseSerializingVisitor& visitor) const;
    void Load(pugi::xml_node vp_node);

    void SetDefaultCamera2D(PreviewCamera* current_camera) {
        _defaultCamera2D = std::make_unique<PreviewCamera>(*current_camera);
        _defaultCamera2D->MarkPlaced();
    }
    void SetDefaultCamera3D(PreviewCamera* current_camera) {
        _defaultCamera3D = std::make_unique<PreviewCamera>(*current_camera);
        _defaultCamera3D->MarkPlaced();
    }
    void AddCamera( std::string name, PreviewCamera* current_camera, bool is_3d );
    void ImportCameraFromNode(pugi::xml_node node);
    int GetNum2DCameras() const { return static_cast<int>(previewCameras2d.size()); }
    int GetNum3DCameras() const { return static_cast<int>(previewCameras3d.size()); }
    PreviewCamera* GetCamera2D(int i) { return previewCameras2d[i].get(); }
    PreviewCamera* GetDefaultCamera2D() { return _defaultCamera2D.get(); }
    PreviewCamera* GetDefaultCamera3D() { return _defaultCamera3D.get(); }
    void DeleteCamera2D(int i);
    PreviewCamera* GetCamera3D(int i) { return previewCameras3d[i].get(); }
    void DeleteCamera3D(int i);
    PreviewCamera* GetNamedCamera3D(const std::string& name);
    void Clear();
    bool IsNameUnique(const std::string& name, bool is_3d);

private:
    std::string GenerateUniqueCameraName(const std::string& candidateName, bool is_3d);
    std::unique_ptr<PreviewCamera> CreateCameraFromNode(pugi::xml_node node);
    void SaveCameraToVisitor(BaseSerializingVisitor& visitor, const PreviewCamera* camera,
                             const std::string& nodename, const std::string& nameOverride = "") const;

    std::vector<std::unique_ptr<PreviewCamera>> previewCameras3d;
    std::vector<std::unique_ptr<PreviewCamera>> previewCameras2d;
    std::unique_ptr<PreviewCamera> _defaultCamera2D;
    std::unique_ptr<PreviewCamera> _defaultCamera3D;
};
