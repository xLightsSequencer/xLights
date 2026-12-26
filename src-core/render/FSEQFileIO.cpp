/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "render/FSEQFileIO.h"

#include "render/SequenceData.h"
#include "render/SequenceElements.h"
#include "render/Element.h"
#include "render/Effect.h"
#include "render/EffectLayer.h"
#include "render/RenderContext.h"
#include "models/Model.h"
#include "models/ModelGroup.h"
#include "models/SubModel.h"
#include "utils/UtilFunctions.h"
#include "utils/ExternalHooks.h"

#include <spdlog/spdlog.h>
#include <zstd.h>

#include <climits>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <optional>
#include <utility>

namespace {

// zstd-compress a byte buffer at level 3 (matches FileConverter's XR/XN/XS
// embedding). Single-shot, no worker pool — byte-identical to the desktop
// writer, which never sets ZSTD_c_nbWorkers.
std::vector<uint8_t> zstdCompress(const uint8_t* src, size_t len) {
    std::vector<uint8_t> out;
    if (src == nullptr || len == 0) return out;
    const size_t bound = ZSTD_compressBound(len);
    out.resize(bound);
    ZSTD_CStream* cctx = ZSTD_createCStream();
    ZSTD_initCStream(cctx, 3);
    ZSTD_outBuffer output{ out.data(), bound, 0 };
    ZSTD_inBuffer input{ src, len, 0 };
    ZSTD_compressStream2(cctx, &output, &input, ZSTD_e_end);
    ZSTD_freeCStream(cctx);
    out.resize(output.pos);
    return out;
}

std::vector<uint8_t> zstdCompressFile(const std::string& path) {
    std::ifstream ifs(path, std::ios::binary | std::ios::ate);
    if (!ifs.is_open()) return {};
    const std::streampos fileSize = ifs.tellg();
    if (fileSize <= 0) return {};
    ifs.seekg(0, std::ios::beg);
    std::vector<uint8_t> buf(static_cast<size_t>(fileSize));
    ifs.read(reinterpret_cast<char*>(buf.data()), fileSize);
    return zstdCompress(buf.data(), buf.size());
}

// Collect each model's [firstChannel, chanCount], expanding ModelGroups to their
// members.  A group's submodels count as their whole parent model: ranges per
// submodel leave a gap at every unused node between them, and enough of those
// gaps overflow the 255 ranges a header holds.
void addModelRanges(Model* m, std::map<uint32_t, uint32_t>& ranges) {
    if (m == nullptr) return;
    if (ModelGroup* grp = dynamic_cast<ModelGroup*>(m)) {
        for (auto* m2 : grp->Models()) {
            addModelRanges(m2, ranges);
        }
    } else if (SubModel* sm = dynamic_cast<SubModel*>(m)) {
        addModelRanges(sm->GetParent(), ranges);
    } else {
        uint32_t cur = ranges[m->GetFirstChannel()];
        ranges[m->GetFirstChannel()] = std::max(m->GetChanCount(), cur);
    }
}

// Merge [firstChannel -> chanCount] entries into sorted, non-overlapping ranges.
std::vector<std::pair<uint32_t, uint32_t>> mergeRanges(const std::map<uint32_t, uint32_t>& ranges) {
    std::vector<std::pair<uint32_t, uint32_t>> result;
    const uint32_t gapEliminate = 0;
    std::pair<uint32_t, uint32_t> cur(INT_MAX, INT_MAX);
    for (auto& a : ranges) {
        if (a.second == 0) continue;
        if (cur.first == INT_MAX) {
            cur.first = a.first;
            cur.second = a.second;
        } else if (a.first <= (cur.first + cur.second + gapEliminate)) {
            uint32_t maxEnd = std::max(cur.first + cur.second - 1, a.first + a.second - 1);
            cur.second = maxEnd - cur.first + 1;
        } else {
            result.push_back(cur);
            cur.first = a.first;
            cur.second = a.second;
        }
    }
    if (cur.first != INT_MAX) {
        result.push_back(cur);
    }
    return result;
}

// Build an FPP Commands ('FC') / FPP Effects ('FE') variable header from a
// timing track. Port of the desktop / iPad BuildFppCommandHeader.
std::optional<FSEQFile::VariableHeader> buildFppCommandHeader(TimingElement* te, int stepTime) {
    std::map<std::string, std::vector<std::pair<uint32_t, uint32_t>>> commands;
    for (int l = 0; l < (int)te->GetEffectLayerCount(); ++l) {
        EffectLayer* layer = te->GetEffectLayer(l);
        if (!layer) continue;
        for (auto& eff : layer->GetAllEffects()) {
            if (!eff) continue;
            // An unlabelled timing mark names no command preset, so it cannot
            // trigger anything on the player - don't write it out.
            const std::string& name = eff->GetEffectName();
            if (name.empty()) continue;
            commands[name].push_back(
                std::make_pair(eff->GetStartTimeMS(), eff->GetEndTimeMS()));
        }
    }
    if (commands.empty()) {
        // nothing on this track names a preset - no header worth writing
        return std::nullopt;
    }

    int totalLen = 5; // 1 byte ver, 4 byte count
    const std::string fppInstances; // null-terminated host list, currently empty
    totalLen += fppInstances.size() + 1;
    for (auto& a : commands) {
        totalLen += a.first.length() + 1 + 4;
        totalLen += a.second.size() * 8;
    }

    FSEQFile::VariableHeader header;
    header.extendedData = true;
    header.code[0] = 'F';
    header.code[1] = (te->GetSubType() == "FPP Effects") ? 'E' : 'C';
    header.data.resize(totalLen);

    uint8_t* data = &header.data[0];
    data[0] = 1;
    uint32_t* t2 = reinterpret_cast<uint32_t*>(&data[1]);
    *t2 = static_cast<uint32_t>(commands.size());
    std::memcpy(&data[5], fppInstances.c_str(), fppInstances.size() + 1);
    data += 6 + fppInstances.size();
    for (auto& a : commands) {
        const std::string& c = a.first;
        uint32_t count = static_cast<uint32_t>(a.second.size());
        std::memcpy(data, c.c_str(), c.length() + 1);
        data += c.length() + 1;
        uint32_t* t = reinterpret_cast<uint32_t*>(data);
        *t = count;
        data += 4;
        ++t;
        for (size_t x = 0; x < count; ++x) {
            uint32_t sframe = stepTime ? a.second[x].first / stepTime : 0;
            uint32_t eframe = stepTime ? a.second[x].second / stepTime : 0;
            *t = sframe; ++t;
            *t = eframe; ++t;
        }
        data += count * 8;
    }
    return header;
}

} // namespace

