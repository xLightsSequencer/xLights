#include "ai/OpenAIImageGenerator.h"

#include "utils/Base64.h"
#include "utils/CurlManager.h"
#include "utils/UtilFunctions.h"
#include "utils/string_utils.h"

#include <nlohmann/json.hpp>

#include <log.h>

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <string>
#include <vector>

constexpr const char* img_gen_api = "/images/generations";

constexpr const char* kImageModelId = "OpenAIImage.Model";
constexpr const char* kImageSizeId = "OpenAIImage.Size";
constexpr const char* kImageStepsId = "OpenAIImage.Steps";
constexpr const char* kImageCategory = "Image";

// OpenAI's own image models reject parameters they don't know, including the
// response_format and steps that Stable Diffusion servers accept.
static bool IsGptImageModel(const std::string& model) {
    return model.rfind("gpt-image", 0) == 0;
}

std::vector<ServiceProperty> OpenAIImageGenerator::GetProperties() const {
    std::vector<ServiceProperty> props;

    // Model picker.
    ServiceProperty model;
    model.id = kImageModelId;
    model.label = "Model";
    model.category = kImageCategory;
    model.value = image_model;
    if (available_models.empty()) {
        // No model list available — let the user type one.
        model.kind = ServiceProperty::Kind::String;
    } else {
        model.kind = ServiceProperty::Kind::Choice;
        model.choices = available_models;
        // Keep the current model in the list even if the server didn't list it. An
        // empty one too, or the first model would look selected.
        if (std::find(model.choices.begin(), model.choices.end(), image_model) == model.choices.end()) {
            model.choices.insert(model.choices.begin(), image_model);
        }
    }
    props.push_back(model);

    // Output size. "auto" is omitted from the request (server default). The
    // smaller squares (512/768) are common Stable Diffusion sizes (the Generic
    // client defaults to SD-Turbo); the larger options match gpt-image-1.
    ServiceProperty size;
    size.kind = ServiceProperty::Kind::Choice;
    size.id = kImageSizeId;
    size.label = "Size";
    size.category = kImageCategory;
    size.choices = { "auto", "512x512", "768x768", "1024x1024", "1536x1024", "1024x1536" };
    if (!image_size.empty() && std::find(size.choices.begin(), size.choices.end(), image_size) == size.choices.end()) {
        size.choices.insert(size.choices.begin(), image_size);
    }
    size.value = image_size;
    props.push_back(size);

    if (IsGptImageModel(image_model)) {
        return props;
    }

    // Diffusion steps. "auto" is omitted from the request (server default).
    // SD-Turbo needs very few (1-4); regular Stable Diffusion uses 20-50.
    ServiceProperty steps;
    steps.kind = ServiceProperty::Kind::Choice;
    steps.id = kImageStepsId;
    steps.label = "Steps";
    steps.category = kImageCategory;
    steps.choices = { "auto", "1", "2", "4", "8", "20", "30", "50" };
    if (!image_steps.empty() && std::find(steps.choices.begin(), steps.choices.end(), image_steps) == steps.choices.end()) {
        steps.choices.insert(steps.choices.begin(), image_steps);
    }
    steps.value = image_steps;
    props.push_back(steps);

    return props;
}

void OpenAIImageGenerator::SetProperty(const std::string& id, const std::string& value) {
    if (id == kImageModelId) {
        image_model = value;
    } else if (id == kImageSizeId) {
        image_size = value;
    } else if (id == kImageStepsId) {
        image_steps = value;
    }
}

void OpenAIImageGenerator::generateImage(const std::string& prompt,
                               std::function<void(aiBase::AIImageResult)> cb)
{
    aiBase::AIImageResult result;
    if (prompt.empty()) {
        result.error = "Prompt cannot be empty";
        cb(std::move(result));
        return;
    }

    if (token.empty() && requires_token) {
        result.error = "OpenAI token key not configured";
        cb(std::move(result));
        return;
    }

    std::string fullPrompt = prompt;

    Replace(fullPrompt, std::string("\t"), std::string(" "));
    Replace(fullPrompt, std::string("\r"), std::string(""));
    std::string const endpoint = base_url + img_gen_api;

    nlohmann::json req;
    req["model"] = image_model;
    req["prompt"] = fullPrompt;
    req["n"] = 1;
    // gpt-image-* models always return b64_json and reject an explicit
    // response_format ("Unknown parameter: 'response_format'"); only
    // dall-e-2/dall-e-3 (and OpenAI-compatible/SD servers) accept/need it.
    if (!IsGptImageModel(image_model)) {
        req["response_format"] = "b64_json";
    }
    if (!image_size.empty() && image_size != "auto") {
        req["size"] = image_size;
    }
    if (!IsGptImageModel(image_model) && !image_steps.empty() && image_steps != "auto") {
        // strtol (not std::stoi) — codebase avoids throwing conversions.
        long const steps = std::strtol(image_steps.c_str(), nullptr, 10);
        if (steps > 0) {
            req["steps"] = static_cast<int>(steps);
        }
    }

    std::string jsonBody = req.dump();

    // Content-Type is already set by CurlManager::HTTPSPost's "JSON" contentType
    // arg below; adding it again here duplicates the header and curl folds the
    // two into one comma-joined value that OpenAI rejects as unsupported.
    std::vector<std::pair<std::string, std::string>> headers;
    if (!token.empty()) {
        headers.push_back({ "Authorization", "Bearer " + token });
    }

    spdlog::debug("OpenAI image request: {}", jsonBody);

    int httpCode { 0 };
    std::string const response = CurlManager::HTTPSPost(endpoint, jsonBody, "", "", "JSON", 120, headers, &httpCode);

    spdlog::debug("OpenAI image response code: {}, body length: {}", httpCode, response.size());

    if (httpCode != 200) {
        result.error = "OpenAI API error " + std::to_string(httpCode) + ": " + response.substr(0, 300);
        cb(std::move(result));
        return;
    }

    nlohmann::json root;
    try {
        root = nlohmann::json::parse(response);
    } catch (const std::exception& e) {
        spdlog::error("OpenAI image JSON parse failed: {}", e.what());
        result.error = "Invalid response from OpenAI";
        cb(std::move(result));
        return;
    }

    std::string base64Data;
    try {
        if (root.contains("data") && root["data"].is_array() && !root["data"].empty()) {
            if (root["data"][0].contains("b64_json") && root["data"][0]["b64_json"].is_string()) {
                base64Data = root["data"][0]["b64_json"].get<std::string>();
            }
        }
    } catch (...) {
        std::string errMsg = "No image data found";
        spdlog::error("OpenAI image: {}", errMsg);
        result.error = "OpenAI: " + errMsg;
        cb(std::move(result));
        return;
    }

    if (base64Data.empty()) {
        result.error = "No image data found in response";
        cb(std::move(result));
        return;
    }

    // Remove whitespace from base64 data
    base64Data.erase(std::remove_if(base64Data.begin(), base64Data.end(),
                                    [](unsigned char c) { return std::isspace(c); }),
                     base64Data.end());

    result.pngBytes = Base64::Decode(base64Data);
    if (result.pngBytes.empty()) {
        result.error = "Base64 decode failed";
    }
    cb(std::move(result));
}
