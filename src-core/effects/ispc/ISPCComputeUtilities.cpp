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
#include <utility>
#include <vector>
#include <array>
#include <cstring>
#include <functional>
#include <memory>
#include "ISPCComputeUtilities.h"
#include "../../models/DMX/DmxChannelNode.h"

#include "Parallel.h"
#include <log.h>


ISPCComputeUtilities ISPCComputeUtilities::INSTANCE;


#include "LayerBlendingFunctions.ispc.h"


#ifndef __ISPC_ALIGN__
#if defined(__clang__) || !defined(_MSC_VER)
// Clang, GCC, ICC
#define __ISPC_ALIGN__(s) __attribute__((aligned(s)))
#define __ISPC_ALIGNED_STRUCT__(s) struct __ISPC_ALIGN__(s)
#else
// Visual Studio
#define __ISPC_ALIGN__(s) __declspec(align(s))
#define __ISPC_ALIGNED_STRUCT__(s) __ISPC_ALIGN__(s) struct
#endif
#endif

#ifndef __ISPC_STRUCT_v8_varying_SpacialData__
#define __ISPC_STRUCT_v8_varying_SpacialData__
__ISPC_ALIGNED_STRUCT__(32) v8_varying_SpacialData {
    __ISPC_ALIGN__(32)     uint32_t colorIdx[8];
    __ISPC_ALIGN__(32)     float x[8];
    __ISPC_ALIGN__(32)     float y[8];
    __ISPC_ALIGN__(32)     float r[8];
    __ISPC_ALIGN__(32)     uint32_t result[8];
};
#endif
#ifndef __ISPC_STRUCT_v16_varying_SpacialData__
#define __ISPC_STRUCT_v16_varying_SpacialData__
__ISPC_ALIGNED_STRUCT__(64) v16_varying_SpacialData {
    __ISPC_ALIGN__(64)     uint32_t colorIdx[16];
    __ISPC_ALIGN__(64)     float x[16];
    __ISPC_ALIGN__(64)     float y[16];
    __ISPC_ALIGN__(64)     float r[16];
    __ISPC_ALIGN__(64)     uint32_t result[16];
};
#endif
extern "C" {
    uint32_t getSpacialColorForGang(void *buffer, float xcenter, float ycenter, float maxradius, int active, int pc, void *d) {
        RenderBuffer *b = (RenderBuffer*)buffer;
        if (pc == 8) {
            v8_varying_SpacialData *data = (v8_varying_SpacialData*)d;
            for (int i = 0; i < pc; i++) {
                if ((active & (1 << i)) != 0) {
                    xlColor c;
                    b->palette.GetSpatialColor(data->colorIdx[i], xcenter, ycenter, data->x[i], data->y[i], data->r[i], maxradius, c);
                    data->result[i] = c.GetRGBA();
                }
            }
        } else if (pc == 16) {
            v16_varying_SpacialData *data = (v16_varying_SpacialData*)d;
            for (int i = 0; i < pc; i++) {
                if ((active & (1 << i)) != 0) {
                    xlColor c;
                    b->palette.GetSpatialColor(data->colorIdx[i], xcenter, ycenter, data->x[i], data->y[i], data->r[i], maxradius, c);
                    data->result[i] = c.GetRGBA();
                }
            }
        }
        return 0;
    }
}


class ISPCBlendFunctionInfo {
public:
    ISPCBlendFunctionInfo(const char *fn, std::function<void(const struct ispc::LayerBlendingData &, uint32_t * result, const uint32_t *, const uint32_t *)>  &&f, int mtd = 0) : name(fn), mixTypeData(mtd), function(f) {
        
    }
    ~ISPCBlendFunctionInfo() {
        
    }
    std::string name;
    int mixTypeData;
    std::function<void(const struct ispc::LayerBlendingData &, uint32_t * result, const uint32_t *, const uint32_t *)> function;
};

