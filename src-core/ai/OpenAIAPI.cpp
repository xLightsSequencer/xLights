#include "ai/OpenAIAPI.h"
#include "ai/OpenAIImageGenerator.h"
#include "ai/ServiceManager.h"

#include "media/AudioManager.h"
#include "media/IAudioDecoder.h"

#include "utils/CurlManager.h"
#include "utils/UtilFunctions.h"
#include "utils/string_utils.h"

#include <nlohmann/json.hpp>

#include <log.h>

#include <curl/curl.h>

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <set>
#include <string>
#include <system_error>
#include <vector>

constexpr const char* completion_url = "/chat/completions";

constexpr const char* transcriptions_url = "/audio/transcriptions";

constexpr const char* models_url = "/models";

static std::vector<std::string> FetchModels(const std::string& service, const std::string& base_url, const std::string& token) {
    std::vector<std::string> models;
    if (base_url.empty()) {
        return models;
    }

    std::vector<std::pair<std::string, std::string>> customHeaders;
    if (!token.empty()) {
        customHeaders.push_back({ "Authorization", "Bearer " + token });
    }

    int responseCode = 0;
    std::string const response = CurlManager::HTTPSGet(base_url + models_url, "", "", 15, customHeaders, &responseCode);

    if (responseCode != 200) {
        spdlog::warn("{}: model list request failed ({}): {}", service, responseCode, response);
        return models;
    }

    try {
        nlohmann::json const root = nlohmann::json::parse(response);
        // OpenAI-compatible servers return { "data": [ { "id": "..." }, ... ] }.
        if (root.contains("data") && root["data"].is_array()) {
            for (auto const& m : root["data"]) {
                if (m.contains("id") && m["id"].is_string()) {
                    models.push_back(m["id"].get<std::string>());
                }
            }
        }
    } catch (const std::exception& e) {
        spdlog::error("{}: failed to parse model list: {}", service, e.what());
        return {};
    }

    std::sort(models.begin(), models.end());
    spdlog::debug("{}: fetched {} model(s)", service, models.size());
    return models;
}

std::vector<std::string> OpenAIAPI::GetAvailableModels(bool forceRefresh) const {
    unsigned generation = 0;
    std::string url;
    std::string key;
    if (!_modelCache.BeginFetch(forceRefresh, generation, [&] { url = base_url; key = token; })) {
        return _modelCache.Models();
    }
    _modelCache.EndFetch(generation, FetchModels(GetLLMName(), url, key));
    return _modelCache.Models();
}

void OpenAIAPI::setEndpoint(const std::string& url, const std::string& key) {
    _modelCache.ChangeEndpoint([&] {
        if (url == base_url && key == token) {
            return false;
        }
        base_url = url;
        token = key;
        return true;
    });
}

ServiceProperty OpenAIAPI::makeModelProperty(const std::string& id, const std::string& label,
                                             const std::string& category, const std::string& current) const {
    std::vector<std::string> choices = _modelCache.Models();
    if (choices.empty()) {
        return { ServiceProperty::Kind::String, id, label, category, {}, {}, current };
    }
    // The current value stays in the list even if the server didn't report it
    // (custom/fine-tuned model). That includes an empty one: without an entry of
    // its own the first model would look selected.
    if (std::find(choices.begin(), choices.end(), current) == choices.end()) {
        choices.insert(choices.begin(), current);
    }
    return { ServiceProperty::Kind::Choice, id, label, category, {}, choices, current };
}

std::pair<std::string, bool> OpenAIAPI::CallLLM(const std::string& prompt) const {
    if (token.empty() && RequiresToken()) {
        return { GetLLMName() + ": Bearer Token is empty", false };
    }

    // remove all \t, \r and \n as chatGPT does not like it
    std::string p = prompt;
    Replace(p, std::string("\t"), std::string(" "));
    Replace(p, std::string("\r"), std::string(""));
    Replace(p, std::string("\n"), std::string("\\n"));

    std::string const request = "{ \"model\": \"" + model + "\", \"messages\": [ { \"role\": \"user\",\"content\": \"" + JSONSafe(p) + "\" } ] }";

    std::vector<std::pair<std::string, std::string>> customHeaders;
    if (!token.empty()) {
        customHeaders.push_back({ "Authorization", "Bearer " + token });
    }

    spdlog::debug("{}: {}", GetLLMName(), request);

    int responseCode = 0;
    std::string response = CurlManager::HTTPSPost(base_url + completion_url, request, "", "", "JSON", 60, customHeaders, &responseCode);

    spdlog::debug("{} Response {}: {}", GetLLMName(), responseCode, response);

    if (responseCode != 200) {
        return { response, false };
    }

    nlohmann::json root;
    try {
        root = nlohmann::json::parse(response);
    } catch (const std::exception&) {
        spdlog::error("{}: Invalid JSON response: {}", GetLLMName(), response);
        return { GetLLMName() +  ": Invalid JSON response", false };
    }

    try {
        auto choices = root["choices"];
        if (choices.is_null() || choices.size() == 0) {
            spdlog::error("{}: No choices in response", GetLLMName());
            return { GetLLMName() + ": No choices in response", false };
        }

        auto choice = choices[0];
        auto text = choice["message"]["content"];
        if (text.is_null()) {
            spdlog::error("{}: No text in response", GetLLMName());
            return { GetLLMName() + ": No text in response", false };
        }

        response = text.get<std::string>();
    } catch (const std::exception& ex) {
        spdlog::error("{}: Unexpected response format: {}", GetLLMName(), ex.what());
        return { GetLLMName() + ": Unexpected response format", false };
    }
    spdlog::debug("{}: {}", GetLLMName(), response);

    return { response, true };
}

