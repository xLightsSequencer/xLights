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

#include <string>
#include <map>
#include <vector>
#include <list>
#include <optional>
#include <tuple>

class BaseSerializingVisitor;

#include "ControllerConnection.h"
#include "SfxHead.h"
#include "ModelScreenLocation.h"
#include "BoxedScreenLocation.h"
#include "TwoPointScreenLocation.h"
#include "ThreePointScreenLocation.h"
#include "PolyPointScreenLocation.h"
#include "PWMOutput.h"

#include "Color.h"
#include "BaseObject.h"
#include "UtilFunctions.h"

#include "../utils/xlPoint.h"
#include "handles/Handles.h"
#include "handles/DragSession.h"
#include <memory>


class DimmingCurve;
#include <pugixml.hpp>
class IModelPreview;
class ModelScreenLocation;
class ModelManager;
class SubModel;
class OutputManager;
class ControllerCaps;
class NodeBaseClass;
class xlGraphicsProgram;
class xlVertexIndexedColorAccumulator;
class xlVertexColorAccumulator;
class xlVertexAccumulator;
class xlGraphicsContext;
typedef std::unique_ptr<NodeBaseClass> NodeBaseClassPtr;

//convert to Structs someday
using FaceStateData = std::map<std::string, std::map<std::string, std::string>>;
using FaceStateNodes = std::map<std::string, std::map<std::string, std::list<int>>>;

#define NO_CONTROLLER "No Controller"
#define USE_START_CHANNEL "Use Start Channel"

enum {
    //GRIDCHANGE_REFRESH_DISPLAY = 0x0001,
    //GRIDCHANGE_MARK_DIRTY = 0x0002,
    //GRIDCHANGE_REBUILD_PROP_GRID = 0x0004,
    //GRIDCHANGE_REBUILD_MODEL_LIST = 0x0008,
    //GRIDCHANGE_UPDATE_ALL_MODEL_LISTS = 0x0010,
    GRIDCHANGE_SUPPRESS_HOLDSIZE = 0x00020,

    //GRIDCHANGE_MARK_DIRTY_AND_REFRESH = 0x0003
};

class Model : public BaseObject
{
    friend class ModelManager;
    friend class SubModel;

public:
    // Submodels a model type offers for its own parts (a light bar's amber cells, ...): a horizontal ranges
    // submodel, one line of 1-based node ranges per buffer row, or (Stacked Strands) every line over the same row.
    // Where a preview's state for this model was last brought to: the frame time,
    // and the SequenceData::Version it was worked out from.
    struct PreviewReplay {
        uint32_t ms = 0;
        uint64_t dataVersion = 0;
    };
    struct DefaultSubModel {
        std::string name;
        std::vector<std::string> lines;
        std::string bufferStyle = "Default";
        bool operator==(const DefaultSubModel&) const = default;
    };


    enum class PIXEL_STYLE {
        PIXEL_STYLE_SQUARE,
        PIXEL_STYLE_SMOOTH,
        PIXEL_STYLE_SOLID_CIRCLE,
        PIXEL_STYLE_BLENDED_CIRCLE
    };

    static std::vector<std::string> CONTROLLER_COLORORDER;

    Model(const ModelManager& manager);
    virtual ~Model();
    static std::vector<std::string> GetLayoutGroups(const ModelManager& mm);
    // allowAt: submodel/face/state names may contain '@' since, unlike a top-level
    // model name, they are never parsed as an "@ModelName:1" start-channel reference.
    static std::string SafeModelName(const std::string& name, bool allowAt = false)
    {
        std::string n = Trim(name);
        for (char c : {',', '~', '!', ';', '<', '>', '"', '\'', '&', ':', '|', '/', '\\', '\t', '\r', '\n'}) {
            std::erase(n, c);
        }
        if (!allowAt) {
            std::erase(n, '@');
        }
        // Other characters I could remove
        // $%^*()?|][{}`.
        return n;
    }

    virtual std::string GetFullName() const { return name; }
    void Rename(std::string const& newName);
    virtual int GetNumStrings() const { return 1; }
    PIXEL_STYLE GetPixelStyle() const { return _pixelStyle; }
    void SetPixelStyle(PIXEL_STYLE style);
    static std::string GetPixelStyleDescription(PIXEL_STYLE pixelStyle);
    virtual int GetNumPhysicalStrings() const;
    ControllerCaps* GetControllerCaps() const;
    Controller* GetController() const;
    static std::string DetermineClass(const std::string& displayAs, bool isSingingFace, bool isSpiralTree, bool isSticks, const std::string& dropPattern);

    std::string GetModelStartChannel() const { return ModelStartChannel; }
    const std::string GetStartSide() const { return _startSide; }
    const std::string GetDirection() const { return _dir; }
    // parm1/2/3 removed - use model-specific named accessors instead
    int GetTransparency() const { return transparency; }
    int GetBlackTransparency() const { return blackTransparency; }
    std::string GetDescription() const { return description; }
    void SetDescription(std::string const& desc) { description = desc; }
    const std::string GetNodeNames() const { return _nodeNamesString; }
    const std::string GetStrandNames() const { return _strandNamesString; }
    void SetNodeNames(std::string const& nodes);
    void SetStrandNames(std::string const& strands);
    // One entry per name the user can set, "" where none is stored. Never shorter than what is stored.
    [[nodiscard]] std::vector<std::string> GetNodeNameList() const;
    [[nodiscard]] std::vector<std::string> GetStrandNameList() const;
    // The stored form of a name list: commas inside a name and blanks at the end are dropped
    [[nodiscard]] static std::string JoinNameList(const std::vector<std::string>& names);
    void SetCustomColor(std::string const& color) { customColor = color; }
    [[nodiscard]] xlColor GetCustomColor() const { return customColor; }
    
    // The strings are what gets saved; IsLtoR/isBotToTop are what renders and shows in the
    // property grid. Keep them in step so a model never saves a different corner than it shows.
    void SetDirection( const std::string dir ) { _dir = dir; IsLtoR = dir != "R"; }
    void SetStartSide( const std::string start_side ) { _startSide = start_side; isBotToTop = start_side == "B"; }

    virtual bool SupportsChangingStringCount() const { return false; };
    virtual bool ChangeStringCount(long count,  std::string& message) { return false; };

    std::string description;
    int _controller = 0; // this is used to pass the selected controller name between property create and property change only

    int GetPixelSize() const { return pixelSize; }
    void SetPixelSize(int size);
    void SetTransparency(int t);
    void SetBlackTransparency(int t);
    
    // Getter methods for export functionality
    [[nodiscard]] const std::string &GetPixelCount() const { return _pixelCount; }
    [[nodiscard]] const std::string &GetPixelType() const { return _pixelType; }
    [[nodiscard]] const std::string &GetPixelSpacing() const { return _pixelSpacing; }
    
    void SetPixelCount(const std::string &pc) { _pixelCount = pc; }
    void SetPixelType(const std::string &pt) { _pixelType = pt; }
    void SetPixelSpacing(const std::string &ps) { _pixelSpacing = ps; }

    std::string ExportSuperStringColors() const;
    void ApplyDimensions(const std::string& units, float width, float height, float depth);
    std::string GetRulerDim() const;

    virtual bool AllNodesAllocated() const { return true; }
    static void WriteFaceInfo(pugi::xml_node fiNode, const FaceStateData& faceInfo);
    std::string SerialiseFace() const;
    std::string SerialiseState() const;
    void ImportExtraModels(pugi::xml_node n, ModelManager& modelManager, const std::string& layoutGroup);

    void UpdateFaceInfoNodes();
    void UpdateStateInfoNodes();

    // Pure computation of node ranges from state info; exposed so UI code can
    // resolve the overlay from in-flight (not-yet-saved) state edits.
    [[nodiscard]] static FaceStateNodes ComputeStateInfoNodes(FaceStateData const& stateInfo);

     static void WriteStateInfo(pugi::xml_node fiNode, const FaceStateData& stateInfo, bool customColours = false);

