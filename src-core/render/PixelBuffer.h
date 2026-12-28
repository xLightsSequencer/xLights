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

#include <atomic>
#include <cstdint>
#include <utility>
#include <vector>

#include "Color.h"
#include "GPURenderUtils.h"
#include "RenderBuffer.h"
#include "RenderUtils.h"
#include "ValueCurve.h"
#include "models/Model.h"
#include "models/SingleLineModel.h"

/**
 * \brief enumeration of the different techniques used in layering effects
 */

enum class MixTypes {
    Mix_Normal,      /** Layered with Alpha channel considered **/
    Mix_Effect1,     /**<  Effect 1 only */
    Mix_Effect2,     /**<  Effect 2 only */
    Mix_Mask1,       /**<  Effect 2 color shows where Effect 1 is black */
    Mix_Mask2,       /**<  Effect 1 color shows where Effect 2 is black */
    Mix_Unmask1,     /**<  Effect 2 color shows where Effect 1 is not black but with no fade ... black becomes white*/
    Mix_Unmask2,     /**<  Effect 1 color shows where Effect 2 is not black but with no fade ... black becomes white*/
    Mix_TrueUnmask1, /**<  Effect 2 color shows where Effect 1 is not black */
    Mix_TrueUnmask2, /**<  Effect 1 color shows where Effect 2 is black */
    Mix_1_reveals_2, /**<  Effect 2 color only shows if Effect 1 is black  1 reveals 2 */
    Mix_2_reveals_1, /**<  Effect 1 color only shows if Effect 2 is black */
    Mix_Layered,     /**<  Effect 1 is back ground and shows only when effect 2 is black */
    Mix_Average,     /**<  Average color value between effects per pixel */
    Mix_BottomTop,
    Mix_LeftRight,
    Mix_Shadow_1on2, /**< Take value and saturation from Effect 1 and put them onto effect 2, leave hue alone on effect 2 */
    Mix_Shadow_2on1, /**< Take value and saturation from Effect 3 and put them onto effect 2, leave hue alone on effect 1 */
    Mix_Additive,
    Mix_Subtractive,
    Mix_AsBrightness,
    Mix_Max,
    Mix_Min,
    Mix_Highlight,
    Mix_Highlight_Vibrant,
    Mix_LAST /** not a real mix type -- sentinel/count terminator, must stay last */
};

class Effect;
class SequenceElements;
class SettingsMap;
class DimmingCurve;
class ModelGroup;
class MetalPixelBufferComputeData;

// The sub-buffer resolved for one frame, quantized to buffer cells. Node
// mapping depends on the sub-buffer definition only through these integers,
// so an unchanged rect means the node mapping does not need rebuilding.
struct SubBufferRect {
    int x1 = 0;
    int y1 = 0;
    int x2 = 0;
    int y2 = 0;

    bool operator==(const SubBufferRect& o) const {
        return x1 == o.x1 && y1 == o.y1 && x2 == o.x2 && y2 == o.y2;
    }
    bool operator!=(const SubBufferRect& o) const {
        return !(*this == o);
    }
};

// A parsed sub-buffer definition string: the six fields (x1, y1, x2, y2 and
// the x/y centre offsets) as either a static value or a value curve. Parsing
// is hoisted out of the per-frame path.
// The channels a render job may write, indexed by 0-based start channel;
// empty means every channel. The id changes with the contents (0 only for the
// empty restriction), so a cache keyed on it can't outlive the bits it was
// built from, as one keyed on the address could when a new restriction reuses
// an old one's storage. GetColors may keep a pointer to the bits until the
// buffer's next GetColors or node flush, so the restriction must outlive that.
class ChannelRestriction {
public:
    ChannelRestriction() = default;
    explicit ChannelRestriction(std::vector<bool> bits);
    ChannelRestriction(const ChannelRestriction&) = default;
    ChannelRestriction& operator=(const ChannelRestriction&) = default;
    // A moved-from restriction is empty, so it gives up its id.
    ChannelRestriction(ChannelRestriction&& o) noexcept;
    ChannelRestriction& operator=(ChannelRestriction&& o) noexcept;

    const std::vector<bool>& bits() const {
        return _bits;
    }
    uint64_t id() const {
        return _id;
    }

private:
    std::vector<bool> _bits;
    uint64_t _id = 0;
};

