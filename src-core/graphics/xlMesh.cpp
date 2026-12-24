

#define TINYOBJLOADER_IMPLEMENTATION
#define TINYOBJLOADER_USE_MAPBOX_EARCUT
#include "xlMesh.h"

#include <filesystem>
#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <future>
#include <thread>

#include "utils/ExternalHooks.h"
#include "UtilFunctions.h"
#include "../utils/xlImage.h"

#include <log.h>

namespace {
// tinyobj asserts or reads out of bounds on face indices that name a missing vertex
bool ObjFacesAreInRange(const std::string &file) {
    std::ifstream in(file);
    if (!in.is_open()) {
        return true;
    }
    long counts[3] = { 0, 0, 0 };
    std::string line;
    while (std::getline(in, line)) {
        size_t i = line.find_first_not_of(" \t");
        if (i == std::string::npos) {
            continue;
        }
        const char *p = line.c_str() + i;
        if (p[0] == 'v' && (p[1] == ' ' || p[1] == '\t')) {
            counts[0]++;
        } else if (p[0] == 'v' && p[1] == 't' && (p[2] == ' ' || p[2] == '\t')) {
            counts[1]++;
        } else if (p[0] == 'v' && p[1] == 'n' && (p[2] == ' ' || p[2] == '\t')) {
            counts[2]++;
        } else if ((p[0] == 'f' || p[0] == 'l' || p[0] == 'p') && (p[1] == ' ' || p[1] == '\t')) {
            p += 1;
            while (*p) {
                while (*p == ' ' || *p == '\t' || *p == '\r') {
                    p++;
                }
                if (!*p) {
                    break;
                }
                for (int k = 0; k < 3; k++) {
                    char *end = nullptr;
                    long v = std::strtol(p, &end, 10);
                    if (end != p) {
                        long a = v < 0 ? -v : v;
                        if (v == 0 || a > counts[k]) {
                            return false;
                        }
                    }
                    p = end;
                    if (*p == '/') {
                        p++;
                    } else {
                        break;
                    }
                }
                while (*p && *p != ' ' && *p != '\t') {
                    p++;
                }
            }
        }
    }
    return true;
}
}

xlMesh::xlMesh(xlGraphicsContext *ctx, const std::string &f) : filename(f), graphicsContext(ctx) {

    objectsLoaded = false;
    std::filesystem::path fp(filename);
    std::string dirPath = fp.parent_path().string();

    if (!ObjFacesAreInRange(filename)) {
        spdlog::error("Mesh {} has faces that reference missing vertices", filename);
        return;
    }

    tinyobj::ObjReaderConfig reader_config;
    reader_config.triangulate = true;
    reader_config.mtl_search_path = dirPath;  // Path to material files

    if (!objects.ParseFromFile(filename, reader_config)) {
        if (!objects.Error().empty()) {
            spdlog::error("TinyObjReader: {}", objects.Error().c_str());
            return;
        }
    }
    if (!objects.Warning().empty()) {
        spdlog::warn("TinyObjReader: {}", objects.Warning().c_str());
    }
    objectsLoaded = true;


    materials.resize(objects.GetMaterials().size());
    int idx = 0;
    for (auto &m : objects.GetMaterials()) {
        float dissolve = m.dissolve * 255.0f;
        float red = m.diffuse[0] * 255.0f;
        float green = m.diffuse[1] * 255.0f;
        float blue = m.diffuse[2] * 255.0f;
        materials[idx].name = m.name;
        materials[idx].color.Set((uint8_t)red, (uint8_t)green, (uint8_t)blue, (uint8_t)dissolve);
        if (m.diffuse_texname != "") {
            std::string texName = m.diffuse_texname;
            if (!FileExists(texName)) {
                texName = dirPath + "/" + m.diffuse_texname;
            }
            if (!FileExists(texName)) {
                texName = m.diffuse_texname;
                size_t slashPos = texName.find_last_of('/');
                if (slashPos != std::string::npos) {
                    texName = texName.substr(slashPos + 1);
                }
                texName = dirPath + "/" + texName;
            }
            if (FileExists(texName)) {
                ObtainAccessToURL(texName);
                xlImage image;
                if (image.LoadFromFile(texName)) {
                    image = image.Mirror(false);
                    materials[idx].texture = ctx->createTexture(image, m.diffuse_texname, true);
                }
            }
        }
        materials[idx].origColor = materials[idx].color;
        idx++;
    }
    
    xMin = 9999999;
    yMin = 9999999;
    zMin = 9999999;
    xMax = -9999999;
    yMax = -9999999;
    zMax = -9999999;
    auto &vertices = objects.GetAttrib().vertices;
    for (int x = 0; x < (int)vertices.size(); x += 3) {
        xMin = std::min(vertices[x], xMin);
        xMax = std::max(vertices[x], xMax);
        yMin = std::min(vertices[x + 1], yMin);
        yMax = std::max(vertices[x + 1], yMax);
        zMin = std::min(vertices[x + 2], zMin);
        zMax = std::max(vertices[x + 2], zMax);
    }
}

