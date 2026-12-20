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

#include "Color.h"

#include <cstdint>
#include <map>
#include <string>

class DimmingCurve
{
    public:
        DimmingCurve();
        virtual ~DimmingCurve();
    
    
        virtual void apply(xlColor &c) const = 0;
        virtual void reverse(xlColor &c) const = 0;

        // When apply() maps each of red, green and blue independently, fill one
        // 256-entry table per channel (out = table[in]) and return true, so hot
        // loops can apply the curve without a virtual call per pixel.  Returns
        // false for curves that depend on more than one channel at a time.
        virtual bool GetChannelTables(uint8_t* r, uint8_t* g, uint8_t* b) const { return false; }
        // The same for reverse().
        virtual bool GetReverseChannelTables(uint8_t* r, uint8_t* g, uint8_t* b) const { return false; }
    
        static DimmingCurve *createFromInfo(const std::map<std::string, std::map<std::string, std::string>> &info);
        
        static DimmingCurve *createBrightnessGamma(int brightness, float gamma);
        static DimmingCurve *createFromFile(const std::string &file);
    protected:
    private:
};