aiBase::AIColorPalette OpenAIAPI::GenerateColorPalette(const std::string& prompt) const {
    aiBase::AIColorPalette ret;
    if (token.empty() && RequiresToken()) {
        ret.error = "You must set a " + GetLLMName() + " Bearer Token in the Preferences on the Services Panel";
        return ret;
    }

    std::string fullprompt = "xlights color palettes are 8 unique colors. Can you create a color palette that would represent the moods and imagery " + prompt + ". Avoid dark, near black colors.";

    std::string schema = R"(
    "response_format" : {
        "type": "json_schema",
        "json_schema": {
            "name": "color_palette",
            "schema": {
                "type": "object",
                "properties":  {
                    "description": {
                        "type": "string"
                    },
                    "colors": {
                        "type": "array",
                        "items": {
                            "type": "object",
                            "properties": {
                                "hex_code": {
                                    "type": "string"
                                },
                                "name": {
                                    "type": "string"
                                },
                                "usage_notes": {
                                    "type": "string"
                                }
                            },
                            "required": [
                                "hex_code", "name", "usage_notes"
                            ]
                        }
                    }
                },
                "required": [
                    "description", "colors"
                ]
            }
        }
    }
    )";

    std::string const request = "{ \"model\": \"" + model + "\", \"messages\": [ { \"role\": \"user\",\"content\": \"" + JSONSafe(fullprompt) + "\" } ]," + schema + "}";

    std::vector<std::pair<std::string, std::string>> customHeaders;
    if (!token.empty()) {
        customHeaders.push_back({ "Authorization", "Bearer " + token });
    }

    spdlog::debug("{}: {}", GetLLMName(), request);

    int responseCode = 0;
    std::string curlError;
    std::string const response = CurlManager::HTTPSPost(base_url + completion_url, request, "", "", "JSON", 60, customHeaders, &responseCode, &curlError);

    spdlog::debug("{} Response {}: {}", GetLLMName(), responseCode, response);
    if (responseCode != 200) {
        if (!response.empty()) {
            ret.error = response;
        } else if (!curlError.empty()) {
            ret.error = GetLLMName() + ": " + curlError;
        } else {
            ret.error = GetLLMName() + ": HTTP error " + std::to_string(responseCode);
        }
        return ret;
    }
    spdlog::debug("{} Response: {}", GetLLMName(), response);
    try {
        nlohmann::json root = nlohmann::json::parse(response);

        if (root.contains("choices") && root["choices"].is_array() && !root["choices"].empty() && root["choices"][0].contains("message")) {
            auto const color_responce = root["choices"][0]["message"]["content"].get<std::string>();

            spdlog::debug("{} Content {}", GetLLMName(), color_responce);
            try {
                nlohmann::json const color_root = nlohmann::json::parse(color_responce);
                if (color_root.contains("colors") && color_root["colors"].is_array()) {
                    aiBase::AIColorPalette out;
                    out.description = prompt;
                    if (std::string d = ReplyString(color_root, "description"); !d.empty()) {
                        out.description = d;
                    }
                    for (size_t x = 0; x < color_root["colors"].size(); x++) {
                        auto& color = color_root["colors"][x];
                        std::string hex = ReplyString(color, "hex_code");
                        if (hex.empty()) {
                            continue;
                        }
                        out.colors.push_back(aiBase::AIColor());
                        out.colors.back().hexValue = hex;
                        out.colors.back().description = ReplyString(color, "usage_notes");
                        out.colors.back().name = ReplyString(color, "name");
                    }
                    return out;
                }
            } catch (const std::exception& ex) {
                spdlog::error("{}", ex.what());
            }
            spdlog::error("Response does not contain 'colors' array or is not in expected format.");
            ret.error = "Response does not contain 'colors' array or is not in expected format.";
        } else {
            spdlog::error("Invalid response from {} API.", GetLLMName());
            ret.error = "Invalid response from " + GetLLMName() + " API.";
        }
    } catch (const std::exception& e) {
        spdlog::error("{}", e.what());
        ret.error = "Invalid response from " + GetLLMName() + " API.";
    }

    return ret;
}

