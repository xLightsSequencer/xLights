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

#include <cstddef>
#include <mutex>
#include <vector>

// Graphics devices of closed video readers, kept for the next ones. Device is
// ID3D11Device; the unit tests use one of their own, so they need no Direct3D.
template<class Device>
class SpareDevices {
public:
    // A spare that still works, or nullptr. The caller owns it and is the only
    // one that has it.
    Device* Take()
    {
        while (Device* device = Pop(0, true)) {
            if (device->GetDeviceRemovedReason() >= 0) {
                return device;
            }
            device->Release();
        }
        return nullptr;
    }

    // Takes over the caller's reference.
    void Keep(Device* device)
    {
        std::lock_guard<std::mutex> lock(_mutex);
        _devices.push_back(device);
    }

    // Release the spares beyond `count`, the longest unused first.
    void Trim(size_t count)
    {
        while (Device* device = Pop(count, false)) {
            device->Release();
        }
    }

private:
    // Devices are released outside the lock: the driver takes a while for it.
    Device* Pop(size_t beyond, bool newest)
    {
        std::lock_guard<std::mutex> lock(_mutex);
        if (_devices.size() <= beyond) {
            return nullptr;
        }
        const auto it = newest ? _devices.end() - 1 : _devices.begin();
        Device* device = *it;
        _devices.erase(it);
        return device;
    }

    std::mutex _mutex;
    std::vector<Device*> _devices;
};