class SubBufferSpec {
public:
    void Parse(const std::string& subBuffer);
    void Invalidate() {
        parsed = false;
    }
    bool IsParsed() const {
        return parsed;
    }
    SubBufferRect ComputeRect(float progress, long startMS, long endMS, int bufferWi, int bufferHi);

private:
    bool parsed = false;
    bool hasCurve[6] = { false, false, false, false, false, false };
    float statics[6] = { 0.0f, 0.0f, 100.0f, 100.0f, 0.0f, 0.0f };
    ValueCurve curves[6];
};

class PixelBufferClass {
public:
    // What draws a layer: nothing, a pixel effect, or an effect that sets
    // machine channels itself (DMX, SFX).
    enum class LayerSource : uint8_t { None, Pixels, Machine };

private:
    class LayerInfo {
    public:
        LayerInfo(RenderContext* ctx, PixelBufferClass *p, const Model *m) :
            buffer(ctx, p, m) {
            inMaskFactor = 1.0;
            outMaskFactor = 1.0;
            blur = 0;
            rotation = 0.0f;
            rotations = 0;
            zoom = 1.0f;
            zoomquality = 1;
            rotationorder = "X, Y, Z";
            pivotpointx = 50;
            pivotpointy = 50;
            xrotation = 0;
            yrotation = 0;
            xpivot = 50;
            ypivot = 0;
            sparkle_count = 0;
            use_music_sparkle_count = false;
            music_sparkle_count_factor = 1.0;
            brightness = 100;
            hueadjust = 0;
            saturationadjust = 0;
            valueadjust = 0;
            contrast = 0;
            fadeFactor = 1.0;
            mixType = MixTypes::Mix_Normal;
            effectMixThreshold = 0.0;
            effectMixVaries = false;
            brightnessLevel = false;
            canvas = false;
            BufferHt = BufferWi = BufferOffsetX = BufferOffsetY = 0;
            persistent = false;
            modelBuffers = nullptr;
            freezeAfterFrame = 10000;
            suppressUntil = 0;
            fadeInSteps = fadeOutSteps = 0;
            inTransitionAdjust = outTransitionAdjust = 0;
            inTransitionReverse = outTransitionReverse = false;
            inTransitionBlur = outTransitionBlur = 0;
            stagger = 0;
        }
        RenderBuffer buffer;
        std::string bufferType;
        std::string camera;
        std::string bufferTransform;
        std::string subBuffer;
        std::string blurValueCurve;
        std::string sparklesValueCurve;
        std::string brightnessValueCurve;
        std::string hueAdjustValueCurve;
        std::string saturationAdjustValueCurve;
        std::string valueAdjustValueCurve;
        std::string rotationValueCurve;
        std::string xrotationValueCurve;
        std::string yrotationValueCurve;
        std::string zoomValueCurve;
        std::string rotationsValueCurve;
        std::string pivotpointxValueCurve;
        std::string pivotpointyValueCurve;
        std::string xpivotValueCurve;
        std::string ypivotValueCurve;
        std::string rotoZoom;
        int BufferHt;
        int BufferWi;
        int BufferOffsetX;
        int BufferOffsetY;
        ValueCurve BlurValueCurve;
        ValueCurve SparklesValueCurve;
        ValueCurve BrightnessValueCurve;
        ValueCurve HueAdjustValueCurve;
        ValueCurve SaturationAdjustValueCurve;
        ValueCurve ValueAdjustValueCurve;
        ValueCurve RotationValueCurve;
        ValueCurve XRotationValueCurve;
        ValueCurve YRotationValueCurve;
        ValueCurve ZoomValueCurve;
        ValueCurve RotationsValueCurve;
        ValueCurve PivotPointXValueCurve;
        ValueCurve PivotPointYValueCurve;
        ValueCurve XPivotValueCurve;
        ValueCurve YPivotValueCurve;
        ValueCurve InTransitionAdjustValueCurve;
        ValueCurve OutTransitionAdjustValueCurve;
        int sparkle_count;
        bool use_music_sparkle_count = false;
        float music_sparkle_count_factor;
        int blur;
        int rotation;
        int xrotation;
        int yrotation;
        float rotations;
        float zoom;
        int zoomquality;
        std::string rotationorder;
        bool brightnessLevel = false;
        int pivotpointx;
        int pivotpointy;
        int xpivot;
        int ypivot;
        int brightness;
        int hueadjust;
        int saturationadjust;
        int valueadjust;
        int contrast;
        double fadeFactor = 1.0f;
        MixTypes mixType;
        float effectMixThreshold;
        bool effectMixVaries;
        bool canvas = false;
        // Which channels of DMX channel-node models (emitters, light bars,
        // servos) this layer drives; the rest pass through from the layers
        // below. 0: all, 1: output only (everything but the lights), 2:
        // lights only.
        int dmxChannels = 0;
        bool persistent = false;
        bool renderingDisabled = false;
        int fadeInSteps;
        int fadeOutSteps;
        std::string inTransitionType;
        std::string outTransitionType;
        std::string type;
        std::string transform;
        int inTransitionAdjust;
        int outTransitionAdjust;
        bool inTransitionReverse;
        bool outTransitionReverse;
        int inTransitionBlur;
        int outTransitionBlur;
        float inMaskFactor = 1.0f;
        float outMaskFactor = 1.0f;
        int stagger;

