/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "LayoutRaster.h"

#include "../models/Model.h"
#include "../models/ModelGroup.h"
#include "../models/ModelManager.h"
#include "../models/ModelScreenLocation.h"
#include "SequenceData.h"

#include <algorithm>
#include <cmath>
#include <set>

namespace {

constexpr int kMaxSide = 4096;

struct Dot {
    float x, y;
    xlColor colour;
    bool lit;
};

struct ModelDots {
    Model* model;
    std::vector<Dot> dots;
    xlColor colour;
    int lit = 0;
};

// Distinct, bright colours for a plain layout picture (golden-ratio hues).
xlColor ModelColour(size_t index) {
    float h = std::fmod(0.13f + 0.61803398875f * (float)index, 1.0f);
    HSVValue hsv(h, 0.75, 1.0);
    return xlColor(hsv);
}

std::vector<Model*> ChosenModels(ModelManager& mm, const LayoutRasterOptions& o) {
    std::vector<Model*> out;
    std::set<Model*> seen;
    auto add = [&](Model* m) {
        if (m != nullptr && m->GetDisplayAs() != DisplayAsType::ModelGroup && seen.insert(m).second) out.push_back(m);
    };
    if (!o.models.empty()) {
        for (const auto& name : o.models) {
            Model* m = mm[name];
            if (m == nullptr) continue;
            if (ModelGroup* g = dynamic_cast<ModelGroup*>(m)) {
                for (Model* member : g->ActiveModels()) {
                    if (ModelGroup* inner = dynamic_cast<ModelGroup*>(member)) {
                        for (Model* x : inner->ActiveModels()) add(x);
                    } else {
                        add(member);
                    }
                }
            } else {
                add(m);
            }
        }
        return out;
    }
    for (auto it = mm.begin(); it != mm.end(); ++it) {
        Model* m = it->second;
        if (m == nullptr || m->GetDisplayAs() == DisplayAsType::ModelGroup) continue;
        // "All Previews" models show in every preview.
        if (o.layoutGroup == "All Models" || m->GetLayoutGroup() == o.layoutGroup || m->GetLayoutGroup() == "All Previews") add(m);
    }
    return out;
}

void Blend(xlImage& img, int x, int y, const xlColor& c) {
    if (x < 0 || y < 0 || x >= img.GetWidth() || y >= img.GetHeight()) return;
    uint8_t* p = img.GetData() + ((size_t)y * img.GetWidth() + x) * 4;
    p[0] = std::max(p[0], c.red);
    p[1] = std::max(p[1], c.green);
    p[2] = std::max(p[2], c.blue);
    p[3] = 255;
}

void DrawDot(xlImage& img, float cx, float cy, int diameter, const xlColor& c) {
    if (diameter <= 1) {
        Blend(img, (int)std::lround(cx), (int)std::lround(cy), c);
        return;
    }
    const float r = diameter / 2.0f;
    // Clip to the image before converting, so a huge dot can't overflow the
    // loop bounds or walk far outside the picture.
    const float w = (float)img.GetWidth(), h = (float)img.GetHeight();
    const int x0 = (int)std::max(0.0f, std::floor(cx - r)), x1 = (int)std::min(w - 1.0f, std::ceil(cx + r));
    const int y0 = (int)std::max(0.0f, std::floor(cy - r)), y1 = (int)std::min(h - 1.0f, std::ceil(cy + r));
    for (int y = y0; y <= y1; ++y) {
        for (int x = x0; x <= x1; ++x) {
            const float dx = x + 0.5f - cx, dy = y + 0.5f - cy;
            if (dx * dx + dy * dy <= r * r) Blend(img, x, y, c);
        }
    }
}

} // namespace

std::vector<xlColor> ModelFrameColours(Model& model, const SequenceData& data, int frame) {
    std::vector<xlColor> out;
    const uint32_t count = model.GetNodeCount();
    out.reserve(count);
    if (!data.IsValidData() || frame < 0 || (unsigned int)frame >= data.NumFrames()) {
        out.assign(count, xlBLACK);
        return out;
    }
    const auto& fd = data[frame];
    const int chans = model.GetChanCountPerNode();
    for (uint32_t n = 0; n < count; ++n) {
        const int32_t start = model.NodeStartChannel(n);
        if (start >= 0 && (unsigned int)start + chans <= data.NumChannels()) {
            model.SetNodeChannelValues(n, fd[start]);
            out.push_back(model.GetNodeColor(n));
        } else {
            out.push_back(xlBLACK);
        }
    }
    return out;
}