    [[nodiscard]] virtual FaceStateData const& GetFaceInfo() const { return faceInfo; };
    [[nodiscard]] virtual FaceStateNodes const& GetFaceInfoNodes() const { return faceInfoNodes; };
    [[nodiscard]] virtual FaceStateData const& GetStateInfo() const { return stateInfo; };
    [[nodiscard]] virtual FaceStateNodes const& GetStateInfoNodes() const { return stateInfoNodes; };

    virtual void SetFaceInfo(FaceStateData const& info) { faceInfo = info; UpdateFaceInfoNodes(); };
    virtual void SetFaceInfoNodes(FaceStateNodes const& nodes) { faceInfoNodes = nodes; };
    virtual void SetStateInfo(FaceStateData const& info);
    virtual void SetStateInfoNodes(FaceStateNodes const& nodes) { stateInfoNodes = nodes; };

    // Add face with data structure-based method
    inline void AddFace(const std::map<std::string, std::string>& attributes) {
        // Extract the face name from attributes
        auto nameIt = attributes.find("Name");
        if (nameIt == attributes.end()) {
            return; // Invalid face data, must have a name
        }
        
        std::string faceName = nameIt->second;
        
        // Create a new face entry in faceInfo
        faceInfo[faceName] = attributes;
        
        // Update face info nodes
        UpdateFaceInfoNodes();
    }
    
    // Add state with data structure-based method
    inline void AddState(const std::map<std::string, std::string>& attributes) {
        // Extract the state name from attributes
        auto nameIt = attributes.find("Name");
        if (nameIt == attributes.end()) {
            return; // Invalid state data, must have a name
        }
        
        std::string stateName = nameIt->second;
        
        // Create a new state entry in stateInfo
        stateInfo[stateName] = attributes;
        
        // Update state info nodes
        UpdateStateInfoNodes();
    }
    
    void AddSubmodel(SubModel* sm);
    [[nodiscard]] Model* CreateDefaultModelFromSavedModelNode(Model* model, pugi::xml_node node, ModelManager& modelManager, bool& cancelled) const;

    [[nodiscard]] std::string SerialiseSubmodel() const;
    [[nodiscard]] virtual std::string CreateBufferAsSubmodel() const;
    bool importAliases = false;
    bool skipImportAliases = false;

    [[nodiscard]] std::map<std::string, std::map<std::string, std::string>> GetDimmingInfo() const;
    void SetDimmingInfo(const std::map<std::string, std::map<std::string, std::string>>& info);
    DimmingCurve *GetDimmingCurve() const { return modelDimmingCurve; }
    [[nodiscard]] virtual std::list<std::string> CheckModelSettings() override;
    [[nodiscard]] virtual const std::vector<std::string>& GetBufferStyles() const {
        return DEFAULT_BUFFER_STYLES;
    };
    virtual const std::string AdjustBufferStyle(const std::string &style) const;
    // Whether a render buffer of this style routes pixels through the DMX
    // colour handling (only the first pixel counts) rather than storing them.
    [[nodiscard]] virtual bool IsDmxBufferStyle(const std::string& style) const;
    // The buffer style the DMX effect renders into on this model, when its
    // "Default" buffer is not the raw channels; empty to use the effect's own.
    [[nodiscard]] virtual const std::string& GetDmxEffectBufferStyle() const;
    virtual void GetBufferSize(const std::string& type, const std::string& camera, const std::string& transform, int& BufferWi, int& BufferHi, int stagger) const;
    virtual void InitRenderBufferNodes(const std::string& type, const std::string& camera, const std::string& transform,
        std::vector<NodeBaseClassPtr>& Nodes, int& BufferWi, int& BufferHi, int stagger, bool deep = false) const;
    // The nodes this model adds to a model group's render buffer. A group's
    // buffer always holds pixels, so a model whose own buffer styles write raw
    // DMX channels can lay out its nodes differently here.
    virtual void InitGroupMemberNodes(const std::string& type, const std::string& camera, const std::string& transform,
        std::vector<NodeBaseClassPtr>& Nodes, int& BufferWi, int& BufferHi, int stagger) const {
        InitRenderBufferNodes(type, camera, transform, Nodes, BufferWi, BufferHi, stagger);
    }
    // Nonzero when InitGroupMemberNodes gives one buffer slot per head, this
    // many, several nodes (channels) sharing each: its nodes' bufX is the
    // slot, and the group styles that give every node its own slot, or size
    // themselves by nodes or strands, count heads instead. Such a member's own
    // Per Model buffer is a pixel buffer, not a DMX one.
    [[nodiscard]] virtual int GetGroupHeadCount() const { return 0; }
    // The SFX effect's view of the model (see SfxHead.h): how many heads it has, what each can do and its limits,
    // and one head's command as channel values. A model with no heads is left alone by the effect.
    [[nodiscard]] virtual int GetSfxHeadCount() const { return 0; }
    [[nodiscard]] virtual SfxHeadInfo GetSfxHeadInfo(int head) const { return {}; }
    virtual void WriteSfxHead(int head, const SfxHeadCommand& cmd, const SfxChannelSetter& set) const {}
    // The level at which the head's output lands `metres` away, and how long it is in the air then; -1 when it
    // cannot land there (aimed straight up, or too far).
    [[nodiscard]] virtual float GetSfxLevelForReach(int head, float metres, int& flightMs) const { return -1.0f; }
    // Places the nodes from firstNode on in a render buffer of the given
    // style; InitRenderBufferNodes is a copy of the model's nodes followed by
    // this.
    void LayoutRenderBufferNodes(const std::string& type, const std::string& camera, const std::string& transform,
        std::vector<NodeBaseClassPtr>& newNodes, int firstNode, int& bufferWi, int& bufferHt, int stagger) const;
    [[nodiscard]] const ModelManager& GetModelManager() const {
        return modelManager;
    }
    // GetXlightsModel moved to LayoutPanel.cpp (UI-layer only)
    bool FourChannelNodes() const;
    bool FiveChannelNodes() const;
    std::list<std::string> GetShadowedBy() const;

    void SetStartChannel(std::string const& startChannel);
    // The model start channel edit: String1 takes the new value too, and for models that used to pack
    // their strings, String2..N that followed the previous string move with it
    void SetStartChannelAndString1(std::string const& startChannel);
    // For a model marked as saved before 2026.23.2 (SetSavedBeforeIndivStringsPlaced) whose type used to pack its
    // strings: rewrites the string start channels to where that version placed the strings, so loading or importing
    // doesn't move them, and clears the mark. Needs the start channels worked out.
    bool MigratePackedIndivStrings();
    // Whether a model with this SourceVersion was saved by a version that packed those strings
    [[nodiscard]] static bool SavedBeforeIndivStringsPlaced(const std::string& sourceVersion);
    // Set on a model read from a layout saved by such a version. Whatever created the model (load, base show
    // folder, paste), the next ModelManager::RecalcStartChannels rewrites its string start channels once every
    // model's channels are worked out. Until then its strings are packed as that version packed them, so the
    // models and strings that refer to it are worked out as they were too.
    void SetSavedBeforeIndivStringsPlaced() { _savedBeforeIndivStringsPlaced = UsedToPackIndivStrings(); }
    [[nodiscard]] bool IsSavedBeforeIndivStringsPlaced() const { return _savedBeforeIndivStringsPlaced; }
    void ReloadModel() override
    {
        GetModelScreenLocation().Reload();
        Setup();
    }

    static const std::vector<std::string> DEFAULT_BUFFER_STYLES;
    // Not a style a user picks: the SFX effect's buffer, one pixel per
    // channel, a group's members one after another.
    static const std::string SFX_CHANNELS_BUFFER_STYLE;

    int GetDefaultBufferWi() const { return BufferWi; }
    int GetDefaultBufferHt() const { return BufferHt; }
    virtual bool IsDMXModel() const { return false; }