        std::vector<std::unique_ptr<RenderBuffer>>* modelBuffers = nullptr;
        std::vector<std::unique_ptr<RenderBuffer>> shallowModelBuffers;
        std::vector<std::unique_ptr<RenderBuffer>> deepModelBuffers;

        // Flattened node/coord walks for the "Per Model" group <-> member-model
        // pixel copies, built once per layer settings change.
        struct PerModelCopyMap {
            struct Op {
                int32_t dst;
                int32_t src; // < 0 when the source coord falls outside its buffer
            };
            struct ModelOps {
                std::vector<Op> unmerge; // group pixel -> model pixel
                std::vector<Op> merge;   // model pixel -> group pixel
                size_t nodeStart = 0;
                size_t nodeCount = 0;
                int wi = 0;
                int ht = 0;
                bool dmx = false; // model SetPixel() does DMX channel translation, not a plain store
            };
            std::vector<ModelOps> models;
            const std::vector<std::unique_ptr<RenderBuffer>>* builtFor = nullptr;
            size_t groupNodeCount = 0;
            int groupWi = 0;
            int groupHt = 0;
            // Two member models write the same group-buffer cell, so the merge
            // result depends on model order (last model wins). Merging across
            // models in parallel would make that racy, so it stays serial.
            bool groupOverlap = false;
            bool valid = false;

            void invalidate() {
                valid = false;
            }
            void clear() {
                models.clear();
                builtFor = nullptr;
                groupNodeCount = 0;
                groupWi = groupHt = 0;
                groupOverlap = false;
                valid = false;
            }
        };
        PerModelCopyMap perModelMap;
        bool isChromaKey = false;
        xlColor chromaKeyColour = xlBLACK;
        xlColor sparklesColour = xlWHITE;
        int chromaSensitivity = 1;
        int freezeAfterFrame = 99999;
        int suppressUntil = 0;

        std::vector<uint8_t> maskVector;
        uint8_t* mask = nullptr;
        size_t maskSize = 0;
        size_t maskMaxSize = 0;

        SubBufferSpec subBufferSpec;
        SubBufferRect subBufferRect;
        bool subBufferRectValid = false;
        int fullBufferWi = 0;
        int fullBufferHt = 0;

        void renderTransitions(bool isFirstFrame, RenderBuffer* prevRB);
        void calculateMask(const std::string& type, bool mode, bool isFirstFrame);
        bool isMasked(int x, int y);

        // Only a Machine layer may raise a blocked channel (see
        // Model::GetPixelBlockedChannels). A canvas layer may keep what the
        // layers it was drawn over had there: one value per blocked node,
        // good for the period it was pre-loaded in.
        LayerSource source = LayerSource::None;
        std::vector<uint8_t> blockedCeiling;
        int blockedCeilingPeriod = -1;

