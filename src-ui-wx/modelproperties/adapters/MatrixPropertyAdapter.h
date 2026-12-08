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

#include "../ModelPropertyAdapter.h"

class MatrixModel;

class MatrixPropertyAdapter : public ModelPropertyAdapter {
public:
    explicit MatrixPropertyAdapter(Model& model);

    void AddTypeProperties(wxPropertyGridInterface* grid, OutputManager* outputManager) override;
    int OnPropertyGridChange(wxPropertyGridInterface* grid, wxPropertyGridEvent& event) override;

protected:
    virtual void AddStyleProperties(wxPropertyGridInterface* grid);
    MatrixModel& _matrix;

private:
    void AddSizeProperties(wxPropertyGridInterface* grid);
};
