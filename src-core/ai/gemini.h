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

#include "aiBase.h"
#include "aiType.h"

#include <list>
#include <string>
#include <utility>
#include <vector>

// Google Gemini API documentation:
// https://ai.google.dev/gemini-api/docs
// OpenAI-compatible chat endpoint: https://generativelanguage.googleapis.com/v1beta/openai/chat/completions

class gemini : public aiBase {

    static constexpr const char* DEFAULT_IMAGE_MODEL = "gemini-2.5-flash-image";

    std::string model = "gemini-2.5-flash";
    std::string image_model = DEFAULT_IMAGE_MODEL;
    std::string api_key;

    // image_model as typed may be blank, padded or carry the "models/" prefix
    // Google's model list uses; this is the bare name to put in a URL.
    [[nodiscard]] std::string ImageModelName() const;

protected:
    std::string base_url = "https://generativelanguage.googleapis.com/v1beta";

public:

    explicit gemini(ServiceManager* sm) :
        aiBase(sm) {
    }
    ~gemini() override = default;

    void SaveSettings() const override;
    void LoadSettings() override;

    [[nodiscard]] std::vector<ServiceProperty> GetProperties() const override;
    void SetProperty(const std::string& id, bool value) override;
    void SetProperty(const std::string& id, const std::string& value) override;

    [[nodiscard]] std::pair<std::string, bool> CallLLM(const std::string& prompt) const override;
    // Images are all this service offers, so test the image model, not the text one.
    [[nodiscard]] std::pair<std::string, bool> TestLLM() const override;
    [[nodiscard]] bool IsAvailable() const override;
    [[nodiscard]] std::string GetLLMName() const override {
        return "Gemini";
    }
    [[nodiscard]] std::list<aiType::TYPE> GetTypes() const override {
        return std::list({ aiType::TYPE::IMAGES}); // aiType::TYPE::PROMPT });
    }

    [[nodiscard]] AIImageGenerator* createAIImageGenerator() const override;
};