        void clear();
        // What is known about the layer, so work that would only rewrite the
        // same values can be skipped. One state, so the two marks exclude each
        // other:
        //  Clear    - the pixels (and per-model buffers) are all zero. Set by
        //             the render loop after it clears a layer that then gets no
        //             effect; lets an idle layer skip its per-frame clear.
        //  ZeroLoad - the last SetColors read all-zero channel data over
        //             zeroLoadRanges, and the pixels and the nodes it wrote still
        //             hold what it left; lets SetColors skip reloading the
        //             same zeros.
        // Only the render loop sets Clear and only SetColors sets ZeroLoad.
        // Every PixelBufferClass method that writes the layer's pixels calls
        // markWritten(); one that writes only its nodes calls
        // markNodesWritten() (Clear says nothing about nodes). The render loop
        // drops both through SetLayerKnownClear for the writes it makes itself.
        enum class Content : uint8_t { Unknown, Clear, ZeroLoad };
        Content content = Content::Unknown;

        // Deferral (see SetDeferIdleLayers).
        bool idle = false;           // has no effect; only set on a layer that can be released
        bool built = true;           // false: holds no nodes or pixels
        bool clearOnBuild = false;   // the render loop has cleared it, so a build must too
        bool keepGpuPixels = false;  // see SetLayerKeepsGpuPixels
        bool readWhileIdle = false;  // a transition above read it since the last ReleaseIdleLayer
        bool hold = false;           // see SetLayerHold
        uint64_t releasedBytes = 0;  // what the last ReleaseLayerStorage freed

        void markWritten() { content = Content::Unknown; }
        void markNodesWritten() {
            if (content == Content::ZeroLoad) {
                content = Content::Unknown;
            }
        }
        // The node channels the ZeroLoad load read, as merged [start, end)
        // runs clamped to zeroLoadNumChannels. Rebuilt by the full load that
        // sets ZeroLoad, never carried over from an older node set.
        std::vector<std::pair<uint32_t, uint32_t>> zeroLoadRanges;
        unsigned int zeroLoadNumChannels = 0;
        // Whether that load wrote the plain RGB nodes too, not only their pixels.
        bool zeroLoadPlainNodes = false;
        // On a buffer with dimming curves: each distinct (model, colour the
        // zero channels gave) of that load and what the model's curve turned it
        // into. A skip re-runs the curves on these colours and needs the same
        // results, so a curve replaced since the load forces a full one.
        struct ZeroLoadCurve {
            const Model* model;
            xlColor in;
            xlColor out;
        };
        std::vector<ZeroLoadCurve> zeroLoadCurves;

        float outputHueAdjust = 0.0f;
        float outputSaturationAdjust = 0.0f;
        float outputValueAdjust = 0.0f;
        bool needsHSVAdjust = false;
        int outputSparkleCount = 0;
        int outputBrightnessAdjust = 100;
        float outputEffectMixThreshold = 0.0f;

        struct ColorAdjust {
            float hueAdjust = 0.0f;
            float saturationAdjust = 0.0f;
            float valueAdjust = 0.0f;
            int brightnessAdjust = 100;
            bool needsHSVAdjust = false;
        };
        // The output* members above are only refreshed for layers that get
        // rendered this frame - a frozen layer (or the canvas layer itself,
        // which is blended before its own transitions run) keeps stale ones, and
        // the node blend depends on that. So the pixel-grid path keeps its own
        // copy rather than sharing them.
        ColorAdjust mixedColorAdjust;
        int mixedColorAdjustPeriod = -1;

        void calculateColorAdjust(int effectPeriod, ColorAdjust& adjust);
        void calculateNodeOutputParams(int effectPeriod);

    private:
        void blurMaskToAlpha(int blurAmount);
        void createSquareExplodeMask(bool end);
        void createCircleExplodeMask(bool end);
        void createWipeMask(bool end);
        void createFromMiddleMask(bool end);
        void createClockMask(bool end);
        void createBlindsMask(bool end);
        void createBlendMask(bool end);
        void createSlideChecksMask(bool end);
        void createSlideBarsMask(bool end);

        friend class MetalPixelBufferComputeData;
        friend class VulkanPixelBufferComputeData;
    };

