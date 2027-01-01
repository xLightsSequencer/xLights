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

#include <string>
#include <vector>

class MatrixModel : public ModelWithScreenLocation<BoxedScreenLocation>
{
    public:
        MatrixModel(const ModelManager &manager);
        virtual ~MatrixModel();
        [[nodiscard]] virtual int GetNumStrands() const override;

        [[nodiscard]] bool SupportsChangingStringCount() const override{ return true; };
        [[nodiscard]] bool ChangeStringCount(long count, std::string& message) override;
        [[nodiscard]] virtual bool SupportsExportAsCustom() const override { return true; }
        [[nodiscard]] virtual bool SupportsWiringView() const override { return true; }

        [[nodiscard]] virtual std::list<std::string> CheckModelSettings() override;

        // we cant do low def on single node matrices
        [[nodiscard]] virtual bool SupportsLowDefinitionRender() const override { return SingleNode != true; }
        [[nodiscard]] bool isVerticalMatrix() const { return _vMatrix; }

        void Accept(BaseObjectVisitor& visitor) const override { return visitor.Visit(*this); }
        virtual int GetNumStrings() const override { return _numStrings; }
        virtual int NodesPerString() const override;
        [[nodiscard]] int GetNumMatrixStrings() const { return _numStrings; }
        [[nodiscard]] int GetNodesPerString() const { return _nodesPerString; }
        [[nodiscard]] int GetStrandsPerString() const override { return _strandsPerString; }
        void SetNumMatrixStrings(int val) { _numStrings = val; }
        void SetNodesPerString(int val) { _nodesPerString = val; }
        void SetStrandsPerString(int val) { _strandsPerString = val; }

        [[nodiscard]] bool HasAlternateNodes() const { return _alternateNodes; }
        [[nodiscard]] bool IsNoZigZag() const { return _noZigZag; }
        [[nodiscard]] int GetLowDefFactor() const { return _lowDefFactor; }

        void SetAlternateNodes(bool val) { _alternateNodes = val; }
        void SetNoZigZag(bool val) { _noZigZag = val; }
        void SetVertical(bool val) { _vMatrix = val; }

        // Width/Height/ports editing for plain matrices. Uneven port splits are
        // stored as per-port start nodes over one continuous zig-zag.
        [[nodiscard]] bool SupportsStartNodes() const;
        [[nodiscard]] bool UsesStartNodes() const;
        [[nodiscard]] int GetMatrixStrands() const;
        [[nodiscard]] int GetMatrixStrandPixels() const;
        [[nodiscard]] int GetMatrixWidth() const { return _vMatrix ? GetMatrixStrands() : GetMatrixStrandPixels(); }
        [[nodiscard]] int GetMatrixHeight() const { return _vMatrix ? GetMatrixStrandPixels() : GetMatrixStrands(); }
        [[nodiscard]] int GetMatrixStartNode(int port) const;
        void SetMatrixSize(int width, int height);
        void SetMatrixPorts(int ports);
        void SetMatrixStartNode(int port, int node);
        void SetStartNodeGeometry(int strands, int strandPixels) { _strandCount = strands; _strandPixels = strandPixels; }
        [[nodiscard]] const std::string StartNodeAttrName(int idx) const override { return "NodeStart" + std::to_string(idx + 1); }

        // Where a port feeds in: its first pixel, counted from 1 along the rows
        // from the top (columns from the left if vertical), and whether it
        // enters at the right (bottom) end.
        struct PortStart {
            int pixel = 1;
            bool farEnd = false;
        };
        static constexpr int MAX_CUSTOM_MODEL_PORTS = 100;
        [[nodiscard]] static bool CanSplitEqually(int pixels, int ports);
        [[nodiscard]] static std::vector<PortStart> DefaultPortStarts(int strands, int strandPixels, int ports);
        [[nodiscard]] static bool ArePortStartsValid(const std::vector<PortStart>& starts, int pixels);
        // A custom model of this size and place, for ports with
        // different numbers of pixels. Each port zig-zags on from its start until the next port's.
        // Null if the starts aren't valid; the caller owns the result.
        [[nodiscard]] Model* CreateCustomModel(const std::vector<PortStart>& starts) const;

    protected:
        virtual void InitModel() override;
        virtual void SetStringStartChannels(int NumberOfStrings, int StartChannel, int ChannelsPerString) override;
        void InitSingleChannelModel();

        void InitVMatrix(int firstExportStrand = 0);
        void InitHMatrix();
        void InitStartNodeMatrix();
    
        int _numStrings = 1;
        int _nodesPerString = 1;
        int _strandsPerString = 1;
        bool _vMatrix = false;
        bool _alternateNodes = false;
        bool _noZigZag = false;
    private:
        void ApplyGeometry(int strands, int strandPixels);
        void ResetStartNodesEvenly();
        void ClampStartNodes();
        void SyncLegacyCounts();
        void DropStartNodesIfEven();

        int _strandCount = 0;
        int _strandPixels = 0;
};