    void GetSerialProtocolSpeeds(const std::string& protocol, std::vector<std::string>& cp, int& idx) const;
    void GetControllerProtocols(std::vector<std::string>& cp, int& idx);
    virtual std::string GetDimension() const override;
    virtual bool IsNodeFirst(int n) const
    {
        return n == 0;
    }
    virtual const ModelScreenLocation& GetModelScreenLocation() const = 0;
    virtual ModelScreenLocation& GetModelScreenLocation() = 0;

    [[nodiscard]] bool HasIndividualStartChannels() const { return _hasIndivChans; }
    void SetHasIndividualStartChannels(bool indiv) { _hasIndivChans = indiv; }
    [[nodiscard]] std::string GetIndividualStartChannel(size_t s) const;
    void SetIndivStartChannelCount(int count) { _indivStartChannels.resize(count); }
    void SetIndividualStartChannel(int index, const std::string& channel) { _indivStartChannels[index] = channel; }
    void SetIndivStartNodesCount(int count) { _indivStartNodes.resize(count); }
    std::vector<int> GetNodeSizes() const { return _indivStartNodes;}
    void SetNodeSize(int idx, int val) { _indivStartNodes[idx] = val; }

    [[nodiscard]] bool HasIndivStartNodes() const { return _hasIndivNodes; }
    void SetHasIndivStartNodes(bool indiv) { _hasIndivNodes = indiv; }
    [[nodiscard]] int GetIndivStartNode(size_t s) const { return _indivStartNodes[s]; }
    [[nodiscard]] int GetIndivStartNodesCount() const { return _indivStartNodes.size(); }
    void AddIndivStartNode(int node) { _indivStartNodes.push_back(node); }
    void SetIndivStartNode(int index, int node) { _indivStartNodes[index] = node; }
    virtual const std::string StartNodeAttrName(int idx) const { return ""; }

    bool IsNodeInBufferRange(size_t nodeNum, int x1, int y1, int x2, int y2);

    static void ApplyTransparency(xlColor& color, int transparency, int blackTransparency);
    
    
    virtual bool SupportsModelScreenLocation() const { return true; }

    std::string ComputeStringStartChannel(int x);
    // Whether String1..N (with Indiv Start Chans) start relative to that model (>, < or @)
    [[nodiscard]] bool IndivStartChannelsName(const std::string& modelName) const;
    // Where string x starts when it follows the previous string, whatever its own entry says
    std::string StartChannelAfterPreviousString(int x);
    // The start channel this many channels after `from`, written in `from`'s form (absolute, #universe, >model, @model, !controller)
    std::string OffsetStartChannel(const std::string& from, int32_t channels);
    // The start node string x gets when none is set: shown in the property grid, filled in, and placed with
    virtual int ComputeStringStartNode(int x) const;
    // Refills String2..N, each following the previous string; for turning the option on
    void ResetIndividualStartChannels();
    // Whether each string's start channel is where the fill puts it: empty, or right after the previous
    // string. Take it before an edit that changes the strings (count, start nodes, points)...
    [[nodiscard]] std::vector<bool> GetStringsFollowingPrevious();
    // ...and after it refill those, and any new or empty ones, each after the previous string. Start
    // channels set by hand stay as they are.
    void RefillStringsFollowingPrevious(const std::vector<bool>& following);

    // Strings cut from one run of nodes at their one-based start nodes (Custom, MultiPoint).
    // A node belongs to the string with the highest start node at or below it (the later
    // string on a tie), and the string with the lowest start node also takes the nodes below it.
    [[nodiscard]] static int StringOwningNode(const std::vector<int>& startNodes, int node);
    [[nodiscard]] static int StringFirstNode(const std::vector<int>& startNodes, int str);
    [[nodiscard]] static int StringNodeCount(const std::vector<int>& startNodes, int str, int lastNode);

protected:
    void ApplyTransform(const std::string& transform,
        std::vector<NodeBaseClassPtr>& Nodes,
        int& bufferWi, int& bufferHi, int startNode = 0) const;
    void AdjustForTransform(const std::string& transform,
        int& bufferWi, int& bufferHi) const;
    void DumpBuffer(std::vector<NodeBaseClassPtr>& newNodes, int bufferWi, int bufferHi) const;

    // size of the default buffer
    int BufferHt = 0;
    int BufferWi = 0;
    int BufferDp = 0;
    std::vector<NodeBaseClassPtr> Nodes;
    const ModelManager& modelManager;

    int FindNodeAtXY(int bufx, int bufy);
    virtual void InitModel() {}
    virtual int CalcChannelsPerString();
    // Nodes placed in string x when that isn't NodesPerString() (strings cut at start nodes, Icicles under
    // Smart Remote Ts); -1 when every string has NodesPerString() nodes
    [[nodiscard]] virtual int PlacedStringLength(int x) const { return -1; }
    // Before 2026.23.2 this type ignored String2..N with Indiv Start Chans on and packed every string
    // from one channel, so nobody kept String2..N up to date when the model moved
    [[nodiscard]] virtual bool UsedToPackIndivStrings() const { return false; }
    // For those types: the zero-based channel where the packing put each string's lowest channel (-1 for a
    // string with no nodes), and the string whose start channel it packed from
    virtual bool GetPackedStringStarts(std::vector<int32_t>& starts, int& fromString) const { return false; }
    // Whether string x's own start channel resolved when the start channels were last worked out
    [[nodiscard]] bool StringStartResolved(int x) const { return x < 0 || x >= (int)_stringStartResolved.size() || _stringStartResolved[x]; }
    virtual void SetStringStartChannels(int NumberOfStrings, int StartChannel, int ChannelsPerString);
    void RecalcStartChannels();

    void SetBufferSize(int NewHt, int NewWi);
    void SetNodeCount(size_t NumStrings, size_t NodesPerString, const std::string& rgbOrder);
    void CopyBufCoord2ScreenCoord();

    bool FindCustomModelScale(int scale) const;

    void ImportSuperStringColours(pugi::xml_node root);

    void SetLineCoord();
    std::string GetNextName();

    PIXEL_STYLE _pixelStyle = PIXEL_STYLE::PIXEL_STYLE_SMOOTH;
    int pixelSize = 2;
    int transparency = 0;
    int blackTransparency = 0;
    xlColor _modelTagColour = xlBLACK;
    bool _modelTagColourValid = false;
    std::string _modelTagColourString = xlEMPTY_STRING;
    uint8_t _lowDefFactor = 100;
    std::string _startSide = "B";
    std::string _dir = "L";
    std::string _controllerName = "";

    int StrobeRate = 0; // 0 = no strobing

    std::vector<std::string> strandNames;
    std::vector<std::string> nodeNames;
    std::string _nodeNamesString;
    std::string _strandNamesString;
    // How many positions nodeNames can usefully have
    [[nodiscard]] virtual size_t GetNodeNameSlots() const { return GetNodeCount(); }
    // Built nodes hold a copy of their name
    virtual void ApplyNodeNames();
    // parm1/2/3 removed - each model subclass now has its own named member variables
    bool IsLtoR = true;     // true = left to right, false = right to left
    std::vector<int32_t> stringStartChan;
    bool isBotToTop = true;
    std::string StringType = "RGB Nodes"; // RGB Nodes, 3 Channel RGB, Single Color Red, Single Color Green, Single Color Blue, Single Color White
    int rgbwHandlingType = 0;
    std::vector<xlColor> superStringColours;
    xlColor customColor;

    bool _hasIndivChans = false;
    bool _hasIndivNodes = false;
    bool _savedBeforeIndivStringsPlaced = false;
    std::vector<std::string> _indivStartChannels;
    std::vector<bool> _stringStartResolved;
    std::vector<int> _indivStartNodes;

    mutable std::list<std::string> aliases;

    std::map<std::string, std::map<std::string, std::string>> dimmingInfo;
    DimmingCurve* modelDimmingCurve = nullptr;
    