class ISPCComputeUtilitiesData {
public:
    ISPCComputeUtilitiesData() {
        set(MixTypes::Mix_Normal, "NormalBlendFunction", ispc::NormalBlendFunction);
        set(MixTypes::Mix_Effect1, "Effect1_2_Function", ispc::Effect1_2_Function);
        set(MixTypes::Mix_Effect2, "Effect1_2_Function", ispc::Effect1_2_Function, 1);
        set(MixTypes::Mix_Mask1, "Mask1Function", ispc::Mask1Function);
        set(MixTypes::Mix_Mask2, "Mask2Function", ispc::Mask2Function);
        set(MixTypes::Mix_Unmask1, "Unmask1Function", ispc::Unmask1Function);
        set(MixTypes::Mix_Unmask2, "Unmask2Function", ispc::Unmask2Function);
        set(MixTypes::Mix_TrueUnmask1, "TrueUnmask1Function", ispc::TrueUnmask1Function);
        set(MixTypes::Mix_TrueUnmask2, "TrueUnmask2Function", ispc::TrueUnmask2Function);
        set(MixTypes::Mix_Shadow_1on2, "Shadow_1on2Function", ispc::Shadow_1on2Function);
        set(MixTypes::Mix_Shadow_2on1, "Shadow_2on1Function", ispc::Shadow_2on1Function);
        set(MixTypes::Mix_Layered, "LayeredFunction", ispc::LayeredFunction);
        set(MixTypes::Mix_Average, "AveragedFunction", ispc::AveragedFunction);
        set(MixTypes::Mix_1_reveals_2, "Reveal12Function", ispc::Reveal12Function);
        set(MixTypes::Mix_2_reveals_1, "Reveal21Function", ispc::Reveal21Function);
        set(MixTypes::Mix_Additive, "AdditiveFunction", ispc::AdditiveFunction);
        set(MixTypes::Mix_Additive_Normalized, "AdditiveNormalizedFunction", ispc::AdditiveNormalizedFunction);
        set(MixTypes::Mix_Subtractive, "SubtractiveFunction", ispc::SubtractiveFunction);
        set(MixTypes::Mix_Max, "MaxFunction", ispc::MaxFunction);
        set(MixTypes::Mix_Min, "MinFunction", ispc::MinFunction);
        set(MixTypes::Mix_AsBrightness, "AsBrightnessFunction", ispc::AsBrightnessFunction);
        set(MixTypes::Mix_Highlight, "HighlightFunction", ispc::HighlightFunction);
        set(MixTypes::Mix_Highlight_Vibrant, "HighlightVibrantFunction", ispc::HighlightVibrantFunction);
        set(MixTypes::Mix_BottomTop, "BottomTopFunction", ispc::BottomTopFunction);
        set(MixTypes::Mix_LeftRight, "LeftRightFunction", ispc::LeftRightFunction);
    }

    ISPCBlendFunctionInfo* forMixType(MixTypes mt) const {
        size_t idx = (size_t)mt;
        if (idx < blendFunctions.size()) {
            return blendFunctions[idx].get();
        }
        return nullptr;
    }

    std::array<std::unique_ptr<ISPCBlendFunctionInfo>, (size_t)MixTypes::Mix_LAST> blendFunctions;

private:
    void set(MixTypes mt, const char* fn, std::function<void(const struct ispc::LayerBlendingData &, uint32_t * result, const uint32_t *, const uint32_t *)> f, int mtd = 0) {
        blendFunctions[(size_t)mt] = std::make_unique<ISPCBlendFunctionInfo>(fn, std::move(f), mtd);
    }
};

ISPCComputeUtilities::ISPCComputeUtilities() : data(nullptr) {
    data = new ISPCComputeUtilitiesData();
}
ISPCComputeUtilities::~ISPCComputeUtilities() {
    if (data) {
        delete data;
    }
}