xlMesh::~xlMesh() {
}


void xlMesh::SetMaterialColor(const std::string materialName, const xlColor *c) {
    for (auto &m : materials) {
        if (m.name == materialName) {
            if (c) {
                m.color = *c;
                m.forceColor = true;
                materialsNeedResyncing = true;
            } else {
                m.forceColor = false;
                m.color = m.origColor;
                materialsNeedResyncing = true;
            }
        }
    }
}

// this list should contain 0 or more .mtl files ... if it just contains 2 and one does not end in mtl then it is likely a space in the mtl file name
bool xlMesh::InvalidMaterialsList(const std::vector<std::string>& materialFiles)
{
    if (materialFiles.size() == 2) {
        for (const auto& it : materialFiles) {
            if (!EndsWith(Lower(it), ".mtl")) {
                return true;
            }
        }
    }
    return false;
}

std::vector<std::string> xlMesh::GetMaterialFilenamesFromOBJ(const std::string &obj, bool strict) {
    std::vector<std::string> ret;

    std::ifstream input(obj);
    for (std::string line; std::getline(input, line);) {
        if (line.rfind("mtllib ", 0) == 0) {
            line = line.substr(7);
            auto idx = line.find(' ');
            while (strict && idx != std::string::npos) {
                std::string f = line.substr(0, idx);
                ret.push_back(f);
                line = line.substr(idx + 1);
                idx = line.find(' ');
            }
            if (line != "") {
                ret.push_back(line);
            }
        }
    }
    return ret;
}

std::vector<std::string> xlMesh::GetTextureFilenamesFromMTL(const std::string& mtl, bool strict) {
    std::vector<std::string> ret;

    std::ifstream input(mtl);
    for (std::string line; std::getline(input, line);) {
        if (line.rfind("map_Kd ", 0) == 0) {
            line = line.substr(7);
            auto idx = line.find(' ');
            while (strict && idx != std::string::npos) {
                std::string f = line.substr(0, idx);
                ret.push_back(f);
                line = line.substr(idx + 1);
                idx = line.find(' ');
            }
            if (line != "") {
                ret.push_back(line);
            }
        }
    }
    return ret;
}