    std::vector<Model*> subModels;
    std::map<std::string, Model*> sortedSubModels;
    // Runs in Setup before the submodels are set up again.
    virtual void PrepareSubModels();
    // The default submodels as of the last Setup. A default submodel nobody has edited follows the model when its
    // parts move; one that appears after the first Setup is added. Nothing changes on the first Setup (loading).
    std::vector<DefaultSubModel> _defaultSubModels;
    bool _defaultSubModelsKnown = false;
    std::string _modelChain = "";
    std::string _motionParent;
    std::string _motionParentPart;
    std::map<std::string, PreviewReplay> _previewReplays;
    [[nodiscard]] uint32_t ApplyLowDefinition(uint32_t val) const;

    // Called next to PrepareToDraw by each DisplayModelOnWindow so the model's
    // placement follows its motion parent while a sequence plays.
    void PreparePreviewMotion(bool is_3d, bool allowSelected, const IModelPreview* preview);
    [[nodiscard]] bool GetMotionTransform(bool is_3d, const std::string& preview, glm::mat4& motion, int depth) const;

    FaceStateData faceInfo;
    FaceStateNodes faceInfoNodes;
    FaceStateData stateInfo;
    FaceStateNodes stateInfoNodes;

public:
    [[nodiscard]] std::string GetControllerConnectionString() const;
    [[nodiscard]] std::string GetControllerConnectionRangeString() const;
    [[nodiscard]] std::string GetControllerConnectionPortRangeString() const;
    [[nodiscard]] std::string GetControllerConnectionAttributeString() const;
    void ReplaceIPInStartChannels(const std::string& oldIP, const std::string& newIP);
    std::string DecodeSmartRemote(int sr) const;

    void SetTagColour(const xlColor& colour);
    void SetTagColourAsString(std::string const& colour);
    [[nodiscard]] xlColor GetTagColour();
    [[nodiscard]] std::string GetTagColourAsString() const; // used by XmlSerializer
    [[nodiscard]] int32_t GetStringStartChan(int x) const;

    [[nodiscard]] int GetNumSuperStringColours() const { return superStringColours.size(); }
    [[nodiscard]] std::string GetSuperStringColour(int index) const { return superStringColours[index]; }
    void SetSuperStringColours(int count);
    void SetSuperStringColour(int index, xlColor c);
    void AddSuperStringColour(xlColor c);
    // Rebuilds the nodes and submodels after an edit, for a caller that doesn't wait for a start channel pass.
    void Reinitialize();
    void SetShadowModelFor(const std::string& shadowFor, bool applyLink = true);
    [[nodiscard]] bool IsShadowModel() const;
    [[nodiscard]] std::string GetShadowModelFor() const;
    [[nodiscard]] std::string GetRGBWHandling() const;
    void SetRGBWHandling(std::string const& handling);
    void SetLowDefFactor(int factor) { _lowDefFactor = factor; }
    [[nodiscard]] int GetLowDefFactor() const { return _lowDefFactor; }
    [[nodiscard]] int GetRGBWHandlingType() const { return rgbwHandlingType; }
    [[nodiscard]] const std::vector<xlColor>& GetSuperStringColours() const { return superStringColours; }
    void InitSuperStringColours() { if (superStringColours.empty()) superStringColours.push_back(xlRED); }
    [[nodiscard]] size_t IndivStartChannelCount() const { return _indivStartChannels.size(); }
    void AddIndivStartChannel(const std::string& ch) { _indivStartChannels.push_back(ch); }
    void PopIndivStartChannel() { _indivStartChannels.pop_back(); }
    void ClearIndivStartChannels() { _indivStartChannels.clear(); }
    void ResizeIndivStartChannels(int count) { _indivStartChannels.resize(count); }
    void SetModelTagColour(const xlColor& c) { _modelTagColour = c; _modelTagColourValid = true; _modelTagColourString = std::string(c); }

    bool IsAlias(const std::string& alias, bool oldnameOnly = false) const;
    bool AddAlias(const std::string& alias);
    void DeleteAlias(const std::string& alias);
    bool DeleteAllAliases();
    const std::list<std::string> &GetAliases() const;
    void SetAliases(const std::list<std::string>& aliases);

    void SetModelChain(const std::string& modelChain);

    // Motion parent: in the preview this model follows a moving part (a servo
    // image or mesh, a skull's head or jaw) of another model. Layout shows the
    // part's rest pose, so the model is laid out where it sits at rest.
    void SetMotionParent(const std::string& model, const std::string& part);
    [[nodiscard]] const std::string& GetMotionParent() const { return _motionParent; }
    [[nodiscard]] const std::string& GetMotionParentPart() const { return _motionParentPart; }
    // How far back (ms) this model's look in a preview depends on earlier
    // frames: parts that take time to move, particles still in the air. 0
    // when each frame stands alone.
    [[nodiscard]] virtual int64_t GetPreviewMemoryMs() const { return 0; }
    // Moves `preview`'s state for this model on to its current frame time
    // from the current channel values, without drawing; for a preview that
    // shows frames far apart and steps through the ones in between.
    virtual void AdvancePreviewState(IModelPreview* preview) {}
    // What ReplayPreviewFrames last brought the named preview's state to. Kept
    // with the state, so previews that share a name (and so the state) share
    // it, and a rebuilt model starts over.
    [[nodiscard]] std::optional<PreviewReplay> GetPreviewReplay(const std::string& preview) const {
        const auto it = _previewReplays.find(preview);
        return it != _previewReplays.end() ? std::optional<PreviewReplay>(it->second) : std::nullopt;
    }
    void SetPreviewReplay(const std::string& preview, const PreviewReplay& replay) { _previewReplays[preview] = replay; }
    // Names of the moving parts other models can follow.
    [[nodiscard]] virtual std::vector<std::string> GetMotionParts() const { return {}; }
    // World points the 3D preview draws beyond the model's lights (a
    // fixture's body, the reach of its beams), so a picture framed on the
    // layout keeps them in. Placed as of the last PrepareToDraw.
    virtual void GetPreviewExtent(std::vector<glm::vec3>& points) const { GetArtworkExtent(points); }
    // The part of that which is flat artwork (a label's text, a picture), drawn
    // in the 2D view as well as in 3D.
    virtual void GetArtworkExtent(std::vector<glm::vec3>& points) const {}
    // Whether files the preview draws are still downloading: a later draw will
    // show more, and GetPreviewExtent may then reach further.
    [[nodiscard]] virtual bool IsWaitingForFiles() const { return false; }
    // Whether DisplayModelOnWindow draws anything in a preview of the whole
    // layout; some types are drawn there even when inactive.
    [[nodiscard]] virtual bool IsDrawnInLayoutPreview() const { return IsActive(); }
    // The world-space box around what the 3D preview draws for the model where
    // the layout puts it, GetPreviewExtent included. False if it isn't finite.
    [[nodiscard]] bool GetWorldBounds(glm::vec3& worldMin, glm::vec3& worldMax) const;
    // World-space transform taking the part from its rest pose to where it
    // is in the preview named `preview` (moving parts with a travel time are
    // somewhere different in each preview); "" for no particular preview.
    [[nodiscard]] virtual bool GetPartMotion(const std::string& part, bool is_3d, const std::string& preview, glm::mat4& motion) const { return false; }
    [[nodiscard]] bool GetPartMotion(const std::string& part, bool is_3d, glm::mat4& motion) const { return GetPartMotion(part, is_3d, std::string(), motion); }
    // Combined world-space transform from the whole motion parent chain.
    [[nodiscard]] bool GetMotionTransform(bool is_3d, const std::string& preview, glm::mat4& motion) const { return GetMotionTransform(is_3d, preview, motion, 0); }
    [[nodiscard]] bool GetMotionTransform(bool is_3d, glm::mat4& motion) const { return GetMotionTransform(is_3d, std::string(), motion, 0); }
    [[nodiscard]] std::string GetModelChain() const;
    [[nodiscard]] const std::vector<Model*>& GetSubModels() const {
        return subModels;
    }
    [[nodiscard]] Model* GetSubModel(const std::string& name) const;
    // Renames one submodel (false when there is none named `from` or `to` is taken).
    bool RenameSubModel(const std::string& from, const std::string& to);
    [[nodiscard]] std::string GenerateUniqueSubmodelName(const std::string suggested) const;
    [[nodiscard]] int GetNumSubModels() const {
        return subModels.size();
    }
    [[nodiscard]] Model* GetSubModel(int i) const {
        return i < (int)subModels.size() ? subModels[i] : nullptr;
    }
    void RemoveSubModel(const std::string& name);
    void RemoveAllSubModels();
    void DeleteAllSubModels();