bool ISPCComputeUtilities::blendLayers(PixelBufferClass *pixelBuffer, int effectPeriod, const std::vector<bool>& validLayers, int saveLayer, bool saveToPixels) {
    if (pixelBuffer->layers[saveLayer]->buffer.GetNodeCount() == 0) {
        return false;
    }
    if (pixelBuffer->blendDataBuffer.size() < (size_t)pixelBuffer->layers[saveLayer]->buffer.GetNodeCount()) {
        pixelBuffer->blendDataBuffer.resize(pixelBuffer->layers[saveLayer]->buffer.GetNodeCount());
    }
    uint32_t * tmpBufferBlend = (uint32_t *)&pixelBuffer->blendDataBuffer[0];

    
    // first load the pixel data into the buffers for blending on each layer
    for (int l = validLayers.size() - 1; l >= 0; --l) {
        if (validLayers[l]) {
            auto layer = pixelBuffer->layers[l];
            std::vector<uint32_t> &tmpBufferLayer = layer->buffer.blendBuffer;
            uint32_t * result = (uint32_t *)&tmpBufferLayer[0];
            
            ispc::LayerBlendingData data;
            data.nodeCount = layer->buffer.GetNodeCount();
            data.startNode = 0;
            data.endNode = layer->buffer.GetNodeCount();
            data.bufferHi = layer->buffer.BufferHt;
            data.bufferWi = layer->buffer.BufferWi;
            data.useMask = layer->maskSize > 0;
            data.hueAdjust = layer->outputHueAdjust;
            data.valueAdjust = layer->outputValueAdjust;
            data.saturationAdjust = layer->outputSaturationAdjust;
            data.outputSparkleCount = layer->outputSparkleCount;
            data.contrast = layer->contrast;
            data.brightness = layer->outputBrightnessAdjust;
            data.isChromaKey = layer->isChromaKey;
            data.chromaSensitivity = layer->chromaSensitivity;
            data.chromaColor = layer->chromaKeyColour.GetRGBA();
            data.effectMixThreshold = layer->outputEffectMixThreshold;
            data.effectMixVaries = layer->effectMixVaries;
            data.brightnessLevel = layer->brightnessLevel;
            data.fadeFactor = layer->fadeFactor;
            
            // first, we grab the color for the node from the buffer for the layer and into a single [] of colors matching the nodes
            const uint32_t *src = (const uint32_t *)layer->buffer.pixels;
            if (layer->buffer.allSimpleIndex && !data.useMask)  {
                ispc::GetColorsISPCKernelSimple(data, (uint32_t*)result, src, layer->mask, &layer->buffer.indexVector[0]);
            } else {
                ispc::GetColorsISPCKernel(data, (uint32_t*)result, src, layer->mask, &layer->buffer.indexVector[0]);
            }
        }
    }
    constexpr int maxPerBlock = 4096;
    int count = pixelBuffer->layers[saveLayer]->buffer.GetNodeCount();
    if (count < maxPerBlock) {
        blendLayers(pixelBuffer, effectPeriod, validLayers, saveLayer, saveToPixels, 0, count);
    } else {
        int blocks = count / maxPerBlock;
        if ((count % maxPerBlock) != 0) {
            ++blocks;
        }
        parallel_for(
            0, blocks, [this, pixelBuffer, effectPeriod, &validLayers, saveLayer, saveToPixels, count](int i) {
                int start = i * maxPerBlock;
                int end = std::min(count, start + maxPerBlock);
                blendLayers(pixelBuffer, effectPeriod, validLayers, saveLayer, saveToPixels, start, end);
            },
            1);
    }
    
    if (saveToPixels) {
        auto layer = pixelBuffer->layers[saveLayer];
        
        uint32_t*target = (uint32_t *)layer->buffer.pixels;

        ispc::LayerBlendingData data;
        data.nodeCount = layer->buffer.GetNodeCount();
        data.bufferHi = layer->buffer.BufferHt;
        data.bufferWi = layer->buffer.BufferWi;
        data.useMask = false;
        data.hueAdjust = layer->outputHueAdjust;
        data.valueAdjust = layer->outputValueAdjust;
        data.saturationAdjust = layer->outputSaturationAdjust;
        data.outputSparkleCount = layer->outputSparkleCount;
        data.contrast = layer->contrast;
        data.brightness = layer->outputBrightnessAdjust;
        data.isChromaKey = layer->isChromaKey;
        data.chromaSensitivity = layer->chromaSensitivity;
        data.chromaColor = layer->chromaKeyColour.GetRGBA();
        data.effectMixThreshold = layer->outputEffectMixThreshold;
        data.effectMixVaries = layer->effectMixVaries;
        data.fadeFactor = layer->fadeFactor;
        data.startNode = 0;
        data.endNode = data.nodeCount;
        if (!data.useMask && layer->buffer.allSimpleIndex) {
            ispc::PutColorsForNodesSimple(data, target, tmpBufferBlend, nullptr, &layer->buffer.indexVector[0]);
        } else {
            ispc::PutColorsForNodes(data, target, tmpBufferBlend, nullptr, &layer->buffer.indexVector[0]);
        }
    }
    
    xlColor *colors = (xlColor*)(&pixelBuffer->blendDataBuffer[0]);
    auto& saveBuffer = pixelBuffer->layers[saveLayer]->buffer;
    int nc = saveBuffer.GetNodeCount();
    // Output map: hand the final colours to GetColors instead of copying them
    // through the node objects (see PixelBufferClass::DeferNodeColors).
    if (saveLayer == 0 && !saveToPixels && pixelBuffer->DeferNodeColors(colors, (size_t)nc)) {
        return true;
    }
    // A canvas pre-load of a layer other than 0 only needs the pixels written
    // above; nothing reads that layer's node colours (see RenderBuffer::Nodes).
    if (saveToPixels && saveLayer != 0) {
        return true;
    }
    for (int x = 0; x < nc; x++) {
        saveBuffer.Nodes[x]->SetColor(colors[x]);
    }
    if (pixelBuffer->BlendsChannelValues()) {
        // blended as channel values already (see ToChannelValues)
        for (uint32_t x : pixelBuffer->ChannelValueNodes(saveLayer)) {
            if ((int)x < nc) {
                saveBuffer.Nodes[x]->SetFromChannels(&colors[x].red);
            }
        }
    }
    return true;
}

