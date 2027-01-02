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

class Controller;
class ControllerCaps;
class ModelManager;
class OutputManager;
struct ControllerReadback;
struct ControllerUploadRecord;

// Fingerprints of what an upload would send to a controller. Kept after a
// successful upload and compared with the live configuration, they show whether
// the controller needs uploading again.
struct ControllerConfigHashes {
    std::string input;
    std::string output;
    bool hasPWM = false;
};

enum class ControllerUploadState {
    NotApplicable, // this controller can't be uploaded to
    Unknown,       // no record of an upload to compare with
    UpToDate,
    ChangedOnController, // uploaded, but the controller no longer reports what it did then
    NeedsUpload
};

struct ControllerUploadStatus {
    ControllerUploadState state = ControllerUploadState::NotApplicable;
    bool inputChanged = false;
    bool outputChanged = false;

    // For the user ("" when not applicable)
    [[nodiscard]] std::string Label() const;
    // For automation ("" when not applicable)
    [[nodiscard]] std::string Token() const;
};

// Reads the live models, so call it on the main thread once the start channels are up to date.
[[nodiscard]] ControllerConfigHashes HashControllerConfig(Controller* controller, OutputManager* outputManager, ModelManager* models);

// Whether the controller's inputs are uploaded separately from its outputs
[[nodiscard]] bool HasSeparateInputUpload(const Controller* controller, const ControllerCaps* caps);

// The hash of a description of a configuration, marked with the version of the hashing
[[nodiscard]] std::string HashConfigText(const std::string& text);

// The record to compare with: the one kept on the controller, which other computers
// update too, or else this computer's.
// notStored: this computer's last upload could not be recorded on the controller
[[nodiscard]] ControllerUploadRecord ChooseUploadRecord(const ControllerUploadRecord& local, bool notStored, const ControllerReadback* read);

// read: what the controller reported when last asked, nullptr when it wasn't
[[nodiscard]] ControllerUploadStatus GetControllerUploadStatus(const Controller* controller, const ControllerCaps* caps,
                                                               const ControllerConfigHashes& current,
                                                               const ControllerUploadRecord& uploaded, const ControllerReadback* read = nullptr);