LayoutRasterResult RasterizeLayout(ModelManager& mm, const LayoutRasterOptions& o) {
    LayoutRasterResult res;
    std::vector<Model*> chosen = ChosenModels(mm, o);
    if (chosen.empty()) {
        res.error = o.models.empty() ? "No models in the layout group '" + o.layoutGroup + "'." : "None of those models exist.";
        return res;
    }
    if (o.bufferView && chosen.size() != 1) {
        res.error = "The buffer view shows one model.";
        return res;
    }

    std::vector<ModelDots> all;
    float minX = 1e30f, minY = 1e30f, maxX = -1e30f, maxY = -1e30f;
    size_t total = 0;
    for (size_t i = 0; i < chosen.size(); ++i) {
        Model* m = chosen[i];
        ModelDots md;
        md.model = m;
        md.colour = ModelColour(i);
        std::vector<xlColor> colours;
        if (o.data != nullptr) colours = ModelFrameColours(*m, *o.data, o.frame);
        const uint32_t count = m->GetNodeCount();
        for (uint32_t n = 0; n < count; ++n) {
            const xlColor c = o.data != nullptr ? (n < colours.size() ? colours[n] : xlBLACK) : md.colour;
            const bool lit = c.red != 0 || c.green != 0 || c.blue != 0;
            if (lit && o.data != nullptr) ++md.lit;
            if (o.bufferView) {
                std::vector<xlPoint> pts;
                m->GetNodeCoords((int)n, pts);
                for (const auto& p : pts) md.dots.push_back({ (float)p.x, (float)p.y, c, lit });
            } else {
                if (n == 0) {
                    // Two- and three-point locations (lines, arches...) build
                    // the transform TranslatePoint uses here, as the preview does.
                    m->GetModelScreenLocation().PrepareToDraw(false, false);
                }
                std::vector<std::tuple<float, float, float>> pts;
                m->GetNode3DScreenCoords((int)n, pts);
                for (auto [sx, sy, sz] : pts) {
                    m->GetModelScreenLocation().TranslatePoint(sx, sy, sz);
                    md.dots.push_back({ sx, sy, c, lit });
                }
            }
        }
        for (const Dot& d : md.dots) {
            minX = std::min(minX, d.x);
            maxX = std::max(maxX, d.x);
            minY = std::min(minY, d.y);
            maxY = std::max(maxY, d.y);
        }
        total += md.dots.size();
        all.push_back(std::move(md));
    }
    if (total == 0) {
        res.error = "The models have no lights to draw.";
        return res;
    }
    float spanX = std::max(maxX - minX, 1.0f);
    float spanY = std::max(maxY - minY, 1.0f);

    const int width = std::clamp(o.width > 0 ? o.width : 800, 16, kMaxSide);
    int height = o.height > 0 ? o.height : (int)std::lround(width * (spanY / spanX));
    height = std::clamp(height, 16, kMaxSide);

    const int margin = std::max(8, o.pointSize / 2 + 2); // room for the largest dot
    const float scale = std::min((width - 2.0f * margin) / spanX, (height - 2.0f * margin) / spanY);
    // Dot size per model, from the spacing of its own lights in the picture
    // (a dense prop gets small dots, a sparse one bigger), unless pointSize.
    auto diameterFor = [&](const ModelDots& md) {
        if (o.pointSize > 0) return o.pointSize;
        float x0 = 1e30f, y0 = 1e30f, x1 = -1e30f, y1 = -1e30f;
        for (const Dot& d : md.dots) {
            x0 = std::min(x0, d.x), x1 = std::max(x1, d.x);
            y0 = std::min(y0, d.y), y1 = std::max(y1, d.y);
        }
        const double w = (x1 - x0) * scale, h = (y1 - y0) * scale;
        const double n = std::max<size_t>(md.dots.size(), 1);
        const double spacing = std::max(std::sqrt(w * h / n), std::max(w, h) / n);
        return std::clamp((int)std::lround(spacing * 0.7), 1, 12);
    };
    const float offX = (width - spanX * scale) / 2.0f;
    const float offY = (height - spanY * scale) / 2.0f;
    auto px = [&](float x) { return offX + (x - minX) * scale; };
    auto py = [&](float y) { return offY + (maxY - y) * scale; }; // world y is up

    res.image = xlImage(width, height);
    uint8_t* p = res.image.GetData();
    for (size_t i = 0; i < (size_t)width * height; ++i) {
        p[i * 4 + 3] = 255; // opaque black
    }
    const xlColor offColour(48, 48, 48);
    // Unlit first, so lit lights always land on top.
    for (int pass = 0; pass < 2; ++pass) {
        for (const ModelDots& md : all) {
            const int diameter = diameterFor(md);
            const int offDiameter = std::max(1, diameter / 2);
            for (const Dot& d : md.dots) {
                if (pass == 0 && !d.lit && o.showOff) DrawDot(res.image, px(d.x), py(d.y), offDiameter, offColour);
                if (pass == 1 && d.lit) DrawDot(res.image, px(d.x), py(d.y), diameter, d.colour);
            }
        }
    }

    for (const ModelDots& md : all) {
        LayoutRasterModel info;
        info.name = md.model->GetName();
        info.colour = md.colour;
        info.nodes = (int)md.model->GetNodeCount();
        info.lit = md.lit;
        if (!md.dots.empty()) {
            float x0 = 1e30f, y0 = 1e30f, x1 = -1e30f, y1 = -1e30f;
            for (const Dot& d : md.dots) {
                x0 = std::min(x0, px(d.x));
                x1 = std::max(x1, px(d.x));
                y0 = std::min(y0, py(d.y));
                y1 = std::max(y1, py(d.y));
            }
            info.x = (int)std::floor(x0);
            info.y = (int)std::floor(y0);
            info.w = (int)std::ceil(x1) - info.x + 1;
            info.h = (int)std::ceil(y1) - info.y + 1;
        }
        res.models.push_back(info);
    }
    res.minX = minX;
    res.minY = minY;
    res.maxX = maxX;
    res.maxY = maxY;
    return res;
}
