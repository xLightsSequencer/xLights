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

// A flat (front view) picture of the layout drawn on the CPU, with no GPU
// or window: each light is a dot at its place in the layout, coloured from a
// rendered frame or, for a plain layout picture, by model. Meant for an
// automation client to see the show (an AI checking its edits), not to match
// the preview pixel for pixel.

#include <string>
#include <vector>

#include "../utils/Color.h"
#include "../utils/xlImage.h"

class Model;
class ModelManager;
class SequenceData;

struct LayoutRasterOptions {
    int width = 800;  // image width in pixels
    int height = 0;   // 0: from the layout's aspect
    // Which models: these (groups expand to their members), else every model
    // in `layoutGroup` ("All Models" for every model).
    std::vector<std::string> models;
    std::string layoutGroup = "Default";
    // Colours from this frame of `data`; without data, each model gets its own colour.
    const SequenceData* data = nullptr;
    int frame = 0;
    bool showOff = true; // draw unlit lights dimly so the layout shows
    int pointSize = 0;   // dot diameter in pixels; 0: from the density
    // Each light at its buffer position (the grid effects render into)
    // instead of its place in the layout. One model only.
    bool bufferView = false;
};

struct LayoutRasterModel {
    std::string name;
    int x = 0, y = 0, w = 0, h = 0; // bounding box in image pixels
    xlColor colour;                 // its colour in a plain layout picture
    int nodes = 0;
    int lit = 0; // lights not black in the frame
};

struct LayoutRasterResult {
    xlImage image;
    std::vector<LayoutRasterModel> models;
    std::string error; // nothing drawn, and why
    // The layout's bounds in world units (for mapping image pixels back).
    float minX = 0, minY = 0, maxX = 0, maxY = 0;
};

LayoutRasterResult RasterizeLayout(ModelManager& models, const LayoutRasterOptions& options);

// The colour of every light of `model` in `frame` (sets the model's node
// colours from the frame, as the preview does). Main thread.
std::vector<xlColor> ModelFrameColours(Model& model, const SequenceData& data, int frame);
