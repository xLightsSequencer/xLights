/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "render/ViewpointMgr.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <regex>
#include <glm/mat4x4.hpp>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include "UtilFunctions.h"
#include "XmlSerializer/XmlSerializingVisitor.h"

void PreviewCamera::Reset()
{
    posX = 0.0f;
    posY = 0.0f;
    posZ = 0.0f;
    angleX = 20.0f;
    angleY = 5.0f;
    angleZ = 0.0f;
    distance = -2000.0f;
    zoom = 1.0f;
    panx = 0.0f;
    pany = 0.0f;
    panz = 0.0f;
    zoom_corrx = 0.0f;
    zoom_corry = 0.0f;
    windowWidth = 0.0f;
    windowHeight = 0.0f;
    layoutWidth = 0.0f;
    layoutHeight = 0.0f;
    MarkPlaced();
    mat_valid = false;
}

PreviewCamera::PreviewCamera(bool is_3d_)
: posX(0.0f), posY(0.0f), posZ(0.0f), angleX(20.0f), angleY(5.0f), angleZ(0.0f), distance(-2000.0f), zoom(1.0f),
  panx(0.0f), pany(0.0f), panz(0.0f), zoom_corrx(0.0f), zoom_corry(0.0f), is_3d(is_3d_),
  name("Name Unspecified"), mat_valid(false)
{
}

PreviewCamera::~PreviewCamera()
{
}

// Copy constructor
PreviewCamera::PreviewCamera(const PreviewCamera &cam)
: posX(cam.posX), posY(cam.posY), posZ(cam.posZ), angleX(cam.angleX), angleY(cam.angleY), angleZ(cam.angleZ), distance(cam.distance), zoom(cam.zoom),
  panx(cam.panx), pany(cam.pany), panz(cam.panz), zoom_corrx(cam.zoom_corrx), zoom_corry(cam.zoom_corry), is_3d(cam.is_3d),
  orthographic(cam.orthographic), windowWidth(cam.windowWidth), windowHeight(cam.windowHeight),
  layoutWidth(cam.layoutWidth), layoutHeight(cam.layoutHeight), zoomPan(cam.zoomPan), pushing(cam.pushing), pushZoom(cam.pushZoom),
  name(cam.name), mat_valid(false)
{
}

PreviewCamera& PreviewCamera::operator= (const PreviewCamera& rhs)
{
    if (this == &rhs) return *this;   // Gracefully handle self assignment
    posX = rhs.posX;
    posY = rhs.posY;
    posZ = rhs.posZ;
    angleX = rhs.angleX;
    angleY = rhs.angleY;
    angleZ = rhs.angleZ;
    distance = rhs.distance;
    zoom = rhs.zoom;
    panx = rhs.panx;
    pany = rhs.pany;
    panz = rhs.panz;
    zoom_corrx = rhs.zoom_corrx;
    zoom_corry = rhs.zoom_corry;
    is_3d = rhs.is_3d;
    orthographic = rhs.orthographic;
    windowWidth = rhs.windowWidth;
    windowHeight = rhs.windowHeight;
    layoutWidth = rhs.layoutWidth;
    layoutHeight = rhs.layoutHeight;
    zoomPan = rhs.zoomPan;
    pushing = rhs.pushing;
    pushZoom = rhs.pushZoom;
    mat_valid = false;
    return *this;
}

glm::mat4& PreviewCamera::GetViewMatrix()
{
    if (!mat_valid) {
        glm::mat4 ViewTranslatePan = glm::translate(glm::mat4(1.0f), glm::vec3(posX + panx, posY + pany, posZ + panz));
        glm::mat4 ViewTranslateDistance = glm::translate(glm::mat4(1.0f), glm::vec3(1.0f, 1.0f, distance * zoom));
        glm::mat4 ViewRotateX = glm::rotate(glm::mat4(1.0f), glm::radians(angleX), glm::vec3(1.0f, 0.0f, 0.0f));
        glm::mat4 ViewRotateY = glm::rotate(glm::mat4(1.0f), glm::radians(angleY), glm::vec3(0.0f, 1.0f, 0.0f));
        glm::mat4 ViewRotateZ = glm::rotate(glm::mat4(1.0f), glm::radians(angleZ), glm::vec3(0.0f, 0.0f, 1.0f));
        view_matrix = ViewTranslateDistance * ViewRotateX * ViewRotateY * ViewRotateZ * ViewTranslatePan;
        mat_valid = true;
    }
    return view_matrix;
}