    // The submodels a model type offers for its own parts (see DefaultSubModel).
    [[nodiscard]] virtual std::vector<DefaultSubModel> GetDefaultSubModels() const { return {}; }
    // Adds each default submodel whose name no submodel has yet; returns how many it added.
    int AddDefaultSubModels();
    // Brings the default submodels up to date after the model changed from having the ones in `before`: adds the
    // new ones and moves those nobody edited. Returns the names of the submodels it added or moved.
    std::vector<std::string> FollowDefaultSubModels(const std::vector<DefaultSubModel>& before);
    // The node a submodel of this model holds for node `idx`.
    [[nodiscard]] virtual NodeBaseClass* CreateSubModelNode(size_t idx) const;
    void ClearRenderCaches();
    [[nodiscard]] std::list<int> ParseFaceNodes(std::string channels);

    virtual std::vector<PWMOutput> GetPWMOutputs() const;

    std::vector<std::string> GetSmartRemoteValues(int smartRemoteCount) const;

    [[nodiscard]] virtual unsigned long GetChangeCount() const {
        return changeCount;
    }

    std::string rgbOrder;
    bool SingleNode = false;     // true for dumb strings and single channel strings
    bool SingleChannel = false;  // true for traditional single-color strings

    std::string ModelStartChannel{ "" };
    bool CouldComputeStartChannel = false;
    bool Overlapping = false;
    bool NotOnController = false;
    // Set while a model is picked up in the controller visualiser, so the layout
    // preview can show which prop the tile refers to.
    bool HighlightedInVisualiser = false;
    std::string _pixelCount{ "" };
    std::string _pixelType{ "" };
    std::string _pixelSpacing{ "" };
    std::string _shadowModelFor{ "" };

    void UpdateChannels();
    // UpdateChannels for a pass over every model, most of which it leaves as they were. Those keep their nodes
    // and their change count, so the groups containing them aren't rebuilt.
    void RecalcChannels();
    // Anything InitModel reads that is neither saved with the model nor in HashRebuildInputs. A model type that
    // has some must add it here, or RecalcChannels may keep nodes that are out of date.
    [[nodiscard]] virtual uint64_t HashUnsavedInputs() const { return 0; }
    static uint64_t HashMix(uint64_t h, uint64_t v) {
        h = (h ^ v) * 0x9E3779B97F4A7C15ULL;
        return h ^ (h >> 32);
    }
    // The groups have just taken their copies of this model, new or not: a RecalcChannels that finds it as it is
    // now leaves them alone.
    void NoteGroupsHaveCopied();
    // Whether a group gets the same nodes in the same place from this model (or submodel; a model's submodels are
    // compared by themselves) as from `other`. That leaves out what HashForGroups leaves out, which only matters to
    // a group that holds copies of the nodes: wholeNodes says whether they are the same in every way.
    [[nodiscard]] bool LooksToGroupsLike(const Model& other, bool& wholeNodes) const;
    void Setup() override;
    // Take on another model's size, position and rotation. Used when a
    // replacement model has to keep the geometry of the model it replaces.
    // Callers still own Setup() / IncrementChangeCount().
    void CopyGeometryFrom(const Model& other);
    virtual bool ModelRenamed(const std::string& oldName, const std::string& newName);
    // Submodels of some model were renamed, all at once: "Model/old" -> "Model/new", or "" for a removed one whose name
    // is another one's now (see ModelEditors::SubModelNameChanges). Returns whether this model named one of them.
    virtual bool SubModelsRenamed(const std::map<std::string, std::string>& names);
    // A group makes its nodes when this is called, so ask before using Nodes.
    [[nodiscard]] virtual uint32_t GetNodeCount() const;
    // The same count for a caller that only wants the number: a group does not
    // make its nodes for it.
    [[nodiscard]] virtual uint32_t GetBuiltNodeCount() const { return GetNodeCount(); }
    // False for a group that has not made its nodes: nothing is using them.
    [[nodiscard]] virtual bool HasNodes() const { return true; }
    [[nodiscard]] NodeBaseClass* GetNode(uint32_t node) const;
    [[nodiscard]] uint32_t GetChanCount() const;
    [[nodiscard]] uint32_t GetActChanCount() const;
    [[nodiscard]] int GetChanCountPerNode() const;
    [[nodiscard]] uint32_t GetCoordCount(size_t nodenum) const;
    [[nodiscard]] int GetNodeStringNumber(size_t nodenum) const;
    [[nodiscard]] virtual int GetNodePhysicalStringIndex(size_t nodenum) const { return GetNodeStringNumber(nodenum); }
    void SetPosition(double posx, double posy);
    [[nodiscard]] std::string GetChannelInStartChannelFormat(OutputManager* outputManager, uint32_t channel);
    [[nodiscard]] std::string GetLastChannelInStartChannelFormat(OutputManager* outputManager);
    [[nodiscard]] std::string GetFirstChannelInStartChannelFormat(OutputManager* outputManager);
    [[nodiscard]] std::string GetStartChannelInDisplayFormat(OutputManager* outputManager);
    [[nodiscard]] bool IsValidStartChannelString() const;
    virtual uint32_t GetFirstChannel() const;
    virtual uint32_t GetLastChannel() const;
    // Channels the render writes with a fixed value into every frame it
    // renders, after the effects (0-based absolute channel, value).
    virtual void GetHeldChannels(std::vector<std::pair<uint32_t, uint8_t>>& out) const {}
    // Channels only the DMX and SFX effects may raise (0-based absolute): the
    // fire and arm channels of a machine pixel effects aren't allowed to fire.
    virtual void GetPixelBlockedChannels(std::vector<uint32_t>& out) const {}
    uint32_t GetNumChannels() const;
    [[nodiscard]] virtual uint32_t GetNodeNumber(size_t nodenum) const;
    uint32_t GetNodeNumber(int bufY, int bufX) const;
    int GetNumberFromChannelString(const std::string& sc) const;
    int GetNumberFromChannelString(const std::string& sc, bool& valid, std::string& dependsonmodel) const;

    virtual void DisplayModelOnWindow(IModelPreview* preview, xlGraphicsContext *ctx,
                                      xlGraphicsProgram *solidProgram, xlGraphicsProgram *transparentProgram, bool is_3d = false,
                                      const xlColor* color = nullptr, bool allowSelected = false, bool wiring = false,
                                      bool highlightFirst = false, int highlightpixel = 0,
                                      float *boundingBox = nullptr);
    virtual void DisplayEffectOnWindow(IModelPreview* preview, double pointSize);



    virtual int NodeRenderOrder() { return 0; }
    virtual bool UsesBufCoordsForModelPreview() const { return false; }
    float GetPreviewDimScale(IModelPreview* preview, int& w, int& h);
    void GetScreenLocation(float& sx, float& sy, const NodeBaseClass::CoordStruct& it2, int w, int h, float scale);
    bool GetScreenLocations(IModelPreview* preview, std::map<int, std::pair<float, float>>& coords);
    // One entry per node (index = node - 1): its first coordinate in the space GetNodeNear tests against.
    // Nodes without coordinates get NO_PREVIEW_POSITION.
    static constexpr float NO_PREVIEW_POSITION = -1e9f;
    void GetNodePreviewPositions(IModelPreview* preview, std::vector<std::pair<float, float>>& pts);
    std::string GetNodeNear(IModelPreview* preview, xlPoint pt, bool flip);
    // The 1-based node drawn nearest to a world position of the 2D layout, 0 when none is within maxDist.
    // `dist` gets its distance. GetNodeNear is for a preview that shows just this model, fitted to the window.
    int GetNodeNearWorldPoint(float worldX, float worldY, float maxDist, float& dist);
    std::vector<int> GetNodesInBoundingBox(IModelPreview* preview, xlPoint start, xlPoint end);
    std::vector<int> GetNodesNearPath(IModelPreview* preview, const std::vector<xlPoint>& path);
    bool IsMultiCoordsPerNode() const;