aiBase::AIImageGenerator* OpenAIAPI::createAIImageGenerator() const {
    // Hand the generator the server's model list so the image dialog can offer
    // a dropdown. GetAvailableModels() uses the cached list when one was already
    // fetched (e.g. from the Services preferences panel), else queries once here.
    return new OpenAIImageGenerator(base_url, token, image_model, GetAvailableModels(false), RequiresToken());
}

static size_t WriteCallback(void* contents, size_t size, size_t nmemb, std::string* userp) {
    userp->append((char*)contents, size * nmemb);
    return size * nmemb;
}

std::string OpenAIAPI::MakeSpeechWav(const std::string& audioPath) {
    constexpr uint32_t sampleRate = 16000;

    DecodedAudioInfo info;
    uint8_t* pcm = nullptr;
    long pcmSize = 0;
    float* left = nullptr;
    float* right = nullptr;
    long frames = 0;
    std::string wav;

    if (AudioManager::GetDecoder().DecodeFile(audioPath, sampleRate, 0, info, pcm, pcmSize, left, right, frames) && left != nullptr && frames > 0) {
        uint32_t const dataSize = (uint32_t)frames * 2;
        wav.reserve(44 + dataSize);
        auto u16 = [&](uint32_t v) { wav += (char)(v & 0xFF); wav += (char)((v >> 8) & 0xFF); };
        auto u32 = [&](uint32_t v) { u16(v & 0xFFFF); u16(v >> 16); };

        wav += "RIFF";
        u32(36 + dataSize);
        wav += "WAVEfmt ";
        u32(16);
        u16(1); // PCM
        u16(1); // mono
        u32(sampleRate);
        u32(sampleRate * 2);
        u16(2);
        u16(16);
        wav += "data";
        u32(dataSize);
        for (long i = 0; i < frames; ++i) {
            float const v = right != nullptr ? (left[i] + right[i]) * 0.5f : left[i];
            u16((uint16_t)(int16_t)(std::clamp(v, -1.0f, 1.0f) * 32767.0f));
        }
    }

    free(pcm);
    if (right != left) {
        free(right);
    }
    free(left);
    return wav;
}

bool OpenAIAPI::ShouldUploadOriginal(const std::string& audioPath, size_t wavSize) {
    if (wavSize == 0) {
        return true;
    }
    // The formats OpenAI's transcription endpoint accepts.
    static const std::set<std::string> accepted = { ".flac", ".m4a", ".mp3", ".mp4", ".mpeg", ".mpga", ".ogg", ".wav", ".webm" };
    std::filesystem::path const path(audioPath);
    if (accepted.count(Lower(path.extension().string())) == 0) {
        return false;
    }
    std::error_code ec;
    auto const size = std::filesystem::file_size(path, ec);
    return !ec && size > 0 && size < wavSize;
}