static constexpr float FOV_Y = 45.0f;

glm::mat4 PreviewCamera::GetProjectionMatrix(float aspect) const
{
    // Scene kept on each side of the orbit pivot
    constexpr float HALF_DEPTH = 50000.0f;

    if (!(aspect > 0.0f)) {
        aspect = 1.0f;
    }
    if (!orthographic) {
        return glm::perspective(glm::radians(FOV_Y), aspect, 1.0f, 200000.0f);
    }
    const float pivot = std::max(std::fabs(distance * zoom), 1.0f);
    const float halfH = pivot * std::tan(glm::radians(FOV_Y * 0.5f));
    // Depth 0..1 is inside the clip range of every backend; Metal and Vulkan
    // would cut the near half off glm::ortho's -1..1.
    return glm::orthoRH_ZO(-halfH * aspect, halfH * aspect, -halfH, halfH, pivot - HALF_DEPTH, pivot + HALF_DEPTH);
}

float PreviewCamera::UnitsPerPixel(float windowHeight) const
{
    if (!(windowHeight > 0.0f)) {
        return 0.0f;
    }
    return std::fabs(distance) * zoom * 2.0f * std::tan(glm::radians(FOV_Y * 0.5f)) / windowHeight;
}

void PreviewCamera::PanBy(float dx, float dy, float dz)
{
    panx += dx;
    pany += dy;
    panz += dz;
    mat_valid = false;
}

void PreviewCamera::PanByScreenDelta(float dx, float dy, float windowHeight)
{
    // The view matrix is rotation and translation only, so its transposed 3x3 turns screen axes into world axes
    const glm::vec3 pan = glm::transpose(glm::mat3(GetViewMatrix())) * glm::vec3(dx, -dy, 0.0f) * UnitsPerPixel(windowHeight);
    PanBy(pan.x, pan.y, pan.z);
}

void PreviewCamera::ZoomBy(float factor, float dx, float dy, float windowHeight)
{
    constexpr float MAX_ZOOM = 50.0f;

    const float base = std::fabs(distance);
    if (!(factor > 0.0f) || !(base > 0.0f) || !(zoom > 0.0f)) {
        return;
    }
    // Neither limit moves a zoom that is already past it, as framing a small model or a saved viewpoint can leave it
    const float wanted = zoom * factor;
    float newZoom = wanted;
    float push = 0.0f;
    if (factor >= 1.0f) {
        newZoom = std::min(wanted, std::max(zoom, MAX_ZOOM));
        pushing = false;
        if (newZoom >= PUSH_ZOOM) {
            pushZoom = PUSH_ZOOM;
        }
    } else if (orthographic) {
        // GetProjectionMatrix shows nothing smaller than a pivot 1 away
        newZoom = std::max(wanted, std::min(zoom, 1.0f / base));
    } else {
        // Steps are a share of the pivot's distance, so from a very close view they start tiny. While
        // the zooming in goes on, let the pivot get further ahead, up to PUSH_ZOOM, so that they grow.
        // After zooming out a little, close in to where that began before pushing again.
        const float floor = pushing ? zoom / (factor * factor) : std::min(zoom, pushZoom);
        newZoom = std::max(wanted, std::min(floor, PUSH_ZOOM));
        push = (newZoom - wanted) * base;
        pushing = push > 0.0f;
        if (pushing) {
            pushZoom = newZoom;
        }
    }

    // The camera goes this far along the ray through the pointer
    const float travel = (zoom - newZoom) * base + push;
    const float slope = UnitsPerPixel(windowHeight) / (base * zoom);
    const glm::vec3 pan = glm::transpose(glm::mat3(GetViewMatrix())) * glm::vec3(-dx * slope * travel, dy * slope * travel, push);
    PanBy(pan.x, pan.y, pan.z);
    zoomPan += pan;
    zoom = newZoom;
    mat_valid = false;
}

