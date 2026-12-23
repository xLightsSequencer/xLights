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

#include "Model.h"
#include "MultiPointScreenLocation.h"

class MultiPointModel : public ModelWithScreenLocation<MultiPointScreenLocation>
{
public:
    MultiPointModel(const ModelManager& manager);
    virtual ~MultiPointModel();

    virtual int GetLightsPerNode() const override { return 1; } // default to one unless a model supports this
    virtual int MapToNodeIndex(int strand, int node) const override;

    void Accept(BaseObjectVisitor& visitor) const override { return visitor.Visit(*this); }

    virtual bool SupportsExportAsCustom() const override { return false; }
    virtual bool SupportsWiringView() const override { return false; }
    virtual int GetNumPhysicalStrings() const override;
    virtual void DeleteHandle(int handle) override;

    virtual bool IsNodeFirst(int node) const override;
    using Model::NodesPerString;
    [[nodiscard]] virtual int NodesPerString(int string) const override;
    using Model::GetNodeNumber;
    // Every point is on string 0, so the base formula (offset from String1) fails once strings sit apart
    [[nodiscard]] uint32_t GetNodeNumber(size_t nodenum) const override;
    // Every point is on string 0, so the string comes from the start nodes, as the points are placed
    [[nodiscard]] int GetNodePhysicalStringIndex(size_t nodenum) const override;
    
    virtual int GetNumStrings() const override{ return _strings; }
    float GetModelHeight() const { return _height; }
    int GetNumPoints() const { return screenLocation.GetNumPoints(); }
    void SetNumPoints(int points) { screenLocation.SetNumPoints(points); }
    void SetNumStrings(int strings) { _strings = strings; }
    void SetModelHeight(float height) { _height = height; }
    bool ApplyStringLayout(int strings, const std::vector<int>& startNodes) override;

    const std::string StartNodeAttrName(int idx) const override
    {
        return "MultiNode" + std::to_string(idx + 1); // a space between "String" and "%i" breaks the start channels listed in Indiv Start Chans
    }

protected:
    virtual void InitModel() override;
    void InitLine();
    struct xlMultiPoint {
        float x;
        float y;
        float z;
    };

    void NormalizePointData();
    virtual void SetStringStartChannels(int NumberOfStrings, int StartChannel, int ChannelsPerString) override;
    [[nodiscard]] int PackedStringOffset(int x) const;
    [[nodiscard]] virtual int PlacedStringLength(int x) const override;
    [[nodiscard]] virtual bool UsedToPackIndivStrings() const override { return true; }
    virtual bool GetPackedStringStarts(std::vector<int32_t>& starts, int& fromString) const override;
    [[nodiscard]] std::vector<int> GetStringStartNodes() const;
public:
    // An even split of the points over every string. The base splits over physical strings, so under Smart
    // Remote Ts the later strings would start past the last point.
    [[nodiscard]] virtual int ComputeStringStartNode(int x) const override;
protected:

    float _height = 1.0f;
    int _strings = 1;
};