// Model blending puts the model's existing channel values in a layer, and a
// head's channels can't share a pixel there. So for channel nodes every
// layer's colour becomes that channel's value (grey, keeping its alpha) and
// the existing value comes from the data layer's node, before the layers are
// blended.
void ISPCComputeUtilities::ToChannelValues(PixelBufferClass *pixelBuffer, const std::vector<bool>& validLayers, int saveLayer, int start, int end) {
    const int dataLayer = pixelBuffer->channelBlendLayer;
    const auto& saveBuffer = pixelBuffer->layers[saveLayer]->buffer;
    const auto& indices = pixelBuffer->ChannelValueNodes(saveLayer);
    const bool mixed = pixelBuffer->channelMixed;
    for (auto it = std::lower_bound(indices.begin(), indices.end(), (uint32_t)start); it != indices.end() && (int)*it < end; ++it) {
        const uint32_t x = *it;
        // With a raw layer among them the layers' nodes differ, so each
        // layer's own node says what its colour means; the saved layer's
        // stands in for a layer that has no channel node there.
        const auto* saveNode = mixed ? dynamic_cast<const DmxChannelNode*>(saveBuffer.Nodes[x].get())
                                     : static_cast<const DmxChannelNode*>(saveBuffer.Nodes[x].get());
        for (int l = validLayers.size() - 1; l >= 0; --l) {
            if (!validLayers[l]) {
                continue;
            }
            auto& layerBuffer = pixelBuffer->layers[l]->buffer;
            if (x >= layerBuffer.blendBuffer.size() || x >= layerBuffer.Nodes.size()) {
                continue;
            }
            xlColor c;
            uint8_t v;
            if (l == dataLayer) {
                layerBuffer.Nodes[x]->GetColor(c);
                v = c.red;
                c.alpha = 255;
            } else {
                std::memcpy(static_cast<void*>(&c), &layerBuffer.blendBuffer[x], sizeof(c));
                const DmxChannelNode* node = saveNode;
                if (mixed) {
                    const auto* own = dynamic_cast<const DmxChannelNode*>(layerBuffer.Nodes[x].get());
                    node = own != nullptr ? own : pixelBuffer->channelRawLayer[l] ? nullptr : saveNode;
                }
                v = node != nullptr ? node->ToChannel(c) : c.red;
            }
            c.red = c.green = c.blue = v;
            std::memcpy(&layerBuffer.blendBuffer[x], &c, sizeof(c));
        }
    }
}

