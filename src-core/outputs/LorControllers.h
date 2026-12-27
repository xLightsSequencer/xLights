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

#include <list>

#include "LorController.h"

class LorControllers
{
    #pragma region Member Variables
    std::list<LorController*> _controllers;
    bool _dirty = false;
    #pragma endregion

public:

    #pragma region Construtors and Destructors
    LorControllers() { _dirty = true; }
    LorControllers(pugi::xml_node node);
    LorControllers(const LorControllers& from);
    LorControllers& operator=(const LorControllers&) = delete;
    virtual ~LorControllers();
    void Save(pugi::xml_node node);
    #pragma endregion

    #pragma region Getters and Setters
    std::list<LorController*>& GetControllers() { return _controllers; }

    int GetTotalChannels() const;

    bool IsDirty() const;
    void ClearDirty();
    #pragma endregion
};
