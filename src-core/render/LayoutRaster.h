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

// A picture of the layout with no window, coloured from a rendered frame or,
// for a plain layout picture, by model. Where there's a GPU it is drawn by the
// house preview's own code into an offscreen surface (OffscreenPreview), so it
// looks as the preview does; otherwise, or when asked, each light is a dot
// drawn on the CPU. Either way the framing and the model boxes are worked out
// here from the lights' positions, so they agree between the two.
//
// Views: the front view (2D layout, fitted to the picture); a 3D camera
// (a named one, or the preview's saved 3D view) keeping that camera's
// framing; or an orbit around the layout's centre (yaw / pitch, fitted). The
// 3D ones are in perspective or orthographic.

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "../utils/Color.h"
#include "../utils/xlImage.h"

class IModelPreview;
class Model;
class ModelManager;
class OffscreenPreview;
class PreviewCamera;
class SequenceData;
class ViewObject;

enum class LayoutRasterRenderer {
    Auto, // the house preview's own drawing on the GPU when there is one, else dots
    Gpu,  // the house preview's drawing; an error without a GPU
    Cpu,  // a dot per light, drawn on the CPU (the same everywhere)
};

struct LayoutRasterOptions {
    int width = 800;  // image width in pixels
    int height = 0;   // 0: from the layout's (or camera's) aspect
    // Which models: these (groups expand to their members), else every model
    // in `layoutGroup` ("All Models" for every model; "All Previews" models
    // are always included).
    std::vector<std::string> models;
    std::string layoutGroup = "Default";
    bool showOff = true; // draw unlit lights dimly so the layout shows
    int pointSize = 0;   // dot diameter in pixels; 0: from each model's light spacing
    // Each light at its buffer position (the grid effects render into)
    // instead of its place in the layout. One model only.
    bool bufferView = false;
    // A 3D camera: its view and framing (its projection, the preview's aspect).
    PreviewCamera* camera = nullptr;
    int cameraAspectW = 1280;
    int cameraAspectH = 720;
    // An orbit view around the layout's centre, fitted to the picture.
    bool orbit = false;
    float yaw = 0.0f;   // degrees, 0 = from the front, positive = from the right
    float pitch = 0.0f; // degrees, positive = from above
    // The projection of the 3D view; unset: the camera's own, or perspective for an orbit.
    std::optional<bool> orthographic;
    LayoutRasterRenderer renderer = LayoutRasterRenderer::Auto;
    // The house preview's virtual canvas (the layout's preview size). A 2D
    // picture draws each light at the size the house preview would in a
    // window this picture's size.
    int virtualWidth = 1280;
    int virtualHeight = 720;
    // Drawn behind the models by the GPU renderer (meshes, terrain, images;
    // the 3D-only ones in 3D views only).
    std::vector<ViewObject*> viewObjects;
};

struct LayoutRasterModel {
    std::string name;
    int x = 0, y = 0, w = 0, h = 0; // bounding box in image pixels (of its visible lights)
    xlColor colour;                 // its colour in a plain layout picture
    int nodes = 0;
    int lit = 0; // lights not black in the frame
};

// Builds the geometry once; draws any number of frames.
class LayoutRasterizer {
public:
    LayoutRasterizer(ModelManager& models, const LayoutRasterOptions& options);
    ~LayoutRasterizer();
    LayoutRasterizer(const LayoutRasterizer&) = delete;
    LayoutRasterizer& operator=(const LayoutRasterizer&) = delete;

    const std::string& Error() const { return _error; } // nothing to draw, and why
    bool GpuMissing() const { return _gpuMissing; } // the error: renderer Gpu, and there's none
    int Width() const { return _width; }
    int Height() const { return _height; }
    // Without data (or frame < 0), each model is drawn in its own colour.
    xlImage Draw(const SequenceData* data, int frame, std::vector<LayoutRasterModel>* models = nullptr);
    // An upper bound on the work of one Draw, in about-a-pixel-write units: the
    // clear, a colour fetch per node and the box each dot loops over.
    double FrameCost() const;
    // What drew the last picture: the GPU backend ("Metal", "Vulkan",
    // "OpenGL") or "CPU".
    const std::string& Renderer() const { return _renderer; }
    // The last picture was drawn on the GPU at the models' own pixel sizes and
    // most of its lights came out under about 1.5 pixels: faint, and dense
    // props run together.
    bool SmallLights() const { return _smallLights; }
    // A 3D view (a camera or an orbit).
    bool Is3D() const;
    // The renderer is Gpu and a picture couldn't be drawn on the GPU (it was
    // drawn with dots instead); the caller reports an error.
    bool GpuFailed() const { return _gpuFailed; }
    // The layout's bounds in world units (front view).
    float MinX() const { return _minX; }
    float MinY() const { return _minY; }
    float MaxX() const { return _maxX; }
    float MaxY() const { return _maxY; }

private:
    void DrawDots(xlImage& img, bool frameColours, const std::vector<std::vector<xlColor>>& colours);
    bool DrawGpu(OffscreenPreview& gpu, const SequenceData* data, int frame, const std::vector<std::vector<xlColor>>& colours, xlImage& img);

    struct Impl;
    std::unique_ptr<Impl> _impl;
    std::string _error;
    std::string _renderer;
    bool _gpuMissing = false;
    bool _smallLights = false;
    bool _gpuFailed = false;
    int _width = 0, _height = 0;
    float _minX = 0, _minY = 0, _maxX = 0, _maxY = 0;
};

struct LayoutRasterResult {
    xlImage image;
    std::string renderer;
    std::vector<LayoutRasterModel> models;
    std::string error;
    float minX = 0, minY = 0, maxX = 0, maxY = 0;
};

// One picture: a frame of `data` (or the plain layout without data).
LayoutRasterResult RasterizeLayout(ModelManager& models, const LayoutRasterOptions& options, const SequenceData* data = nullptr,
                                   int frame = -1);

// A model's default dot diameter in pixels (1 to 12) from where its lights
// fall in the picture: 0.7 of the median distance from a light to its nearest
// neighbour, so a model drawn along a diagonal or a "^" (whose bounding box is
// mostly empty) gets dots that keep its lights apart.
int LayoutDotDiameter(std::vector<std::pair<float, float>> points);

// The colour of every light of `model` in `frame` (sets the model's node
// colours from the frame, as the preview does). Main thread.
std::vector<xlColor> ModelFrameColours(Model& model, const SequenceData& data, int frame);

// Before a preview draws `model` at `frame`, having last drawn `lastFrame`
// (-1 for none): some models look different depending on earlier frames (a
// servo still travelling, fire still burning off), and the preview follows
// them frame by frame. Calls `advance` with the frame time of each frame in
// between that the model still remembers, with the model's nodes set from
// that frame, then leaves the nodes set from `frame`. Returns how many. A
// model that remembers nothing is left alone.
int StepPreviewFrames(Model& model, const SequenceData& data, int frame, int lastFrame,
                      const std::function<void(uint32_t frameTimeMS)>& advance);

// StepPreviewFrames for a preview on screen, before it draws `model` at
// `frameTimeMS`: after a seek, or a render that changed the data, the frames
// the model still remembers are replayed from the sequence data, and frames
// playback skipped are filled in.
// The next frame, or the same one again, replays nothing. `setFrameTime` sets
// the preview's current frame time, which is left at `frameTimeMS` after a
// replay. Returns how many frames were replayed.
int ReplayPreviewFrames(Model& model, IModelPreview& preview, const SequenceData& data, uint32_t frameTimeMS,
                        const std::function<void(uint32_t frameTimeMS)>& setFrameTime);