    virtual bool CleanupFileLocations(RenderContext* ctx) override;
    void AddASAPWork(uint32_t work, const std::string& from) override;
    std::list<std::string> GetFaceFiles(const std::list<std::string>& facesUsed, bool all = false, bool includeFaceName = false) const;

    std::optional<handles::Id> GetSelectedHandleId();
    int GetNumHandles();
    int GetSelectedSegment();
    bool SupportsCurves();
    bool HasCurve(int segment);
    void SetCurve(int segment, bool create);
    void AddHandle(IModelPreview* preview, int mouseX, int mouseY);
    virtual void InsertHandle(int after_handle, float zoom, int scale);
    virtual void DeleteHandle(int handle);

    bool HasState(std::string const& state) const;

    bool HitTest(IModelPreview* preview, glm::vec3& ray_origin, glm::vec3& ray_direction);
    const std::string& GetStringType() const { return StringType; }
    // Setup and the node-type helpers index up to StringType[3].
    void SetStringType(std::string const& st) { StringType = st.size() < 3 ? std::string("RGB Nodes") : st; }

    virtual int NodesPerString() const;
    virtual int NodesPerString(int string) const;
    virtual int MapPhysicalStringToLogicalString(int string) const;
    virtual int GetLightsPerNode() const { return 1; }
    virtual int GetStrandsPerString() const { return 1; }
    CursorType InitializeLocation(int& handle, int x, int y, IModelPreview* preview);

    int32_t NodeStartChannel(size_t nodenum) const;
    int32_t NodeEndChannel(size_t nodenum) const;
    const std::string& NodeType(size_t nodenum) const;
    virtual int MapToNodeIndex(int strand, int node) const;

    void GetNodeChannelValues(size_t nodenum, unsigned char* buf);
    void SetNodeChannelValues(size_t nodenum, const unsigned char* buf);
    // Every node's colour from a frame of numChannels channels. A node whose channels
    // aren't all in the frame is black, as the frames past the end of a sequence are.
    void SetNodeColorsFromFrame(const unsigned char* frame, size_t numChannels);
    xlColor GetNodeColor(size_t nodenum) const;
    virtual const xlColor &GetNodeMaskColor(size_t nodenum) const;
    void SetNodeColor(size_t nodenum, const xlColor& c);
    char GetChannelColorLetter(uint8_t chidx);
    std::string GetRGBOrder() const { return rgbOrder; }
    static char EncodeColour(const xlColor& c);
    char GetAbsoluteChannelColorLetter(int32_t absoluteChannel); // absolute channel may or may not be in this model ... in which case a ' ' is returned
    std::string GetControllerPortSortString() const;

    virtual std::string ChannelLayoutHtml(OutputManager* outputManager, bool darkMode = false);
    virtual void ExportAsCustomXModel(BaseSerializingVisitor& visitor) const;
    virtual std::string GetStartLocation() const;
    bool IsCustom();
    virtual bool SupportsExportAsCustom() const = 0;
    virtual bool SupportsExportAsCustom3D() const
    {
        return false;
    }
    virtual void ExportAsCustomXModel3D(BaseSerializingVisitor& visitor) const
    {}
    virtual bool SupportsWiringView() const = 0;
    virtual bool SupportsSwapStartEnd() const { return false; }
    virtual void SwapStartEnd() {}
    size_t GetChannelCoords(std::vector<std::string>& choices);
    static bool ParseFaceElement(const std::string& str, std::vector<xlPoint>& first_xy);
    static bool ParseStateElement(const std::string& str, std::vector<xlPoint>& first_xy);
    virtual bool SupportsLowDefinitionRender() const
    {
        return false;
    }
    std::string GetNodeXY(const std::string& nodenumstr);
    std::string GetNodeXY(int nodeinx);

    void GetNodeCoords(int nodeidx, std::vector<xlPoint>& pts);
    void GetNode3DScreenCoords(int nodeidx, std::vector<std::tuple<float, float, float>>& pts);

    bool GetIsLtoR() const { return IsLtoR; }
    bool GetIsBtoT() const { return isBotToTop; }
    void SetIsBtoT(bool val) { isBotToTop = val; }
    void SetIsLtoR(bool val) { IsLtoR = val; }
    bool IsSingleNode() const { return SingleNode; }
    virtual int GetStrandLength(int strand) const;

    float _savedWidth{ 0.0F };
    float _savedHeight{ 0.0F };
    float _savedDepth{ 0.0F };
    void SaveDisplayDimensions();
    void RestoreDisplayDimensions();

    void ClearIndividualStartChannels();

    void GetMinScreenXY(float& minx, float& miny) const;
    virtual int GetNumStrands() const {
            return 1;
    }
    std::string GetStrandName(size_t x, bool def = false) const
    {
        if (x < strandNames.size()) {
            return strandNames[x];
        }
        if (def) {
            return std::string("Strand ") + std::to_string(x + 1);
        }
        return "";
    }

    virtual int GetMappedStrand(int strand) const
    {
        return strand;
    }

    virtual std::string GetNodeName(size_t x, bool def = false) const
    {
        if (x < nodeNames.size()) {
            return nodeNames[x];
        }
        if (def) {
            return std::string("Node ") + std::to_string(x + 1);
        }
        return "";
    }

    // Past the end of a strand MapToNodeIndex runs on into the next one
    [[nodiscard]] std::string GetStrandNodeName(int strand, int node, bool def = false) const
    {
        const bool exists = strand < GetNumStrands() && node < GetStrandLength(strand);
        std::string name = exists ? GetNodeName(MapToNodeIndex(strand, node)) : "";
        if (name.empty() && def) {
            return std::string("Node ") + std::to_string(node + 1);
        }
        return name;
    }

    static std::string StartChanAttrName(int idx)
    {
        return std::string("String") + std::to_string(idx + 1); // a space between "String" and "%i" breaks the start channels listed in Indiv Start Chans
    }

    // returns true for models that only have 1 string (e.g., WindowFrame, Cube)
    static bool HasOneString(const DisplayAsType DispAs)
    {
        return (DispAs == DisplayAsType::WindowFrame || DispAs == DisplayAsType::Cube);
    }
    // true for dumb strings and traditional strings
    bool HasSingleNode(const std::string& StrType) const
    {
        if (StrType == "Node Single Color") return false;
        if (StrType == "Superstring") return true;
        static std::string Nodes(" Nodes");
        if (Nodes.size() > StrType.size()) return false;
        return StrType.find(Nodes) == std::string::npos;
    }
    // true for traditional strings
    /*static */bool HasSingleChannel(const std::string& StrType) const
    {
        return GetNodeChannelCount(StrType) == 1 && StrType != "Node Single Color";
    }
    /*static */size_t GetNodeChannelCount(const std::string& nodeType) const;