aiBase::AILyricTrack OpenAIAPI::ParseTranscription(long httpCode, const std::string& response) {
    AILyricTrack ret;
    std::string const status = "HTTP " + std::to_string(httpCode);

    nlohmann::json const root = nlohmann::json::parse(response, nullptr, false);
    if (!root.is_object()) {
        ret.error = "The server sent an answer that could not be read (" + status + ").";
        return ret;
    }

    if (httpCode >= 400 || (root.contains("error") && !root["error"].is_null())) {
        // OpenAI sends { "error": { "message": "..." } }; other servers a plain string, or "detail".
        for (auto const* key : { "error", "detail", "message" }) {
            if (!root.contains(key)) {
                continue;
            }
            // FastAPI validation errors are { "detail": [ { "msg": "..." } ] }.
            auto const& value = root[key];
            auto const& e = value.is_array() && !value.empty() ? value.front() : value;
            if (e.is_string()) {
                ret.error = e.get<std::string>();
            } else if (e.is_object() && e.contains("message") && e["message"].is_string()) {
                ret.error = e["message"].get<std::string>();
            } else if (e.is_object() && e.contains("msg") && e["msg"].is_string()) {
                ret.error = e["msg"].get<std::string>();
            }
            if (!ret.error.empty()) {
                return ret;
            }
        }
        ret.error = "The server refused the request (" + status + ").";
        return ret;
    }

    auto addWords = [&ret](const nlohmann::json& words) {
        for (auto const& w : words) {
            if (!w.is_object() || !w.contains("word") || !w["word"].is_string() ||
                !w.contains("start") || !w["start"].is_number() || !w.contains("end") || !w["end"].is_number()) {
                continue;
            }
            AILyric lyric;
            lyric.word = w["word"].get<std::string>();
            lyric.startMS = static_cast<int>(w["start"].get<double>() * 1000);
            lyric.endMS = static_cast<int>(w["end"].get<double>() * 1000);
            ret.lyrics.push_back(lyric);
        }
    };

    bool const hasWords = root.contains("words") && root["words"].is_array();
    bool const hasSegments = root.contains("segments") && root["segments"].is_array();
    if (hasWords) {
        addWords(root["words"]);
    }
    if (ret.lyrics.empty() && hasSegments) {
        for (auto const& segment : root["segments"]) {
            if (segment.is_object() && segment.contains("words") && segment["words"].is_array()) {
                addWords(segment["words"]);
            }
        }
    }
    if (!ret.lyrics.empty()) {
        return ret;
    }

    // Nothing sung is not an error, but text without word times is.
    bool nothingSung = false;
    if (root.contains("text") && root["text"].is_string()) {
        auto const text = root["text"].get<std::string>();
        nothingSung = std::all_of(text.begin(), text.end(), [](unsigned char ch) { return std::isspace(ch); });
    } else {
        nothingSung = (hasWords || hasSegments) && (!hasWords || root["words"].empty()) && (!hasSegments || root["segments"].empty());
    }
    if (nothingSung) {
        return ret;
    }

    ret.error = "The model did not return the time of each word. Choose a transcription model that supports word timestamps.";
    return ret;
}

//https://api.openai.com/v1/audio/transcriptions
aiBase::AILyricTrack OpenAIAPI::GenerateLyricTrack(const std::string& audioPath) const {
    AILyricTrack ret;
    if (token.empty() && RequiresToken()) {
        ret.error = "You must set a " + GetLLMName() + " Bearer Token in the Preferences on the Services Panel";
        return ret;
    }

    std::string const wav = MakeSpeechWav(audioPath);

    CURL* curl;
    CURLcode res;
    std::string readBuffer;

    curl_global_init(CURL_GLOBAL_ALL);
    curl = curl_easy_init();

    if (curl) {
        curl_mime* form = curl_mime_init(curl);

        // 1. Add file
        curl_mimepart* field = curl_mime_addpart(form);
        curl_mime_name(field, "file");
        if (ShouldUploadOriginal(audioPath, wav.size())) {
            curl_mime_filedata(field, audioPath.c_str());
        } else {
            curl_mime_data(field, wav.data(), wav.size());
            curl_mime_filename(field, "audio.wav");
            curl_mime_type(field, "audio/wav");
        }

        // 2. Specify model
        field = curl_mime_addpart(form);
        curl_mime_name(field, "model");
        curl_mime_data(field, transcribe_model.c_str(), CURL_ZERO_TERMINATED);

        // 3. Set format to verbose_json to get timestamps
        field = curl_mime_addpart(form);
        curl_mime_name(field, "response_format");
        curl_mime_data(field, "verbose_json", CURL_ZERO_TERMINATED);

        // 4. Request word-level timestamps
        field = curl_mime_addpart(form);
        curl_mime_name(field, "timestamp_granularities[]");
        curl_mime_data(field, "word", CURL_ZERO_TERMINATED);

        struct curl_slist* headerlist = nullptr;
        if (!token.empty()) {
            std::string const authHeader = "Authorization: Bearer " + token;
            headerlist = curl_slist_append(headerlist, authHeader.c_str());
        }

        std::string full_url = base_url + transcriptions_url;

        curl_easy_setopt(curl, CURLOPT_URL, full_url.c_str());
        curl_easy_setopt(curl, CURLOPT_TIMEOUT, 600L);
        curl_easy_setopt(curl, CURLOPT_MIMEPOST, form);
        curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headerlist);
        curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, WriteCallback);
        curl_easy_setopt(curl, CURLOPT_WRITEDATA, &readBuffer);

        res = curl_easy_perform(curl);

        if (res == CURLE_OK) {
            spdlog::debug("OpenAI transcription response: {}", readBuffer);
            long httpCode = 0;
            curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &httpCode);
            ret = ParseTranscription(httpCode, readBuffer);
        } else {
            ret.error = "curl_easy_perform() failed: " + std::string(curl_easy_strerror(res));
        }

        curl_easy_cleanup(curl);
        curl_mime_free(form);
        curl_slist_free_all(headerlist);
    }
    curl_global_cleanup();

    return ret;
}
