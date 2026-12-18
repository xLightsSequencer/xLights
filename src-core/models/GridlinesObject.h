#pragma once

#include <algorithm>

/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "ViewObject.h"
#include "BoxedScreenLocation.h"

class IModelPreview;
class xlVertexColorAccumulator;

class GridlinesObject : public ObjectWithScreenLocation<BoxedScreenLocation>
{
public:
    GridlinesObject(const ViewObjectManager &manager);
    virtual ~GridlinesObject();

    virtual void InitModel() override;


    virtual bool Draw(IModelPreview* preview, xlGraphicsContext *ctx, xlGraphicsProgram *solid, xlGraphicsProgram *transparent, bool allowSelected = false) override;

    void SetGridLineSpacing(int val) { line_spacing = val < 1 ? 1 : val; }
    void SetGridWidth(int val) { width = std::clamp(val, 1, 100000); }
    void SetGridHeight(int val) { height = std::clamp(val, 1, 100000); }
    void SetGridColor(const std::string& color) { gridColor.SetFromString(color); }
    void SetGridColor(const xlColor& color) { gridColor = color; }
    void SetHasAxis(bool val) { hasAxis = val; }
    void SetPointToFront(bool val) { pointToFront = val; }

    int GetGridLineSpacing() const { return line_spacing; }
    int GetGridWidth() const { return width; }
    int GetGridHeight() const { return height; }
    bool GetHasAxis() const { return hasAxis; }
    bool GetPointToFront() const { return pointToFront; }
    const std::string GetGridColor() const { return std::string(gridColor); }
    const xlColor& GetGridColorObj() const { return gridColor; }

    void Accept(BaseObjectVisitor& visitor) const override { return visitor.Visit(*this); }

protected:

private:
    int line_spacing = 50;
    xlColor gridColor {0,128,0};
    int width = 1000;
    int height = 1000;
    bool hasAxis = false;
    bool pointToFront = false;
    glm::vec3 createdRotation;
    
    xlVertexColorAccumulator *grid = nullptr;
};