    // Methods to support layer sizes
    int layerSizeMenu{ -1 }; // when a layer size is right clicked on this holds the layer that was clicked on
    virtual bool ModelSupportsLayerSizes() const { return false; }
    std::vector<int> GetLayerSizes() const { return layerSizes; }
    void SetLayerSizeCount(int count)
    {
        size_t oldCount = layerSizes.size();
        layerSizes.resize(count);
        // If it has grown initialise everything to 1
        for (size_t i = oldCount; i < layerSizes.size(); i++) {
            layerSizes[i] = 1;
        }
    }
    size_t GetLayerSizesTotalNodes() const
    {
        size_t count = 0;
        for (const auto it : layerSizes) {
            count += it;
        }
        return count;
    }
    void DeleteLayerSize(size_t layer)
    {
        if (GetLayerSizeCount() <= layer) return;
        auto layers = layerSizes;
        layerSizes.resize(0);
        for (size_t i = 0; i < layer; i++) {
            layerSizes.push_back(layers[i]);
        }
        for (size_t i = layer + 1; i < layers.size(); i++) {
            layerSizes.push_back(layers[i]);
        }
    }
    void InsertLayerSizeBefore(size_t layer)
    {
        auto layers = layerSizes;
        layerSizes.resize(0);
        for (size_t i = 0; i < layer; i++) {
            layerSizes.push_back(layers[i]);
        }
        layerSizes.push_back(1);
        for (size_t i = layer; i < layers.size(); i++) {
            layerSizes.push_back(layers[i]);
        }
    }
    size_t GetLayerSizeCount() const { return layerSizes.size(); }
    void SetLayerSize(size_t layer, int size)
    {
        if (GetLayerSizeCount() > layer && size != 0) {
            layerSizes[layer] = size;
        }
    }
    int GetLayerSize(size_t layer) const
    {
        if (GetLayerSizeCount() > layer) {
            return layerSizes[layer];
        }
        return 0;
    }
    std::string SerialiseLayerSizes() const
    {
        std::string res;
        for (const auto it : layerSizes) {
            if (res != "") res += ",";
            res += std::to_string(it);
        }
        return res;
    }
    virtual bool ContainsChannel(uint32_t startChannel, uint32_t endChannel) const;
    bool ContainsChannel(int strand, uint32_t startChannel, uint32_t endChannel) const;
    bool ContainsChannel(const std::string& submodelName, uint32_t startChannel, uint32_t endChannel) const;

    virtual void OnLayerSizesChange(bool countChanged) {}
    static const long ID_LAYERSIZE_DELETE;
    static const long ID_LAYERSIZE_INSERT;

    // reverse is used for conversion scenarios where the old format was reversed
    void DeserializeLayerSizes(std::string const& ls, bool reverse)
    {
        layerSizes.resize(0);
        auto lss = Split(ls, ',');
        if (reverse) {
            for (auto it = lss.rbegin(); it != lss.rend(); ++it) {
                int l = (int)std::strtol(it->c_str(), nullptr, 10);
                if (l > 0) layerSizes.push_back(l);
            }
        }
        else {
            for (const auto& it : lss) {
                int l = (int)std::strtol(it.c_str(), nullptr, 10);
                if (l > 0) layerSizes.push_back(l);
            }
        }
    }

    uint32_t GetChannelForNode(int strandIndex, int node) const;
    
    [[nodiscard]] std::string GetAttributesAsJSON() const;

    // Controller Connection Functions
    friend class ControllerConnection;

    void SetControllerProperty(enum ControllerConnection::CTRL_PROPS prop) { _controllerConnection.SetProperty(prop); }
    void ClearControllerProperty(enum ControllerConnection::CTRL_PROPS prop) { _controllerConnection.ClearProperty(prop); }
    void UpdateControllerProperty(enum ControllerConnection::CTRL_PROPS prop, bool value) { _controllerConnection.UpdateProperty(prop, value); }
    bool IsCtrlPropertySet(enum ControllerConnection::CTRL_PROPS prop) { return _controllerConnection.IsPropertySet(prop); }

    void SetControllerName(const std::string& controllerName, bool skip_work = false);
    void SetControllerProtocol(const std::string& protocol) { _controllerConnection.SetProtocol(protocol); }
    void SetControllerSerialProtocolSpeed(int speed) { _controllerConnection.SetSerialProtocolSpeed(speed); }
    void SetControllerLORPortPixels(int pixels) { _controllerConnection.SetLORPortPixels(pixels); }
    void SetControllerPort(int port) { _controllerConnection.SetCtrlPort(port); }

    void SetControllerStartNulls(int nulls) { _controllerConnection.SetStartNulls(nulls); }
    void SetControllerEndNulls(int nulls) { _controllerConnection.SetEndNulls(nulls); }
    void SetControllerBrightness(int brightness)  { _controllerConnection.SetBrightness(brightness); }
    void SetControllerColorOrder(std::string const& color) { _controllerConnection.SetColorOrder(color); }
    void SetControllerGroupCount(int grouping) { _controllerConnection.SetGroupCount(grouping); }
    void SetControllerGamma(float gamma) { _controllerConnection.SetGamma(gamma); }
    void SetControllerReverse(int reverse) { _controllerConnection.SetReverse(reverse); }
    void SetControllerZigZag(int zigzag)  { _controllerConnection.SetZigZag(zigzag); }
    [[nodiscard]] bool RenameController(const std::string& oldName, const std::string& newName);
    [[nodiscard]] bool DeleteController(const std::string& name);

    [[nodiscard]] std::string GetControllerName() const { return _controllerName; }
    [[nodiscard]] std::string GetControllerProtocol() const { return _controllerConnection.GetProtocol(); }
    [[nodiscard]] int GetControllerProtocolSpeed() const { return _controllerConnection.GetProtocolSpeed(); }
    [[nodiscard]] int GetControllerPort(int string = 1) const { return _controllerConnection.GetCtrlPort(string); }
    [[nodiscard]] int GetControllerStartNulls() const { return _controllerConnection.GetStartNulls(); }
    [[nodiscard]] int GetControllerEndNulls() const { return _controllerConnection.GetEndNulls(); }
    [[nodiscard]] int GetControllerBrightness() const { return _controllerConnection.GetBrightness(); }
    [[nodiscard]] std::string GetControllerColorOrder() const { return _controllerConnection.GetColorOrder(); }
    [[nodiscard]] int GetControllerGroupCount() const { return _controllerConnection.GetGroupCount(); }
    [[nodiscard]] float GetControllerGamma() const { return _controllerConnection.GetGamma(); }
    [[nodiscard]] int GetControllerReverse() const { return _controllerConnection.GetReverse(); }
    [[nodiscard]] int GetControllerZigZag() const { return _controllerConnection.GetZigZag(); }

    [[nodiscard]] int GetControllerDMXChannel() const { return _controllerConnection.GetDMXChannel(); }
    [[nodiscard]] int GetControllerLORPortPixels() const { return _controllerConnection.GetLORPortPixels(); }

    // A run of the model's pixels on one LOR unit ID.  modelPixel is the 0 based pixel of
    // the model the run starts with, string the 0 based string it is part of.
    struct LOREnhancedRun {
        int unit;
        int startPixel;
        int pixels;
        int modelPixel;
        int string;
    };
    // Where the model's pixels land on a LOR Enhanced port when it starts at dmxChannel of
    // the port (see LOREnhancedChannel).  A string carries on into the next unit ID once it
    // fills one; each string after the first is on a port of its own, so it starts on the
    // next unit ID - or the next pair of them where the ports are set for 340 pixels, which
    // gives every port two IDs.
    [[nodiscard]] std::vector<LOREnhancedRun> GetLOREnhancedRuns(int dmxChannel) const;
    // How much of a serial port's channel numbering the model takes when it starts at
    // dmxChannel: its channel count, but on a LOR Enhanced port running to the last pixel of
    // its last unit ID run, past the unit IDs its earlier strings leave part used.
    [[nodiscard]] int GetSerialChannelSpan(int dmxChannel) const;
    [[nodiscard]] bool IsControllerConnectionValid() const { return _controllerConnection.IsValid(); }
    [[nodiscard]] bool IsPixelProtocol() const { return _controllerConnection.IsPixelProtocol(); }
    [[nodiscard]] bool IsSerialProtocol() const { return _controllerConnection.IsSerialProtocol(); }
    [[nodiscard]] bool IsMatrixProtocol() const { return _controllerConnection.IsMatrixProtocol(); }
    [[nodiscard]] bool IsLEDPanelMatrixProtocol() const { return _controllerConnection.IsLEDPanelMatrixProtocol(); }
    [[nodiscard]] bool IsVirtualMatrixProtocol() const { return _controllerConnection.IsVirtualMatrixProtocol(); }
    [[nodiscard]] bool IsPWMProtocol() const { return _controllerConnection.IsPWMProtocol(); }