    PixelBufferClass(const PixelBufferClass& cls);
    PixelBufferClass& operator=(const PixelBufferClass&);
    int numLayers = 0;
    std::vector<LayerInfo*> layers;
    std::vector<uint16_t> sparklesVector;
    std::vector<uint32_t> blendDataBuffer;
    uint16_t *sparkles = nullptr;
    int frameTimeInMs = 50;
    // Set once in reset() from layers[0]'s node/model set -- valid for the
    // buffer's whole render-job lifetime (models are fixed once assigned;
    // a model settings edit bumps the model generation and rebuilds the
    // render tree, which reallocates this buffer via a fresh reset()).
    bool anyDimmingCurve = false;
    // The layer SetColors last loaded with output channel values (model
    // blending), consumed by the next CalcOutput; -1 for none.
    int channelDataLayer = -1;
    // During a CalcOutput: the layer holding channel values that channel
    // nodes blend in channel terms rather than as colours; -1 for none.
    int channelBlendLayer = -1;
    // During a CalcOutput: some layer drives only part of the channel nodes.
    bool channelFilter = false;
    // Layer-0 nodes (ascending) no layer of the last CalcOutput drives, because
    // every one is set to the other part. GetColors leaves their channels to
    // the rows below.
    std::vector<uint32_t> undrivenNodes;
    // During a CalcOutput: some layer holds raw channel values (the SFX
    // buffer style), so the layers' nodes disagree on what a colour means
    // and every layer's colour becomes a channel value by its own node.
    bool channelMixed = false;
    // Which layers hold raw channel values, and the nodes blended in channel
    // terms (ascending) when channelMixed.
    std::vector<bool> channelRawLayer;
    std::vector<uint32_t> channelMixedIdx;
    // Some model of the buffer has channels pixel effects may not raise.
    bool hasBlockedChannels = false;
    // During a CalcOutput: what the blend does for the blocked nodes. Limit:
    // no layer but the DMX and SFX effects' raises them. Record: note what
    // they came to as the canvas layer's ceiling, and leave the pixels alone.
    enum class BlockedBlend : uint8_t { Off, Limit, Record };
    BlockedBlend blockedBlend = BlockedBlend::Off;
    // During a CalcOutput: the model blending input, or -1.
    int blockedDataLayer = -1;
    // Returns true when the CPU blend is needed for it.
    bool SetUpBlockedBlend(int EffectPeriod, const std::vector<bool>& validLayers, int saveLayer, bool saveToPixels, int dataLayer);
    // The most `layer` may put in the blocked node `node`, the `idx`th of
    // them; 255 for no limit.
    [[nodiscard]] uint8_t BlockedLimit(int layer, size_t idx, uint32_t node, int EffectPeriod, bool saveToPixels) const;
    [[nodiscard]] bool BlendsChannelValues() const { return channelBlendLayer >= 0 || channelMixed; }
    [[nodiscard]] const std::vector<uint32_t>& ChannelValueNodes(int saveLayer) const {
        return channelMixed ? channelMixedIdx : layers[saveLayer]->buffer.channelNodeIndices;
    }

