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

#include <set>

#include "Model.h"

static const std::string KEEP_XY("Keep XY");
static const std::string STACKED_STRANDS("Stacked Strands");

class SubModel : public Model {
public:
    SubModel(Model *p, const std::string _name, bool vertical, bool ranges, const std::string bufferStyle);
    SubModel(Model *newParent, const SubModel* source);  // Copy constructor with new parent
    virtual ~SubModel() {}

    static const std::vector<std::string> BUFFER_STYLES;

    virtual std::string GetFullName() const override { return parent->GetFullName() + "/" + name;}

    virtual const ModelScreenLocation &GetModelScreenLocation() const override { return parent->GetModelScreenLocation(); }
    virtual ModelScreenLocation &GetModelScreenLocation() override { return parent->GetModelScreenLocation(); };

    virtual const ModelScreenLocation &GetBaseObjectScreenLocation() const override { return parent->GetModelScreenLocation(); }
    virtual ModelScreenLocation &GetBaseObjectScreenLocation() override { return parent->GetModelScreenLocation(); };
    std::unique_ptr<handles::SpaceMouseSession> BeginSpaceMouseSession() override {
        // SubModels share their parent's screen location and don't
        // have an independent 6-DOF identity. The SpaceMouse path
        // never targets them directly; the parent handles it.
        return nullptr;
    }


    virtual const std::string &GetLayoutGroup() const override { return parent->GetLayoutGroup(); }

    virtual bool SupportsExportAsCustom() const override { return false; }
    virtual bool SupportsWiringView() const override { return false; }
    bool IsNodesAllValid() const { return _nodesAllValid; }

    Model* GetParent() const { return parent; }

    // A submodel with its own "Active" flag set is still not active if its parent model is inactive.
    [[nodiscard]] bool IsActive() const override { return parent->IsActive() && Model::IsActive(); }

    // Its place and whether it is active come from the parent, so the parent's
    // changes are its changes too.
    [[nodiscard]] unsigned long GetChangeCount() const override { return changeCount + parent->GetChangeCount(); }

    static const std::vector<std::string> GetBufferStyleList() {
        return BUFFER_STYLES;
    }
    
    virtual const std::vector<std::string>& GetBufferStyles() const override;
    // The DMX effect writes raw values, so a submodel with calibrated height
    // channels gives it the Default buffer without the calibration.
    static const std::string RAW_CHANNELS_BUFFER_STYLE;
    [[nodiscard]] const std::string& GetDmxEffectBufferStyle() const override;
    virtual const std::string AdjustBufferStyle(const std::string &style) const override;

    virtual void GetBufferSize(const std::string &type, const std::string &camera, const std::string &transform, int &BufferWi, int &BufferHi, int stagger) const override;
    virtual void InitRenderBufferNodes(const std::string &type, const std::string &camera, const std::string &transform,
        std::vector<NodeBaseClassPtr> &Nodes, int &BufferWi, int &BufferHi, int stagger, bool deep = false) const override;

    std::string GetSameLineDuplicates() const {
        return _sameLineDuplicates;
    }
    std::string GetCrossLineDuplicates() const {
        return _crossLineDuplicates;
    }

    [[nodiscard]] FaceStateData const& GetFaceInfo() const override { return parent->faceInfo; };
    [[nodiscard]] FaceStateNodes const& GetFaceInfoNodes() const override { return parent->faceInfoNodes; };
    [[nodiscard]] FaceStateData const& GetStateInfo() const override { return parent->stateInfo; };
    [[nodiscard]] FaceStateNodes const& GetStateInfoNodes() const override { return parent->stateInfoNodes; };

    std::string GetSubModelLayout() const { return _layout; }
    std::string GetSubModelType() const { return _type; }
    std::string GetSubModelBufferStyle() const { return _bufferStyle; }
    std::string GetSubModelLines() const { return _propertyGridDisplay; }

    // Functions for adding the different buffer types
    void AddDefaultBuffer( std::string const& nodes );
    void AddRangeXY( std::string const& nodes );
    void AddSubbuffer(std::string const& range );
    
    int GetNumRanges() const { return _ranges.size(); }
    std::string GetRange(int idx) const { return _ranges[idx]; }
    // A horizontal ranges submodel with exactly the lines and buffer style of `d`.
    [[nodiscard]] bool HasDefaultLayout(const DefaultSubModel& d) const;
    // Replaces the lines of a ranges submodel; its nodes follow at the next Setup.
    void SetRangeLines(const std::vector<std::string>& lines);
    
    void CheckDuplicates();
    void CalcRangeXYBufferSize();

    [[nodiscard]] bool IsRanges() const { return _isRanges; }
    [[nodiscard]] bool IsVertical() const { return _vert; }
    [[nodiscard]] bool IsXYBufferStyle();
    [[nodiscard]] const std::map<int, int>& GetNodeIndexMap() const { return _nodeIndexMap; }

    virtual void Setup() override;

private:
    void initSubbufferRange(std::string const& range);
    void initDefaultBuffer(std::string const& nodes);
    void initRangeXY(std::string const& nodes);

    Model *parent = nullptr;
    bool _nodesAllValid = false;
    bool _vert;
    bool _isRanges;
    const std::string _layout;
    const std::string _type;
    const std::string _bufferStyle;
    std::string _propertyGridDisplay;
    std::string _sameLineDuplicates;
    std::string _crossLineDuplicates;
    std::vector<int> _nodeIndexes;
    std::set<int> _nodeIdx;
    unsigned int _startChannel = UINT32_MAX;
    std::map<int, int> _nodeIndexMap;

    static std::vector<std::string> SUBMODEL_BUFFER_STYLES;
    
    // variables only used for default buffer
    int _row = 0;
    int _col = 0;
    int _maxRow = 0;
    int _maxCol = 0;
    std::vector<std::string> _ranges;
};