namespace FSEQFileIO {

std::vector<std::pair<uint32_t, uint32_t>> ComputeSparseRanges(SequenceElements& elements,
                                                               RenderContext& ctx) {
    std::map<uint32_t, uint32_t> ranges;
    const int numElements = elements.GetElementCount();
    for (int i = 0; i < numElements; ++i) {
        Element* element = elements.GetElement(i);
        if (element != nullptr && element->GetType() == ElementType::ELEMENT_TYPE_MODEL) {
            addModelRanges(ctx.GetModel(element->GetModelName()), ranges);
        }
    }

    return mergeRanges(ranges);
}

std::vector<std::pair<uint32_t, uint32_t>> ComputeModelSparseRanges(Model* model) {
    std::map<uint32_t, uint32_t> ranges;
    addModelRanges(model, ranges);
    return mergeRanges(ranges);
}

static bool WriteContents(FSEQFile* file,
                          const std::string& path,
                          SequenceData& seqData,
                          SequenceElements* elements,
                          RenderContext* ctx,
                          const WriteOptions& options) {
    if (options.version >= 2) {
        file->enableMinorVersionFeatures(3);
    }
    const long channelCount = options.isEffectSeq ? (long)seqData.NumChannels()
                                                  : roundTo4((long)seqData.NumChannels());
    file->setChannelCount((int)channelCount);
    file->setStepTime(seqData.FrameTime());
    const uint32_t startFrame = std::min(options.startFrame, static_cast<uint32_t>(seqData.NumFrames()));
    const uint32_t endFrame = std::min(options.endFrame, static_cast<uint32_t>(seqData.NumFrames()));
    if (endFrame <= startFrame) {
        spdlog::warn("FSEQFileIO::Write: empty frame window [{}, {}) for {}", startFrame, endFrame, path);
        return false;
    }
    file->setNumFrames(endFrame - startFrame);

    if (!options.mediaFile.empty()) {
        FSEQFile::VariableHeader mf;
        mf.code[0] = 'm';
        mf.code[1] = 'f';
        mf.data.assign(options.mediaFile.begin(), options.mediaFile.end());
        mf.data.push_back('\0');
        file->addVariableHeader(mf);
    }
    {
        FSEQFile::VariableHeader sp;
        sp.code[0] = 's';
        sp.code[1] = 'p';
        sp.data.assign(options.source.begin(), options.source.end());
        sp.data.push_back('\0');
        file->addVariableHeader(sp);
    }

    if (options.version >= 2 && !options.sparseRanges.empty()) {
        if (auto* v2 = dynamic_cast<V2FSEQFile*>(file)) {
            v2->m_sparseRanges = options.sparseRanges;
        }
    } else if (options.version >= 2 && options.sparse && elements != nullptr && ctx != nullptr) {
        if (auto* v2 = dynamic_cast<V2FSEQFile*>(file)) {
            for (auto& r : ComputeSparseRanges(*elements, *ctx)) {
                v2->m_sparseRanges.push_back(r);
            }
        }
    }

    if (options.isEffectSeq) {
        FSEQFile::VariableHeader es;
        es.code[0] = 'e';
        es.code[1] = 'S';
        es.data.push_back(1); // version/flag byte
        file->addVariableHeader(es);
    }

    if (options.version >= 2 && elements != nullptr) {
        for (int x = 0; x < elements->GetNumberOfTimingElements(); ++x) {
            TimingElement* te = elements->GetTimingElement(x);
            if (te == nullptr) continue;
            const std::string& sub = te->GetSubType();
            if (sub == "FPP Commands" || sub == "FPP Effects") {
                if (auto h = buildFppCommandHeader(te, seqData.FrameTime())) {
                    file->addVariableHeader(*h);
                }
            }
        }
    }

    for (auto& b : options.embedded) {
        std::vector<uint8_t> comp;
        if (!b.filePath.empty() && FileExists(b.filePath)) {
            comp = zstdCompressFile(b.filePath);
        }
        if (comp.empty() && !b.xml.empty()) {
            comp = zstdCompress(reinterpret_cast<const uint8_t*>(b.xml.data()), b.xml.size());
        }
        if (comp.empty()) continue;
        FSEQFile::VariableHeader h;
        h.extendedData = true;
        h.code[0] = b.code[0];
        h.code[1] = b.code[1];
        h.data = std::move(comp);
        file->addVariableHeader(h);
    }

    for (auto& h : options.extraHeaders) {
        file->addVariableHeader(h);
    }

    file->writeHeader();
    const uint32_t numFrames = endFrame - startFrame;
    for (uint32_t fr = startFrame; fr < endFrame; ++fr) {
        file->addFrame(fr - startFrame, &seqData[fr][0]);
    }
    file->finalize();
    if (file->writeFailed()) {
        spdlog::error("FSEQFileIO::Write: could not write {}", path);
        return false;
    }

    spdlog::info("FSEQFileIO::Write: wrote {} frames x {} channels to {}",
                 numFrames, seqData.NumChannels(), path);
    return true;
}

bool Write(const std::string& path,
           SequenceData& seqData,
           SequenceElements* elements,
           RenderContext* ctx,
           const WriteOptions& options) {
    if (path.empty()) return false;
    if (seqData.NumChannels() == 0 || seqData.NumFrames() == 0) {
        spdlog::warn("FSEQFileIO::Write: sequence data is empty (no render run yet?)");
        return false;
    }

    namespace fs = std::filesystem;
    std::error_code ec;
    fs::path target(path);
    if (fs::is_symlink(target, ec)) {
        // Replace the file, not the link to it.
        if (const fs::path real = fs::canonical(target, ec); !ec) target = real;
    }
    // Written beside the file it replaces, which stays as it is until the new one is complete.
    fs::path written = target;
    written += ".tmp";
    const auto create = [&options](const fs::path& p) {
        return std::unique_ptr<FSEQFile>(
            FSEQFile::createFSEQFile(p.string(), options.version, options.compression, options.compressionLevel));
    };
    auto file = create(written);
    if (!file) {
        // The folder may not take new files where this one may be written.
        written = target;
        file = create(written);
    }
    if (!file) {
        spdlog::error("FSEQFileIO::Write: createFSEQFile failed for {}", path);
        return false;
    }
    const bool complete = WriteContents(file.get(), path, seqData, elements, ctx, options);
    file.reset(); // closes it
    if (written == target) {
        return complete;
    }
    if (!complete) {
        fs::remove(written, ec);
        return false;
    }
    if (const auto old = fs::status(target, ec); !ec && fs::exists(old)) {
        fs::permissions(written, old.permissions(), ec);
    }
    fs::rename(written, target, ec);
    if (ec) {
        // Windows doesn't replace a file that another program is reading, but does write to it.
        spdlog::info("FSEQFileIO::Write: {} could not be replaced ({}), copying over it", path, ec.message());
        fs::copy_file(written, target, fs::copy_options::overwrite_existing, ec);
        if (ec) {
            spdlog::error("FSEQFileIO::Write: could not write {} ({}). The new file is {}", path, ec.message(), written.string());
            return false;
        }
        fs::remove(written, ec);
    }
    return true;
}

bool WriteModel(const std::string& path,
                SequenceData& seqData,
                Model* model,
                uint32_t startFrame,
                uint32_t endFrame,
                const std::string& mediaFile) {
    if (model == nullptr) return false;
    std::vector<std::pair<uint32_t, uint32_t>> ranges;
    const uint32_t numChannels = static_cast<uint32_t>(seqData.NumChannels());
    for (auto r : ComputeModelSparseRanges(model)) {
        if (r.first >= numChannels) continue;
        r.second = std::min(r.second, numChannels - r.first);
        ranges.push_back(r);
    }
    if (ranges.empty()) {
        // An empty range list would make Write emit every channel instead.
        spdlog::warn("FSEQFileIO::WriteModel: model {} has no channels inside the sequence data", model->GetName());
        return false;
    }
    WriteOptions options;
    options.sparseRanges = std::move(ranges);
    options.startFrame = startFrame;
    options.endFrame = endFrame;
    options.mediaFile = mediaFile;
    return Write(path, seqData, nullptr, nullptr, options);
}

bool ReadFrames(const std::string& path, SequenceData& seqData) {
    auto zero = [&seqData]() {
        if (!seqData.ZeroFileBackedBlocks()) {
            for (unsigned int f = 0; f < seqData.NumFrames(); ++f) {
                seqData[f].Zero();
            }
        }
        seqData.MarkChanged();
    };
    zero();
    if (path.empty()) {
        return false;
    }
    ObtainAccessToURL(path);
    if (!::FileExists(path)) {
        return false;
    }
    std::unique_ptr<FSEQFile> file(FSEQFile::openFSEQFile(path));
    if (!file) {
        spdlog::error("FSEQFileIO::ReadFrames: could not open {}", path);
        return false;
    }
    if (file->getNumFrames() != seqData.NumFrames() || file->getStepTime() != (int)seqData.FrameTime()) {
        spdlog::warn("FSEQFileIO::ReadFrames: {} has {} frames of {} ms, the sequence {} of {} ms", path,
                     file->getNumFrames(), file->getStepTime(), seqData.NumFrames(), seqData.FrameTime());
        return false;
    }
    if (const auto storage = seqData.StorageToWrite(0, seqData.NumFrames() - 1, true); !storage.Enough()) {
        spdlog::error("FSEQFileIO::ReadFrames: {} was not loaded, not enough free disk space. {}", path, storage.Text());
        return false;
    }
    file->setReadPattern(FSEQFile::ReadPattern::Bulk);
    file->prepareRead({ { 0, seqData.NumChannels() } }, 0);
    for (unsigned int f = 0; f < seqData.NumFrames(); ++f) {
        std::unique_ptr<FSEQFile::FrameData> frame(file->getFrame(f));
        if (!frame || !frame->readFrame(&seqData[f][0], seqData.NumChannels())) {
            spdlog::error("FSEQFileIO::ReadFrames: could not read frame {} of {}", f, path);
            zero();
            return false;
        }
    }
    if (file->readFailed()) {
        spdlog::error("FSEQFileIO::ReadFrames: some frames of {} could not be read", path);
        zero();
        return false;
    }
    seqData.MarkChanged();
    return true;
}

} // namespace FSEQFileIO