// A colour with each component at most `limit`.
static uint32_t LimitColor(uint32_t color, uint8_t limit) {
    xlColor c;
    std::memcpy(static_cast<void*>(&c), &color, sizeof(c));
    c.red = std::min(c.red, limit);
    c.green = std::min(c.green, limit);
    c.blue = std::min(c.blue, limit);
    std::memcpy(&color, &c, sizeof(c));
    return color;
}

// The mixes where one layer decides whether, or how much of, the other shows.
static bool GatesOtherLayer(MixTypes mix) {
    switch (mix) {
    case MixTypes::Mix_Unmask1:
    case MixTypes::Mix_Unmask2:
    case MixTypes::Mix_TrueUnmask1:
    case MixTypes::Mix_TrueUnmask2:
    case MixTypes::Mix_Min:
    case MixTypes::Mix_AsBrightness:
        return true;
    default:
        return false;
    }
}

// The mixes where the layer below decides whether the layer above shows.
static bool GatedFromBelow(MixTypes mix) {
    return GatesOtherLayer(mix) || mix == MixTypes::Mix_Highlight || mix == MixTypes::Mix_Highlight_Vibrant;
}

static uint8_t ColorLevel(uint32_t color) {
    xlColor c;
    std::memcpy(static_cast<void*>(&c), &color, sizeof(c));
    return std::max(c.red, std::max(c.green, c.blue));
}