    // Output-map state (see DeferNodeColors).  0 = nodes current, 1 = blended
    // colours deferred, 2 = deferred colours already written to seqData (the
    // nodes would hold them with the dimming curve applied).
    mutable int deferredState = 0;
    mutable const xlColor* deferredColors = nullptr;
    // How many colours `deferredColors` holds; bounds every read of it.
    mutable size_t deferredCount = 0;
    // What GetColors wrote with, so a later flush dims exactly the nodes it
    // dimmed (the restriction belongs to the render job that owns this buffer).
    mutable unsigned int deferredNumChannels = 0;
    mutable const std::vector<bool>* deferredRestrict = nullptr;
    // Set by BuildOutputMap, cleared by InvalidateOutputMap, which every site
    // that rebuilds the layer-0 nodes calls.
    bool outMapBuilt = false;
    bool outMapOk = false;
    // The layer-0 node count the map covers.
    size_t outMapNodes = 0;
    // The map: segments in node order, each covering the next `count` nodes.
    // kind 0: plain RGB NodeBaseClass nodes, written from the colour array,
    // the k-th starting at chan + 3k, all with the same curve slot and channel
    // offsets (more than one node only when the offsets are a permutation of
    // 0,1,2), or at chan - 3k when `rev` is set (a reversed submodel or
    // string); 1: one node of any other type, which goes through its own
    // SetColor/GetForChannels as before; 2: missing nodes.
    struct OutMapSeg {
        uint32_t count = 0;
        uint32_t chan = 0;
        uint16_t curve = 0;
        uint8_t off[3] = { 0, 1, 2 };
        uint8_t kind = 0;
        uint8_t rev = 0;
    };
    // One per model in the buffer: that model's dimming curve as per-channel
    // tables when it has them, rebuilt by every GetColors.
    struct OutMapCurve {
        const Model* model = nullptr;
        const DimmingCurve* curve = nullptr;
        bool tables = false;
        uint8_t r[256], g[256], b[256];
    };
    std::vector<OutMapSeg> outMapSegs;
    std::vector<OutMapCurve> outMapCurves;
    // Per segment: whether every node in it starts inside the job's channel
    // restriction, cached per restriction id.
    bool outMapRangeValid = false;
    uint64_t outMapRangeId = 0;
    std::vector<uint8_t> outMapSegInRange;
    bool BuildOutputMap();
    // Layer-0 nodes were (or are about to be) rebuilt: the map and any deferred
    // colours describe the old nodes, so neither may be used again.
    void InvalidateOutputMap();
    void ApplyNodeDimmingCurve(NodeBaseClass& n) const;
    static void BuildInputMap(RenderBuffer& rb);
    bool BlendMayReadPlainNodes(int layer) const;
    void WriteDrivenNodes(unsigned char* fdata, const std::vector<bool>& restrictRange, unsigned int numChannels);
    void WriteDeferredColors(unsigned char* fdata, const ChannelRestriction& restriction, unsigned int numChannels);

    // both fg and bg may be modified, bg will contain the new, mixed color to be the bg for the next mix
    void mixColors(int x, int y, xlColor& fg, xlColor& bg, int layer);
    void reset(int layers, int timing, bool isNode = false);
    bool deferIdleLayers = false;
    bool releaseTempPixels = false;
    void BuildLayer(int layer);
    void ReleaseLayerStorage(int layer);
    void Blur(LayerInfo* layer, float offset);
    void RotoZoom(LayerInfo* layer, float offset);
    void RotateX(RenderBuffer& buffer, GPURenderUtils::RotoZoomSettings& settings);
    void RotateY(RenderBuffer& buffer, GPURenderUtils::RotoZoomSettings& settings);
    void RotateZAndZoom(RenderBuffer& buffer, GPURenderUtils::RotoZoomSettings& settings);

    void GetMixedColor(int node, const std::vector<bool>& validLayers, int EffectPeriod, int saveLayer, bool saveToPixels);

    void BuildPerModelCopyMap(LayerInfo* inf);
    bool PerModelCopyMapUsable(const LayerInfo* inf) const;
    void UnMergeBuffersForLayerScalar(int layer);
    void MergeBuffersForLayerScalar(int layer);

    std::string modelName;
    std::string lastBufferType;
    std::string lastCamera;
    std::string lastBufferTransform;
    const Model* model = nullptr;
    Model* zbModel = nullptr;
    SingleLineModel* ssModel = nullptr;
    RenderContext* renderContext = nullptr;

public:
    static std::vector<std::string> GetMixTypes();
    // Hoists the per-layer curve/HSV params GetMixedColor(x, y, ...) needs. Call
    // once (single threaded) for an EffectPeriod before running the pixel loop;
    // GetMixedColor recomputes them itself for any layer that was missed.
    void PrepareMixedColorParams(const std::vector<bool>& validLayers, int EffectPeriod);
    void GetMixedColor(int x, int y, xlColor& c, const std::vector<bool>& validLayers, int EffectPeriod);
    // Second half of a canvas pre-load: after CalcOutput(..., layer, true) has
    // written every pixel a node of `layer` covers, write the rest from the
    // layers below.
    void FillCanvasGaps(int layer, const std::vector<bool>& validLayers, int EffectPeriod);
    // Whether a canvas pre-load writes every pixel of the layer, so clearing it
    // first is wasted work. A DMX buffer's SetPixel only writes the fixture's
    // channels, and a Per Model layer's clear also clears its model buffers.
    bool CanvasPreloadWritesWholeLayer(int layer) const;
    // Whether a canvas pre-load from these layers would leave nothing behind but
    // the layer's pixels, so that it can be left out if those are not read. (On
    // layer 0 it also writes the nodes, which the frame's final blend replaces.)
    // One with a layer to blend also changes the accumulator, which the next
    // blend with none publishes.
    bool CanvasPreloadFillsOnlyLayer(int layer, const std::vector<bool>& validLayers) const;
    void GetNodeChannelValues(size_t nodenum, unsigned char* buf);
    void SetNodeChannelValues(size_t nodenum, const unsigned char* buf);
    xlColor GetNodeColor(size_t nodenum) const;
    const xlColor &GetNodeMaskColor(size_t nodenum) const;
    uint32_t NodeStartChannel(size_t nodenum) const;
    uint32_t GetNodeCount() const;
    uint32_t GetChanCountPerNode() const;
    MixTypes GetMixType(int layer) const;
    bool IsCanvasMix(int layer) const;
    int GetFrameTimeInMS() const {
        return frameTimeInMs;
    }