void PreviewCamera::SetWindow2D(float width, float height, float layoutW, float layoutH, bool center2D0)
{
    if (!(width > 0.0f) || !(height > 0.0f) ||
        (width == windowWidth && height == windowHeight && layoutW == layoutWidth && layoutH == layoutHeight)) {
        return;
    }
    if (HasWindow2D() && zoom > 0.0f) {
        const bool fitted = layoutW > 0.0f && layoutH > 0.0f && layoutWidth > 0.0f && layoutHeight > 0.0f;
        const float fit = fitted ? std::min(width / layoutW, height / layoutH) : 1.0f;
        const float k = fitted ? fit / std::min(windowWidth / layoutWidth, windowHeight / layoutHeight)
                               : std::min(width / windowWidth, height / windowHeight);
        // With zoom_corr at its centring value, what is in the middle depends only on the pan, which is in
        // pixels of the fitted layout, from its middle. So take any difference from that value as pan, and scale it.
        const float offx = ((windowWidth * zoom - windowWidth) * 0.5f - zoom_corrx) / zoom;
        const float offy = ((windowHeight * zoom - windowHeight) * 0.5f - zoom_corry) / zoom;
        // The middle of a layout of another size is somewhere else, unless it is the origin. A view of the
        // whole layout stays that; any other keeps looking at the same place, which ResetZoom undoes.
        const bool wholeLayout = std::fabs(zoom - 1.0f) < 0.001f && std::fabs(panx + offx) < 0.5f && std::fabs(pany + offy) < 0.5f;
        const bool keepPlace = fitted && !wholeLayout;
        const float movex = keepPlace && !center2D0 ? fit * (layoutW - layoutWidth) * 0.5f : 0.0f;
        const float movey = keepPlace ? fit * (layoutH - layoutHeight) * 0.5f : 0.0f;
        panx = (panx + offx) * k + movex;
        pany = (pany + offy) * k + movey;
        zoomPan.x = (zoomPan.x + offx) * k + movex;
        zoomPan.y = (zoomPan.y + offy) * k + movey;
        zoom_corrx = (width * zoom - width) * 0.5f;
        zoom_corry = (height * zoom - height) * 0.5f;
        mat_valid = false;
    }
    windowWidth = width;
    windowHeight = height;
    layoutWidth = layoutW;
    layoutHeight = layoutH;
}

void PreviewCamera::ZoomBy2D(float factor, float dx, float dy)
{
    constexpr float MIN_ZOOM = 0.1f;
    constexpr float MAX_ZOOM = 500.0f;

    if (!(factor > 0.0f) || !(zoom > 0.0f) || !HasWindow2D()) {
        return;
    }
    // As in 3D, a limit does not move a zoom that is already past it
    const float newZoom = factor > 1.0f ? std::max(zoom / factor, std::min(zoom, MIN_ZOOM))
                                        : std::min(zoom / factor, std::max(zoom, MAX_ZOOM));
    // The 2D view puts a point at zoom * (scaled position + pan) - zoom_corr, from the bottom left.
    // In a saved viewpoint zoom_corr may not be the centring value, so work from what it is now.
    const float px = windowWidth * 0.5f + dx;
    const float py = windowHeight * 0.5f - dy;
    const float corrx = (windowWidth * newZoom - windowWidth) * 0.5f;
    const float corry = (windowHeight * newZoom - windowHeight) * 0.5f;
    const glm::vec3 pan((px + corrx) / newZoom - (px + zoom_corrx) / zoom,
                        (py + corry) / newZoom - (py + zoom_corry) / zoom, 0.0f);
    PanBy(pan.x, pan.y, 0.0f);
    zoomPan += pan;
    zoom = newZoom;
    zoom_corrx = corrx;
    zoom_corry = corry;
    mat_valid = false;
}

void PreviewCamera::ResetZoom()
{
    PanBy(-zoomPan.x, -zoomPan.y, -zoomPan.z);
    MarkPlaced();
    zoom = 1.0f;
    zoom_corrx = 0.0f;
    zoom_corry = 0.0f;
    mat_valid = false;
}

void PreviewCamera::SetAngleX(float value)
{
    angleX = value;
    if (angleX < 0.0f) {
        angleX += 360.0f;
    }
    if (angleX >= 360.0f) {
        angleX -= 360.0f;
    }
    mat_valid = false;
}

void PreviewCamera::SetAngleY(float value)
{
    angleY = value;
    if (angleY < 0.0f) {
        angleY += 360.0f;
    }
    if (angleY >= 360.0f) {
        angleY -= 360.0f;
    }
    mat_valid = false;
}
void PreviewCamera::SetAngleZ(float value)
{
    angleZ = value;
    if (angleZ < 0.0f) {
        angleZ += 360.0f;
    }
    if (angleZ >= 360.0f) {
        angleZ -= 360.0f;
    }
    mat_valid = false;
}