    // Smart Remote Functions
    void GetPortSR(int string, int& outport, int& outsr) const { return _controllerConnection.GetPortSR(string, outport, outsr); }
    [[nodiscard]] char GetSmartRemoteLetter() const { return _controllerConnection.GetSmartRemoteLetter(); }
    [[nodiscard]] char GetSmartRemoteLetterForString(int string = 1) const { return _controllerConnection.GetSmartRemoteLetterForString(string); }
    [[nodiscard]] int GetSortableSmartRemote() const { return _controllerConnection.GetSortableSmartRemote(); }
    [[nodiscard]] int GetSmartTs() const { return _controllerConnection.GetSmartTs(); }
    [[nodiscard]] int GetSmartRemoteForString(int string = 1) const { return _controllerConnection.GetSmartRemoteForString(string); }
    void SetSmartRemote(int sr) { return _controllerConnection.SetSmartRemote(sr); }
    void SetSmartRemoteTs(int ts ) { _controllerConnection.SetSmartRemoteTs(ts); }
    void SetSRCascadeOnPort(bool cascade) { return _controllerConnection.SetSRCascadeOnPort(cascade); }
    void SetSRMaxCascade(int max) { return _controllerConnection.SetSRMaxCascade(max); }
    void SetSmartRemoteType(const std::string& type) { return _controllerConnection.SetSmartRemoteType(type); }
    void SetControllerDMXChannel(int ch) { return _controllerConnection.SetDMXChannel(ch); }
    [[nodiscard]] int GetSmartRemote() const { return _controllerConnection.GetSmartRemote(); }
    [[nodiscard]] bool GetSRCascadeOnPort() const { return _controllerConnection.GetSRCascadeOnPort(); }
    [[nodiscard]] int GetSRMaxCascade() const { return _controllerConnection.GetSRMaxCascade(); }
    [[nodiscard]] std::vector<std::string> GetSmartRemoteTypes() const { return _controllerConnection.GetSmartRemoteTypes(); }
    [[nodiscard]] std::string GetSmartRemoteType() const { return _controllerConnection.GetSmartRemoteType(); }
    [[nodiscard]] int GetSmartRemoteTypeIndex(const std::string& srType) const { return _controllerConnection.GetSmartRemoteTypeIndex(srType); }
    [[nodiscard]] std::string GetSmartRemoteTypeName(int idx) const { return _controllerConnection.GetSmartRemoteTypeName(idx); }
    [[nodiscard]] int GetSmartRemoteCount() const { return _controllerConnection.GetSmartRemoteCount(); }

    ControllerConnection& GetCtrlConn() { return _controllerConnection; }
    const ControllerConnection& GetConstCtrlConn() const { return _controllerConnection; }
private:
    // Node screen coordinates to preview space, shared by GetNodeNear / GetScreenLocations / GetNodePreviewPositions.
    struct PreviewXform {
        bool centerBased = false;
        float renderWi = 0.0f, renderHt = 0.0f, vScaleFactor = 1.0f;
        float ml = 0.0f, mb = 0.0f, scale = 1.0f;
        int w = 0, h = 0;
        void Apply(float& sx, float& sy) const;
    };
    PreviewXform MakePreviewXform(float scale, int w, int h);
    // Scale and centre DisplayEffectOnWindow uses for models drawn from buffer coords.
    void BufCoordPreviewFrame(int w, int h, float& scale, float& ml, float& mb) const;

    ControllerConnection _controllerConnection;

    // A hash of what a start channel pass can change in what a group copies from this model and its submodels, and
    // of the 2D position. It leaves out the rest (RGBW handling, super string colours, a DMX model's channel jobs):
    // an edit of those has to move the change count.
    [[nodiscard]] uint64_t HashForGroups() const;
    [[nodiscard]] std::vector<unsigned long> GetOwnChangeCounts() const;
    // Both as RecalcChannels last left them.
    uint64_t _recalcHash = 0;
    std::vector<unsigned long> _recalcChangeCounts;

    // The two halves of UpdateChannels.
    void UpdateStringStartChannels();
    void RebuildNodes();
    // A hash of everything the nodes and submodels are built from. 0 means unknown, so rebuild.
    // settings gets HashRebuildSettings, the part that the start channel calculation doesn't change.
    [[nodiscard]] uint64_t HashRebuildInputs(uint64_t& settings) const;
    [[nodiscard]] uint64_t HashRebuildSettings() const;
    // HashRebuildInputs when RecalcChannels last rebuilt the nodes. 0 if InitModel then changed a setting.
    uint64_t _rebuildInputs = 0;

protected:
    std::vector<int> layerSizes; // inside to outside
    unsigned int maxVertexCount = 0;

    class PreviewGraphicsCacheInfo {
    public:
        PreviewGraphicsCacheInfo() {
        }
        virtual ~PreviewGraphicsCacheInfo();
        xlGraphicsProgram *program = nullptr;
        xlVertexIndexedColorAccumulator *vica = nullptr;
        xlVertexColorAccumulator *vca = nullptr;
        xlVertexAccumulator *va = nullptr;

        int width = 0;
        int height = 0;
        int renderWi = 0;
        int renderHi = 0;
        int modelChangeCount = 0;
        bool isTransparent = false;
        float boundingBox[6] = { 0 };
        float backingScaleFactor = 1.0f;
        // calcWorldPixelSize(pixelSize) the circle geometry was built with
        float circlePixelSize = 0.0f;
        uint64_t lastUsed = 0;
        // Local-space sort axis (unnormalized 3rd row of ViewMatrix*ModelMatrix)
        // used when building the 3D depth-sorted node order. An all-zero vector
        // means this cache was not built with depth sorting.
        glm::vec3 viewSortAxis{ 0.0f, 0.0f, 0.0f };
    };
    std::map<std::string, PreviewGraphicsCacheInfo*> uiCaches;
    uint64_t uiCacheUseCounter = 0;
    virtual void deleteUIObjects();
    void TrimPreviewCaches(const std::string& prefix);

};

// Inline implementation of MapPhysicalStringToLogicalString
// This is required because users dont need to have their start nodes for each string in ascending
// order ... this helps us name the strings correctly
inline int Model::MapPhysicalStringToLogicalString(int string) const
{
    int numStrings = GetNumStrings();
    if (numStrings == 1)
        return string;

    // FIXME
    // This is not very efficient ... n^2 algorithm ... but given most people will have a small
    // number of strings and it is super simple and only used on controller upload i am hoping
    // to get away with it

    std::vector<int> stringOrder;
    for (int curr = 0; curr < numStrings; curr++) {
        int count = 0;
        for (int s = 0; s < numStrings; s++) {
            if (stringStartChan[s] < stringStartChan[curr] && s != curr) {
                count++;
            }
        }
        stringOrder.push_back(count);
    }
    return stringOrder[string];
}

template <class ScreenLocation>
class ModelWithScreenLocation : public Model {
public:
    virtual const ModelScreenLocation &GetModelScreenLocation() const override { return screenLocation; }
    virtual ModelScreenLocation &GetModelScreenLocation() override { return screenLocation; }
    virtual const ModelScreenLocation &GetBaseObjectScreenLocation() const override { return screenLocation; }
    virtual ModelScreenLocation &GetBaseObjectScreenLocation() override { return screenLocation; }

protected:
    ModelWithScreenLocation(const ModelManager &manager) : Model(manager) {}
    virtual ~ModelWithScreenLocation() {}
    ScreenLocation screenLocation;
};