void xlMesh::FixMaterialFilenamesInOBJ(const std::string &obj) {
    // Without a backup the truncating rewrite below would destroy the user's
    // model, so a failed copy has to abort the whole fixup rather than throw
    // (copying beside an iCloud document returns EPERM under the sandbox).
    std::error_code ec;
    std::filesystem::copy(obj, obj + ".bak", std::filesystem::copy_options::overwrite_existing, ec);
    if (ec) {
        spdlog::error("xlMesh: could not back up '{}' before fixing material filenames: {}", obj, ec.message());
        return;
    }

    std::filesystem::path path(obj);

    std::ifstream input(obj + ".bak");
    std::ofstream output(obj, std::ofstream::out | std::ofstream::trunc);
    for (std::string line; std::getline(input, line); ) {
        if (line.rfind("mtllib ", 0) == 0) {
            output << "mtllib ";
            line = line.substr(7);
            size_t idx = line.find(' ');
            if (idx != std::string::npos) {
                std::filesystem::path mtlpath(path);
                mtlpath.replace_filename(line);
                if (std::filesystem::exists(mtlpath)) {
                    std::replace(line.begin(), line.end(), ' ', '_');
                    std::filesystem::path nmtlpath(path);
                    nmtlpath.replace_filename(line);
                    std::error_code mtlEc;
                    std::filesystem::copy(mtlpath, nmtlpath, std::filesystem::copy_options::overwrite_existing, mtlEc);
                    output << line << "\n";
                } else {
                    output << line << "\n";
                }
            } else {
                output << line << "\n";
            }
        } else {
            output << line << "\n";
        }
    }
}

namespace {
enum PrefetchState : int { PREFETCH_PENDING, PREFETCH_READY, PREFETCH_FAILED };

// Each FileExists here waits for an iCloud download if the file is evicted.
// The candidates mirror what xlMesh's constructor and MeshObject look for.
bool prefetchMeshFiles(const std::string& objFile) {
    if (!FileExists(objFile)) {
        return false;
    }
    std::filesystem::path dir = std::filesystem::path(objFile).parent_path();
    std::vector<std::string> mtls = xlMesh::GetMaterialFilenamesFromOBJ(objFile);
    if (mtls.empty() || xlMesh::InvalidMaterialsList(mtls)) {
        mtls = xlMesh::GetMaterialFilenamesFromOBJ(objFile, false);
    }
    mtls.push_back(std::filesystem::path(objFile).replace_extension(".mtl").filename().string());
    for (const auto& m : mtls) {
        std::string mtl = (dir / m).string();
        if (!FileExists(mtl)) {
            continue;
        }
        auto textures = xlMesh::GetTextureFilenamesFromMTL(mtl);
        auto loose = xlMesh::GetTextureFilenamesFromMTL(mtl, false);
        textures.insert(textures.end(), loose.begin(), loose.end());
        for (auto t : textures) {
            while (!t.empty() && (t.back() == '\r' || t.back() == ' ')) {
                t.pop_back();
            }
            if (t.empty()) {
                continue;
            }
            if (FileExists((dir / t).string())) {
                continue;
            }
            FileExists((dir / std::filesystem::path(t).filename()).string());
        }
    }
    return true;
}
}

bool xlMeshFilePrefetch::Ready(const std::string& objFile) {
#ifdef __APPLE__
    if (objFile.empty()) {
        return false;
    }
    auto now = std::chrono::steady_clock::now();
    // A file that never arrived (offline, or really missing) is retried, but
    // not on every frame.
    bool restart = !_state || objFile != _file ||
                   (_state->load() == PREFETCH_FAILED && now - _started > std::chrono::seconds(30));
    if (restart) {
        _file = objFile;
        _started = now;
        _state = std::make_shared<std::atomic<int>>(PREFETCH_PENDING);
        auto done = std::make_shared<std::promise<void>>();
        std::future<void> finished = done->get_future();
        // Owns copies only: the mesh object can be deleted before this finishes.
        std::thread([objFile, state = _state, done]() {
            state->store(prefetchMeshFiles(objFile) ? PREFETCH_READY : PREFETCH_FAILED);
            done->set_value();
        }).detach();
        // Local files finish well inside this, so a static preview that won't
        // redraw again still shows the mesh; only a download is left to a
        // later frame.
        finished.wait_for(std::chrono::milliseconds(100));
    }
    return _state->load() == PREFETCH_READY;
#else
    return true;
#endif
}

bool xlMeshFilePrefetch::Failed() const {
    return _state && _state->load() == PREFETCH_FAILED;
}