ViewpointMgr::ViewpointMgr()
{
    //ctor
}

ViewpointMgr::~ViewpointMgr() = default;

void ViewpointMgr::DeleteCamera3D(int i)
{
    if ((size_t)i >= previewCameras3d.size()) return;
    previewCameras3d.erase(previewCameras3d.begin() + i);
}

void ViewpointMgr::DeleteCamera2D(int i)
{
    if ((size_t)i >= previewCameras2d.size()) return;
    previewCameras2d.erase(previewCameras2d.begin() + i);
}

PreviewCamera* ViewpointMgr::GetNamedCamera3D(const std::string& name)
{
    for (auto& cam : previewCameras3d) {
        if (cam->name == name) {
            return cam.get();
        }
    }
    return nullptr;
}

bool ViewpointMgr::IsNameUnique(const std::string& name, bool is_3d)
{
    auto& cameras = is_3d ? previewCameras3d : previewCameras2d;
    for (auto& cam : cameras) {
        if (cam->name == name) {
            return false;
        }
    }
    return true;
}

void ViewpointMgr::Clear()
{
    previewCameras2d.clear();
    previewCameras3d.clear();
    _defaultCamera2D.reset();
    _defaultCamera3D.reset();
}

void ViewpointMgr::AddCamera( std::string name, PreviewCamera* current_camera, bool is_3d )
{
    std::unique_ptr<PreviewCamera> new_camera;
    if (current_camera != nullptr) {
        new_camera = std::make_unique<PreviewCamera>(*current_camera);
    }
    else {
        new_camera = std::make_unique<PreviewCamera>(is_3d);
    }
    new_camera->MarkPlaced();
    new_camera->name = name;
    if (new_camera->name == "") {
        new_camera->name = "...";  // avoid exception that occurs if menu name is blank
    }
    if (is_3d) {
        previewCameras3d.push_back(std::move(new_camera));
    }
    else {
        previewCameras2d.push_back(std::move(new_camera));
    }
}
std::string ViewpointMgr::GenerateUniqueCameraName(const std::string& candidateName, bool is_3d)
{
    if (IsNameUnique(candidateName, is_3d)) return candidateName;

    std::string base = candidateName;
    char sep = '-';

    static std::regex dashRegex("-[0-9]+$");
    static std::regex underscoreRegex("_[0-9]+$");
    static std::regex spaceRegex(" [0-9]+$");
    static std::regex nilRegex("[A-Za-z][0-9]+$");
    if (std::regex_search(candidateName, dashRegex)) {
        base = candidateName.substr(0, candidateName.rfind('-'));
    } else if (std::regex_search(candidateName, underscoreRegex)) {
        base = candidateName.substr(0, candidateName.rfind('_'));
        sep = '_';
    } else if (std::regex_search(candidateName, spaceRegex)) {
        base = candidateName.substr(0, candidateName.rfind(' '));
        sep = ' ';
    } else if (std::regex_search(candidateName, nilRegex)) {
        while (base != "" && std::isdigit(base[base.size() - 1])) {
            base = base.substr(0, base.size() - 1);
        }
        sep = 'x';
    }

    int seq = 2;

    for (;;) {
        std::string tryName = base;

        if (sep == 'x') {
            tryName += std::to_string(seq++);
        } else {
            tryName += sep + std::to_string(seq++);
        }

        if (IsNameUnique(tryName, is_3d)) return tryName;
    }
}

void ViewpointMgr::ImportCameraFromNode(pugi::xml_node node)
{
    auto new_camera = CreateCameraFromNode(node);
    new_camera->name = GenerateUniqueCameraName(new_camera->name, new_camera->is_3d);
    if (new_camera->is_3d) {
        previewCameras3d.push_back(std::move(new_camera));
    }
    else {
        previewCameras2d.push_back(std::move(new_camera));
    }
}