void ISPCComputeUtilities::blendLayers(PixelBufferClass *pixelBuffer, int effectPeriod, const std::vector<bool>& validLayers, int saveLayer, bool saveToPixels, int start, int end) {
    uint32_t * tmpBufferBlend = (uint32_t *)&pixelBuffer->blendDataBuffer[0];
    for (int l = validLayers.size() - 1; l >= 0; --l) {
        if (validLayers[l]) {
            auto layer = pixelBuffer->layers[l];
            std::vector<uint32_t> &tmpBufferLayer = layer->buffer.blendBuffer;
            uint32_t * result = (uint32_t *)&tmpBufferLayer[0];

            ispc::LayerBlendingData data;
            data.startNode = start;
            data.endNode = end;
            data.nodeCount = layer->buffer.GetNodeCount();
            data.bufferHi = layer->buffer.BufferHt;
            data.bufferWi = layer->buffer.BufferWi;
            data.useMask = layer->maskSize > 0;
            data.hueAdjust = layer->outputHueAdjust;
            data.valueAdjust = layer->outputValueAdjust;
            data.saturationAdjust = layer->outputSaturationAdjust;
            data.outputSparkleCount = layer->outputSparkleCount;
            data.contrast = layer->contrast;
            data.brightness = layer->outputBrightnessAdjust;
            data.isChromaKey = layer->isChromaKey;
            data.chromaSensitivity = layer->chromaSensitivity;
            data.chromaColor = layer->chromaKeyColour.GetRGBA();
            data.effectMixThreshold = layer->outputEffectMixThreshold;
            data.effectMixVaries = layer->effectMixVaries;
            data.brightnessLevel = layer->brightnessLevel;
            data.fadeFactor = layer->fadeFactor;
            
            if (layer->needsHSVAdjust) {
                ispc::AdjustHSV(data, result);
            }
            if (layer->use_music_sparkle_count ||
                layer->sparkle_count > 0 ||
                layer->outputSparkleCount > 0) {
                
                data.sparkleColor = layer->sparklesColour.GetRGBA();
                data.sparkleFrame = effectPeriod - layer->buffer.curEffStartPer;
                ispc::ApplySparkles(data, result, &pixelBuffer->sparklesVector[0]);
            }
            if (layer->contrast != 0 || layer->outputBrightnessAdjust != 100) {
                ispc::AdjustBrightnessContrast(data, result);
            }
            if (layer->brightnessLevel) {
                ispc::AdjustBrightnessLevel(data, result);
            }
        }
    }
    
    if (pixelBuffer->BlendsChannelValues()) {
        ToChannelValues(pixelBuffer, validLayers, saveLayer, start, end);
    }

    // A layer driving only the output or only the lights of channel nodes
    // leaves the other channels as the layers below made them: those are
    // saved before the layer is blended in and put back after.
    const auto& channelIdx = pixelBuffer->layers[saveLayer]->buffer.channelNodeIndices;
    const auto& channelNodes = pixelBuffer->layers[saveLayer]->buffer.Nodes;
    std::vector<std::pair<uint32_t, uint32_t>> kept;
    auto keepOthers = [&](int filter) {
        kept.clear();
        for (auto it = std::lower_bound(channelIdx.begin(), channelIdx.end(), (uint32_t)start); it != channelIdx.end() && (int)*it < end; ++it) {
            const auto* node = static_cast<const DmxChannelNode*>(channelNodes[*it].get());
            if (node->IsLight() != (filter == 2)) {
                kept.emplace_back(*it, tmpBufferBlend[*it]);
            }
        }
    };

    // Nodes of channels pixel effects may not raise are blended a second time,
    // with every layer held to its limit. They end at the lower of the two, so
    // a pixel layer that masked such a channel off still does. Where the mix
    // makes one layer the gate for the other, a pixel layer keeps its real
    // colour as the gate, and only the result is held to the limit: at 0 it
    // would close the gate on a DMX effect it lets through.
    struct BlockedNode {
        uint32_t node;
        size_t idx;
        uint32_t value;
        uint32_t below; // what all the layers below made of it
        bool channel;
    };
    std::vector<BlockedNode> blocked;
    if (pixelBuffer->blockedBlend != PixelBufferClass::BlockedBlend::Off) {
        const auto& idxs = pixelBuffer->layers[saveLayer]->buffer.blockedNodeIndices;
        for (auto it = std::lower_bound(idxs.begin(), idxs.end(), (uint32_t)start); it != idxs.end() && (int)*it < end; ++it) {
            const auto* node = dynamic_cast<const DmxChannelNode*>(channelNodes[*it].get());
            // A held arm has its value whatever the layers do.
            if (saveToPixels || node == nullptr || node->GetKind() != DmxChannelNode::Kind::Constant) {
                blocked.push_back({ *it, (size_t)(it - idxs.begin()), 0, 0, node != nullptr });
            }
        }
    }

    // now all the pixels are loaded and adjusted, now start the blending
    bool first = true;
    for (int l = validLayers.size() - 1; l >= 0; --l) {
        if (validLayers[l]) {
            auto layer = pixelBuffer->layers[l];
            const int filter = pixelBuffer->channelFilter ? layer->dmxChannels : 0;
            if (filter != 0) {
                keepOthers(filter);
                if (first) {
                    // Nothing below: the other channels are off.
                    for (auto& k : kept) {
                        k.second = 0;
                    }
                }
            }
            std::vector<uint32_t> &tmpBufferLayer = layer->buffer.blendBuffer;
            uint32_t * src = (uint32_t *)&tmpBufferLayer[0];

            ispc::LayerBlendingData data;
            data.startNode = start;
            data.endNode = end;
            data.nodeCount = layer->buffer.GetNodeCount();
            data.bufferHi = layer->buffer.BufferHt;
            data.bufferWi = layer->buffer.BufferWi;
            data.useMask = layer->maskSize > 0;
            data.hueAdjust = layer->outputHueAdjust;
            data.valueAdjust = layer->outputValueAdjust;
            data.saturationAdjust = layer->outputSaturationAdjust;
            data.outputSparkleCount = layer->outputSparkleCount;
            data.contrast = layer->contrast;
            data.brightness = layer->outputBrightnessAdjust;
            data.isChromaKey = layer->isChromaKey;
            data.chromaSensitivity = layer->chromaSensitivity;
            data.chromaColor = layer->chromaKeyColour.GetRGBA();
            data.effectMixThreshold = layer->outputEffectMixThreshold;
            data.effectMixVaries = layer->effectMixVaries;
            data.brightnessLevel = layer->brightnessLevel;
            data.fadeFactor = layer->fadeFactor;
            
            for (auto& b : blocked) {
                b.below = tmpBufferBlend[b.node];
            }
            const ISPCBlendFunctionInfo* mix = nullptr; // none for the first layer
            if (first) {
                first = false;
                ispc::FirstLayerFade(data, tmpBufferBlend, src);
            } else {
                // Average applies the fade itself, as the layer's weight in the mix
                if (!layer->buffer.allowAlpha && layer->fadeFactor != 1.0 && layer->mixType != MixTypes::Mix_Average) {
                    // need to fade the first here as we're not mixing anything
                    ispc::NonAlphaFade(data, src);
                }
                
                ISPCBlendFunctionInfo* f = this->data->forMixType(layer->mixType);
                if (f == nullptr) {
                    static bool warned = false;
                    if (!warned) {
                        warned = true;
                        spdlog::warn("ISPCComputeUtilities::blendLayers: no blend function for MixType {} -- falling back to Mix_Normal", (int)layer->mixType);
                    }
                    f = this->data->forMixType(MixTypes::Mix_Normal);
                }
                if (layer->mixType == MixTypes::Mix_Average && layer->buffer.allowAlpha) {
                    // Average does not fade a layer drawn with its own alpha channel
                    data.fadeFactor = 1.0;
                }
                data.mixTypeData = f->mixTypeData;
                f->function(data, tmpBufferBlend, src, &layer->buffer.indexVector[0]);
                mix = f;
            }
            for (auto& b : blocked) {
                if (filter == 2 && b.channel) {
                    continue; // left as the layers below made it
                }
                const uint32_t blended = tmpBufferBlend[b.node];
                const uint32_t color = src[b.node];
                const uint8_t limit = pixelBuffer->BlockedLimit(l, b.idx, b.node, effectPeriod, saveToPixels);
                const uint32_t limited = LimitColor(color, limit);
                const uint8_t ceiling = std::max(ColorLevel(b.value), ColorLevel(limited));
                const bool gate = mix != nullptr && limit != 255 && GatesOtherLayer(layer->mixType);
                const bool gated = mix != nullptr && limit == 255 && GatedFromBelow(layer->mixType);
                src[b.node] = gate ? color : limited;
                tmpBufferBlend[b.node] = gated ? b.below : b.value;
                data.startNode = b.node;
                data.endNode = b.node + 1;
                if (mix == nullptr) {
                    ispc::FirstLayerFade(data, tmpBufferBlend, src);
                } else {
                    mix->function(data, tmpBufferBlend, src, &layer->buffer.indexVector[0]);
                }
                b.value = tmpBufferBlend[b.node];
                if (limit != 255 || gated) {
                    b.value = LimitColor(b.value, ceiling);
                }
                src[b.node] = color;
                tmpBufferBlend[b.node] = blended;
            }
            if (filter != 0) {
                for (const auto& [x, v] : kept) {
                    tmpBufferBlend[x] = v;
                }
            }
        }
    }

    const bool record = pixelBuffer->blockedBlend == PixelBufferClass::BlockedBlend::Record;
    for (const auto& b : blocked) {
        const uint8_t level = ColorLevel(b.value);
        if (record) {
            pixelBuffer->layers[saveLayer]->blockedCeiling[b.idx] = std::min(level, ColorLevel(tmpBufferBlend[b.node]));
        } else {
            tmpBufferBlend[b.node] = LimitColor(tmpBufferBlend[b.node], level);
        }
    }
}