    bool IsVariableSubBuffer(int layer) const;
    void PrepareVariableSubBuffer(int EffectPeriod, int layer);

    PixelBufferClass(RenderContext* ctx);
    virtual ~PixelBufferClass();

    const std::string& GetModelName() const {
        return modelName;
    }
    const Model* GetModel() const {
        return model;
    }

    RenderBuffer& BufferForLayer(int i, int idx);
    uint32_t BufferCountForLayer(int i);
    void UnMergeBuffersForLayer(int i);
    void MergeBuffersForLayer(int i);

    int GetLayerCount() const;
    // Call before InitBuffer: the layers between layer 0 and the last (blend)
    // one then hold nodes, pixels and GPU buffers only while they have an
    // effect. Layers with per-model buffers are always built.
    // dropTempPixels: a release frees the temp pixels too, for a buffer whose
    // effects carry nothing from one frame to the next.
    void SetDeferIdleLayers(bool defer, bool dropTempPixels = false) {
        deferIdleLayers = defer && allowLayerDeferral;
        releaseTempPixels = dropTempPixels;
    }
    static inline std::atomic<bool> allowLayerDeferral{ true }; // tests turn it off to compare
    // A layer whose next effect starts within this keeps its storage through
    // the gap, unless the render memory governor reports pressure.
    static inline std::atomic<int> layerHoldMS{ 1000 };
    bool CanReleaseLayer(int layer) const;
    // A GPU pixel buffer never shrinks, so one bigger than the idle layer keeps
    // the last effect's pixels past the part an idle frame clears. A persistent,
    // frozen or suppressed effect can show them: keep such a layer once its
    // pixels are in GPU memory.
    void SetLayerKeepsGpuPixels(int layer, bool keep) { layers[layer]->keepGpuPixels = keep; }
    bool IsLayerBuilt(int layer) const { return layers[layer]->built; }
    // Held, a built layer that loses its effect stays built, for one whose next
    // effect is too close for a release to pay.
    void SetLayerHold(int layer, bool hold) { layers[layer]->hold = hold; }
    // Frees a layer's storage but leaves its settings, so the next
    // SetLayerSettings decides as if the layer had stayed built. A parked layer
    // must get that call before it is rendered or read.
    void ParkLayer(int layer);
    bool IsLayerParked(int layer) const { return !layers[layer]->built && !layers[layer]->idle; }
    // For a layer with no effect this frame. One that a transition above read
    // since the last call is kept, so it is not rebuilt on each of its frames.
    void ReleaseIdleLayer(int layer, bool evenIfRead = false);
    uint64_t GetLayerMemoryBytes(int layer) const;
    // What a released layer freed, so a clone that will build it again can be
    // priced; 0 for a built layer and for one never built.
    uint64_t GetReleasedLayerMemoryBytes(int layer) const;
    // Approximate heap bytes held by every layer buffer (including the
    // per-model buffer sets) and the output map. What the render memory
    // governor prices a row on.
    uint64_t GetApproxMemoryBytes() const;
    void InitBuffer(const Model& pbc, int layers, int timing);
    void InitStrandBuffer(const Model& pbc, int strand, int timing, int layers);
    void InitNodeBuffer(const Model& pbc, int strand, int node, int timing);
    void InitPerModelBuffers(const ModelGroup& model, int layer, int timing);
    void InitPerModelBuffersDeep(const ModelGroup& model, int layer, int timing);