void ViewpointMgr::SaveCameraToVisitor(BaseSerializingVisitor& visitor, const PreviewCamera* camera,
                                        const std::string& nodename, const std::string& nameOverride) const
{
    using F = BaseSerializingVisitor;
    BaseSerializingVisitor::AttrCollector attrs;
    attrs.Add("name", XmlSafe(nameOverride.empty() ? camera->name : nameOverride));
    attrs.Add("posX", F::FloatToString(camera->posX));
    attrs.Add("posY", F::FloatToString(camera->posY));
    attrs.Add("posZ", F::FloatToString(camera->posZ));
    attrs.Add("angleX", F::FloatToString(camera->angleX));
    attrs.Add("angleY", F::FloatToString(camera->angleY));
    attrs.Add("angleZ", F::FloatToString(camera->angleZ));
    attrs.Add("distance", F::FloatToString(camera->distance));
    attrs.Add("zoom", F::FloatToString(camera->zoom));
    attrs.Add("panx", F::FloatToString(camera->panx));
    attrs.Add("pany", F::FloatToString(camera->pany));
    attrs.Add("panz", F::FloatToString(camera->panz));
    attrs.Add("zoom_corrx", F::FloatToString(camera->zoom_corrx));
    attrs.Add("zoom_corry", F::FloatToString(camera->zoom_corry));
    attrs.Add("is_3d", std::to_string(static_cast<int>(camera->is_3d)));
    if (camera->orthographic) {
        attrs.Add("orthographic", "1");
    }
    visitor.WriteOpenTag(nodename, attrs, /*selfClose=*/true);
}

void ViewpointMgr::Save(BaseSerializingVisitor& visitor) const
{
    BaseSerializingVisitor::AttrCollector emptyAttrs;
    visitor.WriteOpenTag("Viewpoints", emptyAttrs);

    for (const auto& cam : previewCameras2d) {
        SaveCameraToVisitor(visitor, cam.get(), "Camera");
    }
    for (const auto& cam : previewCameras3d) {
        SaveCameraToVisitor(visitor, cam.get(), "Camera");
    }
    if (_defaultCamera2D) {
        SaveCameraToVisitor(visitor, _defaultCamera2D.get(), "DefaultCamera2D", "DEFAULT2D");
    }
    if (_defaultCamera3D) {
        SaveCameraToVisitor(visitor, _defaultCamera3D.get(), "DefaultCamera3D", "DEFAULT3D");
    }

    visitor.WriteCloseTag();
}

std::unique_ptr<PreviewCamera> ViewpointMgr::CreateCameraFromNode(pugi::xml_node c)
{
    std::string name = UnXmlSafe(c.attribute("name").as_string(""));
    if (name.empty()) {
        // This is so Gils early file still loads correctly
        name = c.name();
    }
    bool is_3d = c.attribute("is_3d").as_int(0) != 0;
    auto new_camera = std::make_unique<PreviewCamera>(is_3d);
    new_camera->name = name;
    new_camera->posX = c.attribute("posX").as_float(0.0f);
    new_camera->posY = c.attribute("posY").as_float(0.0f);
    new_camera->posZ = c.attribute("posZ").as_float(0.0f);
    new_camera->angleX = c.attribute("angleX").as_float(0.0f);
    new_camera->angleY = c.attribute("angleY").as_float(0.0f);
    if (!c.attribute("angleZ").empty()) {
        new_camera->angleZ = c.attribute("angleZ").as_float(0.0f);
    }
    new_camera->distance = c.attribute("distance").as_float(0.0f);
    new_camera->zoom = c.attribute("zoom").as_float(0.0f);
    new_camera->panx = c.attribute("panx").as_float(0.0f);
    new_camera->pany = c.attribute("pany").as_float(0.0f);
    new_camera->panz = c.attribute("panz").as_float(0.0f);
    new_camera->zoom_corrx = c.attribute("zoom_corrx").as_float(0.0f);
    new_camera->zoom_corry = c.attribute("zoom_corry").as_float(0.0f);
    new_camera->orthographic = c.attribute("orthographic").as_int(0) != 0;

    return new_camera;
}

void ViewpointMgr::Load(pugi::xml_node vp_node)
{
	if (vp_node)
	{
        previewCameras2d.clear();
        previewCameras3d.clear();
        _defaultCamera2D.reset();
        _defaultCamera3D.reset();
        for (pugi::xml_node c = vp_node.first_child(); c; c = c.next_sibling())
        {
            std::string_view cname = c.name();
            if (cname == "Camera") {
                auto new_camera = CreateCameraFromNode(c);
                if (new_camera->is_3d) {
                    previewCameras3d.push_back(std::move(new_camera));
                }
                else {
                    previewCameras2d.push_back(std::move(new_camera));
                }
            }
            else if (cname == "DefaultCamera2D") {
                _defaultCamera2D = CreateCameraFromNode(c);
            }
            else if (cname == "DefaultCamera3D") {
                _defaultCamera3D = CreateCameraFromNode(c);
            }
        }
	}
}
