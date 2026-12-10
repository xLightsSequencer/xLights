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

#include <chrono>
#include <memory>
#include <string>
#include <vector>

class xlImage;

// Gobo images as alpha masks: white everywhere, alpha is how much light a
// point of the gobo lets through. A slot's image is either "builtin:<Name>"
// (drawn here, no file needed) or a path to an image file (GDTF wheel
// media or the user's own), whose brightness becomes the mask.
namespace DmxGoboImages {
    constexpr int BUILTIN_SIZE = 128;

    // "Open" first: a slot with no gobo in it.
    [[nodiscard]] const std::vector<std::string>& BuiltinNames();
    [[nodiscard]] std::string BuiltinKey(const std::string& name);
    // Name of a builtin key ("Dots" for "builtin:Dots"), or "" for a file.
    [[nodiscard]] std::string BuiltinName(const std::string& image);
    // An empty image or the Open builtin: light passes unchanged.
    [[nodiscard]] bool IsOpen(const std::string& image);

    // The mask for a slot image, cached; nullptr for open or an unreadable
    // file. File paths are resolved against the show and media folders, and
    // looked at again once the recheck interval passes (reloaded if changed).
    [[nodiscard]] std::shared_ptr<const xlImage> Get(const std::string& image);

    // Builds a builtin mask (exposed for tests; Get caches these).
    [[nodiscard]] std::shared_ptr<xlImage> MakeBuiltin(const std::string& name);

    // Mask value 0..1 at u,v in 0..1 (nearest pixel; outside reads 0).
    [[nodiscard]] float SampleAlpha(const xlImage& image, float u, float v);

    void ClearCache();
    // How long Get trusts a cached file before checking it again (tests set 0).
    void SetRecheckInterval(std::chrono::milliseconds interval);
}
