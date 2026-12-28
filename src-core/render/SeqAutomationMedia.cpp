/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

// Automation commands: Embedded media.

#include "SeqAutomationInternal.h"

#include <algorithm>
#include <string_view>
#include <unordered_map>

#include "CommandExecutor.h"
#include "Effect.h"
#include "EffectLayer.h"
#include "SequenceCommands.h"
#include "SequenceElements.h"
#include "SequenceFaces.h"
#include "SequenceMedia.h"
#include "SequenceMediaCommands.h"
#include "utils/Base64.h"
#include "utils/xlImage.h"

#include <nlohmann/json.hpp>

namespace SeqAuto {

namespace {

using nlohmann::json;

constexpr size_t kMaxMediaBytes = 32u * 1024u * 1024u;
constexpr int kMaxImageSide = 8192;
constexpr long long kMaxImagePixels = kMaxAnimatedImagePixels;

bool IsEmbeddableNamed(MediaType t) {
    return t == MediaType::Image || t == MediaType::SVG || t == MediaType::Shader || t == MediaType::TextFile;
}

const char* TypeName(MediaType t) {
    switch (t) {
    case MediaType::Image: return "image";
    case MediaType::SVG: return "svg";
    case MediaType::Shader: return "shader";
    case MediaType::TextFile: return "text";
    case MediaType::BinaryFile: return "binary";
    case MediaType::Video: return "video";
    case MediaType::Audio: return "audio";
    }
    return "unknown";
}

bool TypeFromName(const std::string& n, MediaType& out) {
    for (MediaType t : { MediaType::Image, MediaType::SVG, MediaType::Shader, MediaType::TextFile,
                         MediaType::BinaryFile, MediaType::Video, MediaType::Audio }) {
        if (n == TypeName(t)) {
            out = t;
            return true;
        }
    }
    return false;
}

json UidList(ISeqAutomationHost& host, const std::string& key) {
    json uids = json::array();
    for (Effect* e : EffectsReferencingMedia(Seq(host), key)) {
        uids.push_back(UidString(e->GetUid()));
    }
    return uids;
}

json EntryJson(ISeqAutomationHost& host, const std::string& key, const MediaEntryState& st) {
    json j{ { "name", key }, { "type", TypeName(st.type) }, { "embedded", st.embedded } };
    if (st.embedded) {
        size_t b64 = st.data ? st.data->size() : 0;
        j["bytes"] = b64 / 4 * 3;
    }
    if (st.type == MediaType::Image && st.embedded) {
        if (auto img = Seq(host).GetSequenceMedia().GetImage(key)) {
            j["width"] = img->GetImageWidth();
            j["height"] = img->GetImageHeight();
            j["frames"] = img->GetImageCount();
        }
    }
    return j;
}

SeqAutomationResult ListMedia(ISeqAutomationHost& host, const json& args) {
    std::string err;
    const std::string typeName = StringOr(args, "type", "", err);
    if (!err.empty()) return BadArgs(err);
    std::optional<MediaType> only;
    if (!typeName.empty()) {
        MediaType t;
        if (!TypeFromName(typeName, t)) return BadArgs("Unknown media type '" + typeName + "'.");
        only = t;
    }
    SequenceMedia& media = Seq(host).GetSequenceMedia();
    const auto paths = media.GetAllMediaPaths();
    // One walk over the effects for all entries: a big sequence has tens of thousands.
    std::unordered_map<std::string_view, json> usedBy;
    for (const auto& [key, type] : paths) {
        if (!key.empty()) usedBy.emplace(key, json::array());
    }
    Seq(host).ForEachModelEffectLayer([&](EffectLayer* layer, const std::string&) {
        for (int k = 0; k < layer->GetEffectCount(); ++k) {
            Effect* e = layer->GetEffect(k);
            std::vector<json*> added;
            for (const auto& kv : e->GetSettings()) {
                auto it = usedBy.find(static_cast<const std::string&>(kv.second));
                if (it == usedBy.end() || std::find(added.begin(), added.end(), &it->second) != added.end()) continue;
                added.push_back(&it->second);
                it->second.push_back(UidString(e->GetUid()));
            }
        }
    });
    json list = json::array();
    for (const auto& [key, type] : paths) {
        if (only && type != *only) continue;
        auto st = media.GetEntryState(key);
        if (!st) continue;
        json j = EntryJson(host, key, *st);
        auto used = usedBy.find(key);
        j["usedBy"] = used != usedBy.end() ? used->second : json::array();
        list.push_back(std::move(j));
    }
    return Ok({ { "media", list }, { "count", list.size() } });
}

// A later Extract writes embedded media out under its name, so a name that
// leaves the show folder would let a caller choose where xLights writes.
SeqAutomationResult PutMedia(ISeqAutomationHost& host, const json& args) {
    std::string err;
    const std::string name = StringOr(args, "name", "", err);
    const std::string data = StringOr(args, "data", "", err);
    const std::string typeName = StringOr(args, "type", "image", err);
    const bool replace = BoolOr(args, "replace", false, err);
    if (!err.empty()) return BadArgs(err);
    if (name.empty()) return BadArgs("'name' is required: the name the effect settings will use to refer to the media.");
    if (name.size() > 512 || name.find_first_of(std::string("\0\n\r", 3)) != std::string::npos) return BadArgs("'name' is not a usable media name.");
    if (!PathStaysInShow(name) && !CallerMayUseFiles(host)) {
        return BadArgs("'name' must be a relative name inside the show folder (no leading /, drive letter or ..).");
    }
    if (data.empty()) return BadArgs("'data' is required: the file's bytes, base64 encoded.");
    MediaType type;
    if (!TypeFromName(typeName, type) || !IsEmbeddableNamed(type)) {
        return BadArgs("'type' must be image, svg, shader or text.");
    }
    if (data.size() / 4 * 3 > kMaxMediaBytes + 3) {
        return Error(413, "Media is limited to 32 MB.");
    }
    std::vector<uint8_t> bytes = Base64::Decode(data);
    if (bytes.empty()) return BadArgs("'data' is not valid base64.");
    if (bytes.size() > kMaxMediaBytes) return Error(413, "Media is limited to 32 MB.");
    if (type == MediaType::Image) {
        // A small file can decode to gigabytes, and the decode happens here and again on embedding.
        int w = 0, h = 0, frames = 0;
        if (!xlImage::ProbeMemory(bytes.data(), bytes.size(), w, h, frames)) return BadArgs("'data' is not an image xLights can read (PNG, JPEG, GIF...).");
        if (w > kMaxImageSide || h > kMaxImageSide || (long long)w * h * frames > kMaxImagePixels) {
            return Error(413, "That image is too large (" + std::to_string(w) + "x" + std::to_string(h) +
                                  (frames > 1 ? ", " + std::to_string(frames) + " frames" : std::string()) +
                                  "); the limit is 8192 pixels a side and 64 million pixels in all (frames included).");
        }
        xlImage img;
        if (!img.LoadFromMemory(bytes.data(), bytes.size())) return BadArgs("'data' is not an image xLights can read (PNG, JPEG, GIF...).");
    } else {
        const std::string text(bytes.begin(), bytes.end());
        if (text.find('\0') != std::string::npos) return BadArgs("'data' for a " + typeName + " must be text.");
        if (type == MediaType::SVG && text.find("<svg") == std::string::npos) return BadArgs("'data' is not an SVG document.");
    }
    SequenceElements& seq = Seq(host);
    auto cur = seq.GetSequenceMedia().GetEntryState(name);
    if (cur) {
        if (!replace) return Refused("'" + name + "' already exists; pass replace:true to overwrite it.");
        if (cur->type != type) return Refused("'" + name + "' is a " + TypeName(cur->type) + "; it can't be replaced by a " + typeName + ".");
        if (!cur->embedded && !CallerMayUseFiles(host)) {
            return Refused("'" + name + "' refers to a file on disk; only a program on this computer may replace it.");
        }
    }
    auto state = MediaEntryState::EmbeddedBytes(name, type, bytes);
    if (!state) return BadArgs("That media can't be embedded.");
    return RunEdit(host, LabelOr(args, cur ? "Replace Media" : "Add Media"), false, [&]() -> SeqAutomationResult {
        if (!SeqMediaEdits::Put(seq, std::move(*state), "Put Media")) return Error(500, "The media could not be stored.");
        auto st = seq.GetSequenceMedia().GetEntryState(name);
        if (!st) return Error(500, "The media could not be stored.");
        json body = EntryJson(host, name, *st);
        body["replaced"] = cur.has_value();
        return Ok(body);
    });
}

SeqAutomationResult RenameMedia(ISeqAutomationHost& host, const json& args) {
    std::string err;
    const std::string from = StringOr(args, "from", "", err);
    const std::string to = StringOr(args, "to", "", err);
    if (!err.empty()) return BadArgs(err);
    if (from.empty() || to.empty()) return BadArgs("'from' and 'to' are required.");
    if (from == to) return BadArgs("'from' and 'to' are the same.");
    if (to.size() > 512 || to.find_first_of(std::string("\0\n\r", 3)) != std::string::npos) return BadArgs("'to' is not a usable media name.");
    if (!PathStaysInShow(to) && !CallerMayUseFiles(host)) {
        return BadArgs("'to' must be a relative name inside the show folder (no leading /, drive letter or ..).");
    }
    SequenceElements& seq = Seq(host);
    auto cur = seq.GetSequenceMedia().GetEntryState(from);
    if (!cur) return NotFound("No media named '" + from + "'.");
    if (!cur->embedded) return Refused("'" + from + "' is a file on disk, not embedded; only embedded media can be renamed.");
    if (seq.GetSequenceMedia().HasMedia(to)) return Refused("'" + to + "' already exists.");
    const size_t users = EffectsReferencingMedia(seq, from).size();
    const int faceRefs = seq.GetSequenceFaces().CountImageReferences(from); // the rename repoints these too
    return RunEdit(host, LabelOr(args, "Rename Media"), false, [&]() -> SeqAutomationResult {
        if (!SeqMediaEdits::Rename(seq, from, to, false, "Rename Media")) return Error(500, "The media could not be renamed.");
        return Ok({ { "name", to }, { "effectsUpdated", users }, { "facesUpdated", faceRefs } });
    });
}

SeqAutomationResult RemoveMedia(ISeqAutomationHost& host, const json& args) {
    std::string err;
    const std::string name = StringOr(args, "name", "", err);
    const bool force = BoolOr(args, "force", false, err);
    if (!err.empty()) return BadArgs(err);
    if (name.empty()) return BadArgs("'name' is required.");
    SequenceElements& seq = Seq(host);
    if (!seq.GetSequenceMedia().HasMedia(name)) return NotFound("No media named '" + name + "'.");
    json users = UidList(host, name);
    const int faceRefs = seq.GetSequenceFaces().CountImageReferences(name);
    if ((!users.empty() || faceRefs > 0) && !force) {
        std::string used;
        if (!users.empty()) used = std::to_string(users.size()) + " effect(s)";
        if (faceRefs > 0) used += (used.empty() ? "" : " and ") + std::to_string(faceRefs) + " sequence face image(s)";
        SeqAutomationResult r = Refused("'" + name + "' is used by " + used + "; pass force:true to remove it anyway.");
        r.body["usedBy"] = users;
        r.body["usedByFaces"] = faceRefs;
        return r;
    }
    return RunEdit(host, LabelOr(args, "Remove Media"), false, [&]() -> SeqAutomationResult {
        if (!SeqMediaEdits::Remove(seq, name, "Remove Media")) return Error(500, "The media could not be removed.");
        return Ok({ { "name", name }, { "wasUsedBy", users }, { "faceImagesUsing", faceRefs } });
    });
}

json Str(const char* desc) { return { { "type", "string" }, { "description", desc } }; }
json Bool(const char* desc) { return { { "type", "boolean" }, { "description", desc } }; }

} // namespace

void RegisterMediaCommands(std::vector<SeqAutomationCommand>& out) {
    {
        SeqAutomationCommand c;
        c.name = "listSequenceMedia";
        c.description = "Lists every media entry of the open sequence (images, SVGs, shaders, text, video...): the name effect settings use, "
                        "type, whether it is embedded in the sequence or a file on disk, embedded size and image dimensions, and the uids of "
                        "the effects that use it.";
        c.inputSchema = { { "type", "object" }, { "properties", { { "type", Str("Only this type: image, svg, shader, text, binary, video or audio.") } } } };
        c.handler = ListMedia;
        c.needsSequence = true;
        out.push_back(std::move(c));
    }
    {
        SeqAutomationCommand c;
        c.name = "putSequenceMedia";
        c.description = "Embeds a file (default an image, at most 8192 pixels a side and 64 million pixels in all) in the open sequence from base64 bytes (up to 32 MB) so effects can use it, e.g. as a "
                        "Pictures effect's filename. Returns the stored name to put in the effect setting. Fails if the name exists unless replace is true. One undo step.";
        c.inputSchema = { { "type", "object" },
                          { "properties", { { "name", Str("Name to store it under; effect settings refer to the media by this exact text, e.g. 'logo.png'.") },
                                            { "data", Str("The file's bytes, base64 encoded.") },
                                            { "type", Str("image (default), svg, shader or text.") },
                                            { "replace", Bool("Overwrite an existing entry of the same name and type.") },
                                            { "label", Str("Undo label.") } } },
                          { "required", json::array({ "name", "data" }) } };
        c.handler = PutMedia;
        c.edits = true;
        out.push_back(std::move(c));
    }
    {
        SeqAutomationCommand c;
        c.name = "renameSequenceMedia";
        c.description = "Renames an embedded media entry and rewrites every effect setting that referred to the old name. One undo step.";
        c.inputSchema = { { "type", "object" },
                          { "properties", { { "from", Str("Current name.") }, { "to", Str("New name; must not exist.") }, { "label", Str("Undo label.") } } },
                          { "required", json::array({ "from", "to" }) } };
        c.handler = RenameMedia;
        c.edits = true;
        out.push_back(std::move(c));
    }
    {
        SeqAutomationCommand c;
        c.name = "removeSequenceMedia";
        c.description = "Removes a media entry from the open sequence. Refused while effects or sequence faces still use it unless force is true "
                        "(those effects are then left pointing at a missing file). One undo step.";
        c.inputSchema = { { "type", "object" },
                          { "properties", { { "name", Str("Media name as listed by listSequenceMedia.") },
                                            { "force", Bool("Remove even if effects use it.") },
                                            { "label", Str("Undo label.") } } },
                          { "required", json::array({ "name" }) } };
        c.handler = RemoveMedia;
        c.edits = true;
        out.push_back(std::move(c));
    }
}

} // namespace SeqAuto
