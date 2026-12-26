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

#include "ModelListCache.h"
#include "aiBase.h"

#include <string>
#include <utility>

class OpenAIAPI : public aiBase {

protected:
    std::string base_url = "https://api.openai.com/v1";
    std::string model = "gpt-6-luna";
    std::string image_model = "gpt-image-2.6-flare";
    std::string transcribe_model = "gpt-4o-transcribe";
    std::string token;

    // Model list from GET {base_url}/models. Mutable so the const
    // GetAvailableModels() can fill it.
    mutable ModelListCache _modelCache;

    // base_url and token are only written here: the model list is fetched from
    // them on a worker thread.
    void setEndpoint(const std::string& url, const std::string& key);

    // False if requests may go out without a key, as a local server usually needs none.
    [[nodiscard]] virtual bool RequiresToken() const { return true; }

    // Build a model-picker property: a Choice populated from the cached model
    // list when one is available, otherwise a free-text String so the user can
    // type a model name before the list has been fetched.
    [[nodiscard]] ServiceProperty makeModelProperty(const std::string& id, const std::string& label,
                                                    const std::string& category, const std::string& current) const;

public:
    explicit OpenAIAPI(ServiceManager* sm) :
        aiBase(sm) {
    }
    OpenAIAPI(std::string base_url_, std::string model_, std::string image_model_, std::string transcribe_model_, std::string token_, ServiceManager* sm) :
        aiBase(sm), base_url(std::move(base_url_)), model(std::move(model_)), image_model(std::move(image_model_)), transcribe_model(std::move(transcribe_model_)), token(std::move(token_)) {
    }
    ~OpenAIAPI() override = default;

    [[nodiscard]] bool SupportsModelListing() const override { return true; }
    [[nodiscard]] std::vector<std::string> GetAvailableModels(bool forceRefresh = false) const override;

    [[nodiscard]] std::pair<std::string, bool> CallLLM(const std::string& prompt) const override;

    [[nodiscard]] AIColorPalette GenerateColorPalette(const std::string& prompt) const override;

    [[nodiscard]] AIImageGenerator* createAIImageGenerator() const override;

    [[nodiscard]] AILyricTrack GenerateLyricTrack(const std::string& audioPath) const override;

    // The audio file as a 16 kHz mono 16-bit WAV, the rate speech models work at. About 2 MB
    // a minute, where OpenAI refuses uploads over 25 MB. Empty if the file can't be decoded.
    [[nodiscard]] static std::string MakeSpeechWav(const std::string& audioPath);

    // A compressed original is often smaller than the WAV; sending it keeps long songs under the limit.
    [[nodiscard]] static bool ShouldUploadOriginal(const std::string& audioPath, size_t wavSize);

    // The words of an /audio/transcriptions answer, or an error fit to show the user.
    [[nodiscard]] static AILyricTrack ParseTranscription(long httpCode, const std::string& response);
};