    // See EffectRenderCache::ReleaseWhenIdle; covers the layer's per-model buffers too.
    void ReleaseIdleLayerResources(int layer, int keepEffectId);
    void Clear(int which);

    // Output map.  The blend backends finish with the final colour of every
    // layer-0 node in one contiguous array, which used to be copied into the
    // node objects only for GetColors to copy it straight back out.  The
    // backend instead hands the array over (DeferNodeColors returns true) and
    // GetColors writes seqData from it through a precomputed channel map, in
    // node order (so a channel two nodes share still gets the later one).  The
    // nodes are brought up to date on demand (FlushDeferredNodeColors) by any
    // accessor that reads them.  `colors` must stay valid until then, so a
    // blend that writes that array flushes first.
    bool DeferNodeColors(const xlColor* colors, size_t count);
    void FlushDeferredNodeColors() const;
    // For debug readers between the blend and GetColors (XL_EFFSUM,
    // XLDBG_NDUMP): brings the nodes up to date without ending the deferral,
    // so GetColors still takes the output-map path.
    void SyncDeferredNodeColorsForDebug() const;
    // Segments in the output map; 0 while it isn't built (for tests).
    size_t GetOutputMapSegmentCount() const {
        return outMapBuilt ? outMapSegs.size() : 0;
    }
    bool IsLayerKnownClear(int layer) const { return layer >= 0 && layer < (int)layers.size() && layers[layer]->content == LayerInfo::Content::Clear; }
    void SetLayerKnownClear(int layer, bool v) {
        if (layer >= 0 && layer < (int)layers.size()) {
            layers[layer]->content = v ? LayerInfo::Content::Clear : LayerInfo::Content::Unknown;
        }
    }
    bool IsLayerZeroLoaded(int layer) const { return layer >= 0 && layer < (int)layers.size() && layers[layer]->content == LayerInfo::Content::ZeroLoad; }
    // SetColors calls that found the layer still holding an all-zero load of
    // the same all-zero channels and left it as it was (all buffers, all
    // threads). Read by tests, like GPURenderUtils::stats.
    static inline std::atomic<uint64_t> setColorsZeroSkips{ 0 };

    void SetLayerSettings(int layer, const SettingsMap& settings, bool layerEnabled);
    // Call after SetLayerSettings, whenever the layer's effect changes.
    void SetLayerSource(int layer, LayerSource source);
    [[nodiscard]] bool HasBlockedChannels() const { return hasBlockedChannels; }
    bool IsRenderingDisabled(int layer) const;
    bool IsPersistent(int layer);
    int GetFreezeFrame(int layer);
    int GetSuppressUntil(int layer);

    void SetMixType(int layer, const std::string& MixName);
    void SetPalette(int layer, xlColorVector& newcolors, xlColorCurveVector& newcc);
    void SetLayer(int newlayer, int period, bool ResetState);
    void SetTimes(int layer, int startTime, int endTime);

    void HandleLayerBlurZoom(int EffectPeriod, int layer);
    // effectLayers: how many of the buffer's layers hold effects this frame.
    void HandleLayerTransitions(int EffectPeriod, int layer, int effectLayers);
    void CalcOutput(int EffectPeriod, const std::vector<bool>& validLayers, int saveLayer = 0, bool saveToPixels = false);
    // Returns true when the layer already held this all-zero load and was left as it was.
    // inputIsZero: the caller knows the channels are zero, so they are not checked.
    bool SetColors(int layer, const unsigned char* fdata, unsigned int numChannels, bool inputIsZero = false);
    void GetColors(unsigned char* fdata, const ChannelRestriction& restriction, unsigned int numChannels);

    // place for GPU Renderers to attach extra data/objects it needs
    void* gpuRenderData = nullptr;
    friend class MetalPixelBufferComputeData;
    friend class VulkanPixelBufferComputeData;
    friend class ISPCComputeUtilities;
};

typedef std::unique_ptr<PixelBufferClass> PixelBufferClassPtr;
