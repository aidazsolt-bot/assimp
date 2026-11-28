/*
---------------------------------------------------------------------------
Open Asset Import Library (assimp)
---------------------------------------------------------------------------

Copyright (c) 2006-2026, assimp team

All rights reserved.

Redistribution and use of this software in source and binary forms,
with or without modification, are permitted provided that the following
conditions are met:

* Redistributions of source code must retain the above
  copyright notice, this list of conditions and the
  following disclaimer.

* Redistributions in binary form must reproduce the above
  copyright notice, this list of conditions and the
  following disclaimer in the documentation and/or other
  materials provided with the distribution.

* Neither the name of the assimp team, nor the names of its
  contributors may be used to endorse or promote products
  derived from this software without specific prior
  written permission of the assimp team.

THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
"AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
(INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
---------------------------------------------------------------------------
*/

/** @file MAImporter.cpp
 *  Experimental Maya ASCII (.ma) importer: hierarchy + .vt/.ed/.fc polymesh decode.
 */

#ifndef ASSIMP_BUILD_NO_MA_IMPORTER

#include "MAImporter.h"

#include <assimp/importerdesc.h>
#include <assimp/metadata.h>
#include <assimp/scene.h>
#include <assimp/DefaultLogger.hpp>
#include <assimp/IOSystem.hpp>
#include <assimp/Importer.hpp>

#include <cmath>
#include <cstring>
#include <memory>
#include <sstream>
#include <unordered_map>

namespace Assimp {
namespace {

static const aiImporterDesc desc = {
    "Maya ASCII Importer (experimental)",
    "",
    "",
    "Maya ASCII .ma: transform hierarchy and polymesh .vt/.ed/.fc. See doc/MAYA.md. .mb not supported.",
    aiImporterFlags_SupportTextFlavour,
    0,
    0,
    0,
    0,
    "ma"
};

static std::string MatchFlagString(const std::string &s, const char *flag) {
    const std::string pat = std::string(flag) + " \"";
    const size_t p = s.find(pat);
    if (p == std::string::npos) {
        return {};
    }
    const size_t start = p + pat.size();
    const size_t end = s.find('"', start);
    if (end == std::string::npos) {
        return {};
    }
    return s.substr(start, end - start);
}

static bool ParseDouble3(const std::string &s, aiVector3D &out) {
    const size_t t = s.find("-type \"double3\"");
    if (t == std::string::npos) {
        return false;
    }
    const char *p = s.c_str() + t + 15;
    double a = 0, b = 0, c = 0;
    if (std::sscanf(p, " %lf %lf %lf", &a, &b, &c) != 3) {
        return false;
    }
    out = aiVector3D(static_cast<float>(a), static_cast<float>(b), static_cast<float>(c));
    return true;
}

static bool IsIdentStart(char c) {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '_';
}
static bool IsIdent(char c) {
    return IsIdentStart(c) || (c >= '0' && c <= '9');
}

/** Tokenize a MEL fragment into identifiers and numeric literals (signed ints / floats). */
static void Tokenize(const char *begin, const char *end, std::vector<std::string> &out) {
    const char *p = begin;
    while (p < end) {
        while (p < end && (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r')) {
            ++p;
        }
        if (p >= end) {
            break;
        }
        if (*p == '"') {
            ++p;
            while (p < end && *p != '"') {
                ++p;
            }
            if (p < end) {
                ++p;
            }
            continue;
        }
        if (IsIdentStart(*p)) {
            const char *s = p;
            ++p;
            while (p < end && IsIdent(*p)) {
                ++p;
            }
            out.emplace_back(s, p);
            continue;
        }
        // number
        if (*p == '+' || *p == '-' || (*p >= '0' && *p <= '9') || *p == '.') {
            const char *s = p;
            if (*p == '+' || *p == '-') {
                ++p;
            }
            bool sawDigit = false;
            while (p < end && *p >= '0' && *p <= '9') {
                sawDigit = true;
                ++p;
            }
            if (p < end && *p == '.') {
                ++p;
                while (p < end && *p >= '0' && *p <= '9') {
                    sawDigit = true;
                    ++p;
                }
            }
            if (p < end && (*p == 'e' || *p == 'E')) {
                ++p;
                if (p < end && (*p == '+' || *p == '-')) {
                    ++p;
                }
                while (p < end && *p >= '0' && *p <= '9') {
                    ++p;
                }
            }
            if (sawDigit) {
                out.emplace_back(s, p);
                continue;
            }
            p = s + 1;
            continue;
        }
        ++p;
    }
}

static bool IsIntToken(const std::string &t) {
    if (t.empty()) {
        return false;
    }
    size_t i = 0;
    if (t[0] == '+' || t[0] == '-') {
        i = 1;
    }
    if (i >= t.size()) {
        return false;
    }
    for (; i < t.size(); ++i) {
        if (t[i] < '0' || t[i] > '9') {
            return false;
        }
    }
    return true;
}

enum class AttrMode { None,
    Vt,
    Ed,
    Fc };

struct FcParseState {
    enum class Wait { Tag,
        FCount,
        FRefs,
        SkipCount,
        SkipRefs,
        MuUvSet,
        MuCount,
        MuRefs,
        McIdx,
        McCount,
        McRefs } wait =
            Wait::Tag;
    int32_t remaining = 0;
    std::vector<int32_t> curFace;
};

} // namespace

MAImporter::MAImporter() = default;
MAImporter::~MAImporter() = default;

// ------------------------------------------------------------------------------------------------
bool MAImporter::LooksLikeMayaAscii(const char *buffer, size_t length) {
    if (buffer == nullptr || length < 6) {
        return false;
    }
    return std::memcmp(buffer, "//Maya", 6) == 0;
}

// ------------------------------------------------------------------------------------------------
bool MAImporter::CanRead(const std::string &pFile, IOSystem *pIOHandler, bool checkSig) const {
    const std::string extension = GetExtension(pFile);
    if (extension == "ma") {
        if (!checkSig || pIOHandler == nullptr) {
            return true;
        }
        std::unique_ptr<IOStream> stream(pIOHandler->Open(pFile, "rb"));
        if (!stream) {
            return false;
        }
        char head[16] = {};
        const size_t n = stream->Read(head, 1, sizeof(head));
        return LooksLikeMayaAscii(head, n);
    }
    if (checkSig && pIOHandler != nullptr) {
        std::unique_ptr<IOStream> stream(pIOHandler->Open(pFile, "rb"));
        if (!stream) {
            return false;
        }
        char head[16] = {};
        const size_t n = stream->Read(head, 1, sizeof(head));
        return LooksLikeMayaAscii(head, n);
    }
    return false;
}

// ------------------------------------------------------------------------------------------------
const aiImporterDesc *MAImporter::GetInfo() const {
    return &desc;
}

// ------------------------------------------------------------------------------------------------
void MAImporter::InternReadFile(const std::string &pFile, aiScene *pScene, IOSystem *pIOHandler) {
    std::unique_ptr<IOStream> stream(pIOHandler->Open(pFile, "rb"));
    if (!stream) {
        throw DeadlyImportError("MA: failed to open file ", pFile);
    }

    std::vector<XformData> xforms;
    std::vector<MeshData> meshes;
    xforms.reserve(64);
    meshes.reserve(32);

    XformData *curXform = nullptr;
    MeshData *curMesh = nullptr;
    AttrMode mode = AttrMode::None;
    FcParseState fcState;
    std::vector<float> vtAcc;
    std::vector<int32_t> edAcc;

    std::string mayaVersion;
    std::string product;
    std::string unitsLine;
    uint64_t createNodeCount = 0;

    auto finishAttr = [&]() {
        if (mode == AttrMode::Vt && curMesh != nullptr && vtAcc.size() >= 3) {
            const size_t n = vtAcc.size() / 3;
            curMesh->vertices.reserve(curMesh->vertices.size() + n);
            for (size_t i = 0; i + 2 < vtAcc.size(); i += 3) {
                curMesh->vertices.emplace_back(vtAcc[i], vtAcc[i + 1], vtAcc[i + 2]);
            }
        } else if (mode == AttrMode::Ed && curMesh != nullptr && edAcc.size() >= 3) {
            const size_t n = edAcc.size() / 3;
            curMesh->edges.reserve(curMesh->edges.size() + n);
            for (size_t i = 0; i + 2 < edAcc.size(); i += 3) {
                Edge e;
                e.v0 = edAcc[i];
                e.v1 = edAcc[i + 1];
                e.smooth = edAcc[i + 2];
                curMesh->edges.push_back(e);
            }
        }
        vtAcc.clear();
        edAcc.clear();
        mode = AttrMode::None;
        fcState = FcParseState{};
    };

    auto feedFcToken = [&](const std::string &tok) {
        if (curMesh == nullptr) {
            return;
        }
        using W = FcParseState::Wait;
        switch (fcState.wait) {
        case W::Tag:
            if (tok == "f") {
                fcState.wait = W::FCount;
                fcState.curFace.clear();
            } else if (tok == "h" || tok == "mf" || tok == "mh") {
                fcState.wait = W::SkipCount;
            } else if (tok == "mu") {
                fcState.wait = W::MuUvSet;
            } else if (tok == "mc") {
                fcState.wait = W::McIdx;
            }
            break;
        case W::FCount:
            if (!IsIntToken(tok)) {
                fcState.wait = W::Tag;
                break;
            }
            fcState.remaining = std::stoi(tok);
            fcState.wait = (fcState.remaining > 0) ? W::FRefs : W::Tag;
            break;
        case W::FRefs:
            if (!IsIntToken(tok)) {
                fcState.wait = W::Tag;
                break;
            }
            fcState.curFace.push_back(std::stoi(tok));
            if (--fcState.remaining <= 0) {
                curMesh->faces.push_back(std::move(fcState.curFace));
                fcState.curFace.clear();
                fcState.wait = W::Tag;
            }
            break;
        case W::SkipCount:
            if (!IsIntToken(tok)) {
                fcState.wait = W::Tag;
                break;
            }
            fcState.remaining = std::stoi(tok);
            fcState.wait = (fcState.remaining > 0) ? W::SkipRefs : W::Tag;
            break;
        case W::SkipRefs:
            if (--fcState.remaining <= 0) {
                fcState.wait = W::Tag;
            }
            break;
        case W::MuUvSet:
            fcState.wait = W::MuCount;
            break;
        case W::MuCount:
            if (!IsIntToken(tok)) {
                fcState.wait = W::Tag;
                break;
            }
            fcState.remaining = std::stoi(tok);
            fcState.wait = (fcState.remaining > 0) ? W::MuRefs : W::Tag;
            break;
        case W::MuRefs:
            if (--fcState.remaining <= 0) {
                fcState.wait = W::Tag;
            }
            break;
        case W::McIdx:
            fcState.wait = W::McCount;
            break;
        case W::McCount:
            if (!IsIntToken(tok)) {
                fcState.wait = W::Tag;
                break;
            }
            fcState.remaining = std::stoi(tok);
            fcState.wait = (fcState.remaining > 0) ? W::McRefs : W::Tag;
            break;
        case W::McRefs:
            if (--fcState.remaining <= 0) {
                fcState.wait = W::Tag;
            }
            break;
        }
    };

    auto handleSetAttr = [&](const std::string &cmd) {
        // cmd includes leading "setAttr..." without trailing semicolon.
        if (curMesh != nullptr) {
            if (cmd.find("\".vt\"") != std::string::npos && cmd.find("-s ") != std::string::npos) {
                unsigned long long n = 0;
                const size_t ps = cmd.find("-s ");
                if (ps != std::string::npos && std::sscanf(cmd.c_str() + ps, "-s %llu", &n) == 1) {
                    curMesh->declaredVt = n;
                    curMesh->vertices.reserve(static_cast<size_t>(n));
                }
            }
            if (cmd.find("\".ed\"") != std::string::npos && cmd.find("-s ") != std::string::npos) {
                unsigned long long n = 0;
                const size_t ps = cmd.find("-s ");
                if (ps != std::string::npos && std::sscanf(cmd.c_str() + ps, "-s %llu", &n) == 1) {
                    curMesh->declaredEd = n;
                    curMesh->edges.reserve(static_cast<size_t>(n));
                }
            }
            if (cmd.find("\".fc\"") != std::string::npos && cmd.find("-s ") != std::string::npos) {
                unsigned long long n = 0;
                const size_t ps = cmd.find("-s ");
                if (ps != std::string::npos && std::sscanf(cmd.c_str() + ps, "-s %llu", &n) == 1) {
                    curMesh->declaredFc = n;
                    curMesh->faces.reserve(static_cast<size_t>(n));
                }
            }
        }

        const bool hasVtRange = cmd.find("\".vt[") != std::string::npos;
        const bool hasEdRange = cmd.find("\".ed[") != std::string::npos;
        const bool hasFcRange = cmd.find("\".fc[") != std::string::npos;
        const bool isPolyFaces = cmd.find("polyFaces") != std::string::npos || hasFcRange;

        if (hasVtRange && curMesh != nullptr) {
            finishAttr();
            mode = AttrMode::Vt;
            std::vector<std::string> toks;
            // Numbers after the attribute path
            const size_t br = cmd.find("\".vt[");
            const size_t close = cmd.find(']', br);
            size_t dataAt = (close == std::string::npos) ? std::string::npos : close + 1;
            // Attribute is written as ".vt[0:N]" — skip the closing quote before values.
            if (dataAt != std::string::npos && dataAt < cmd.size() && cmd[dataAt] == '"') {
                ++dataAt;
            }
            if (dataAt != std::string::npos) {
                Tokenize(cmd.c_str() + dataAt, cmd.c_str() + cmd.size(), toks);
                for (const std::string &t : toks) {
                    vtAcc.push_back(std::strtof(t.c_str(), nullptr));
                }
            }
            return;
        }
        if (hasEdRange && curMesh != nullptr) {
            finishAttr();
            mode = AttrMode::Ed;
            std::vector<std::string> toks;
            const size_t br = cmd.find("\".ed[");
            const size_t close = cmd.find(']', br);
            size_t dataAt = (close == std::string::npos) ? std::string::npos : close + 1;
            if (dataAt != std::string::npos && dataAt < cmd.size() && cmd[dataAt] == '"') {
                ++dataAt;
            }
            if (dataAt != std::string::npos) {
                Tokenize(cmd.c_str() + dataAt, cmd.c_str() + cmd.size(), toks);
                for (const std::string &t : toks) {
                    if (IsIntToken(t)) {
                        edAcc.push_back(std::stoi(t));
                    }
                }
            }
            return;
        }
        if (isPolyFaces && curMesh != nullptr && hasFcRange) {
            finishAttr();
            mode = AttrMode::Fc;
            fcState = FcParseState{};
            std::vector<std::string> toks;
            Tokenize(cmd.c_str(), cmd.c_str() + cmd.size(), toks);
            // Skip until after polyFaces / attribute, feed face tags only
            bool started = false;
            for (const std::string &t : toks) {
                if (!started) {
                    if (t == "polyFaces" || t == "f" || t == "h" || t == "mu" || t == "mc" || t == "mf" || t == "mh") {
                        started = true;
                        feedFcToken(t);
                    }
                    continue;
                }
                feedFcToken(t);
            }
            // Face chunks often end at ';' — flush mode after command
            finishAttr();
            return;
        }

        // Transform attrs on current xform (also on mesh parents via createNode transform)
        if (curXform != nullptr) {
            if (cmd.find("\".t\"") != std::string::npos && ParseDouble3(cmd, curXform->t)) {
                curXform->hasT = true;
            } else if (cmd.find("\".r\"") != std::string::npos && ParseDouble3(cmd, curXform->r)) {
                curXform->hasR = true;
            } else if (cmd.find("\".s\"") != std::string::npos && ParseDouble3(cmd, curXform->s)) {
                curXform->hasS = true;
            } else if (cmd.find("GoZBrushID") != std::string::npos && cmd.find("-type \"string\"") != std::string::npos) {
                const size_t t = cmd.rfind('"');
                if (t != std::string::npos) {
                    const size_t t0 = cmd.rfind('"', t - 1);
                    if (t0 != std::string::npos) {
                        curXform->gozBrushId = cmd.substr(t0 + 1, t - t0 - 1);
                    }
                }
            }
        }
    };

    // Stream file; accumulate until ';' for each MEL command (geometry cmds can be multi-MB).
    std::string cmd;
    cmd.reserve(1 << 20);
    char buf[1 << 16];
    while (size_t nread = stream->Read(buf, 1, sizeof(buf))) {
        for (size_t i = 0; i < nread; ++i) {
            const char ch = buf[i];
            if (ch == ';') {
                // Trim leading whitespace / comments lines inside cmd are rare for setAttr bodies
                size_t start = 0;
                while (start < cmd.size() && (cmd[start] == ' ' || cmd[start] == '\t' || cmd[start] == '\n' ||
                                                     cmd[start] == '\r')) {
                    ++start;
                }
                std::string one = cmd.substr(start);
                cmd.clear();

                // Drop // comments at line starts inside one (keep it simple: strip full-line comments)
                if (one.size() >= 2 && one[0] == '/' && one[1] == '/') {
                    continue;
                }

                if (one.compare(0, 11, "createNode ") == 0) {
                    finishAttr();
                    ++createNodeCount;
                    curXform = nullptr;
                    curMesh = nullptr;
                    std::string type;
                    {
                        const char *p = one.c_str() + 11;
                        while (*p == ' ') {
                            ++p;
                        }
                        const char *e = p;
                        while (*e && *e != ' ' && *e != '\t') {
                            ++e;
                        }
                        type.assign(p, e);
                    }
                    const std::string name = MatchFlagString(one, "-n");
                    const std::string parent = MatchFlagString(one, "-p");
                    const bool shared = one.find(" -s ") != std::string::npos || one.find("\t-s ") != std::string::npos;
                    if (name.empty()) {
                        continue;
                    }
                    if (type == "transform") {
                        XformData xf;
                        xf.name = name;
                        xf.parent = parent;
                        xf.isSharedDefault = shared;
                        xforms.push_back(std::move(xf));
                        curXform = &xforms.back();
                    } else if (type == "mesh") {
                        MeshData m;
                        m.name = name;
                        m.parent = parent;
                        meshes.push_back(std::move(m));
                        curMesh = &meshes.back();
                        // mesh may also receive setAttr; xform stays previous parent transform if any
                    } else {
                        // other node types ignored for geometry
                    }
                } else if (one.compare(0, 7, "setAttr") == 0) {
                    handleSetAttr(one);
                } else if (one.compare(0, 14, "requires maya ") == 0) {
                    const size_t q = one.find('"');
                    const size_t q2 = (q == std::string::npos) ? std::string::npos : one.find('"', q + 1);
                    if (q != std::string::npos && q2 != std::string::npos) {
                        mayaVersion = one.substr(q + 1, q2 - q - 1);
                    }
                } else if (one.compare(0, 11, "currentUnit") == 0) {
                    unitsLine = one;
                } else if (one.find("fileInfo \"product\"") != std::string::npos) {
                    const size_t q1 = one.find('"');
                    const size_t q2 = one.find('"', q1 + 1);
                    const size_t q3 = one.find('"', q2 + 1);
                    const size_t q4 = one.find('"', q3 + 1);
                    if (q3 != std::string::npos && q4 != std::string::npos) {
                        product = one.substr(q3 + 1, q4 - q3 - 1);
                    }
                }
            } else {
                // Skip // comment lines when starting a new command
                if (cmd.empty() && ch == '/') {
                    // peek-ish: accumulate until newline if comment
                    cmd.push_back(ch);
                    continue;
                }
                if (cmd.size() == 1 && cmd[0] == '/' && ch == '/') {
                    // consume until newline
                    cmd.clear();
                    while (i + 1 < nread && buf[i + 1] != '\n') {
                        ++i;
                    }
                    continue;
                }
                cmd.push_back(ch);
            }
        }
    }
    finishAttr();

    // ---- Build aiMeshes from vt/ed/fc ----
    struct BuiltMesh {
        size_t meshIndex = 0;
        std::string name;
        std::string parent;
    };
    std::vector<BuiltMesh> built;
    std::vector<aiMesh *> aiMeshes;

    uint64_t totalTris = 0;
    uint64_t totalVerts = 0;
    uint64_t facesDropped = 0;

    for (MeshData &md : meshes) {
        if (md.vertices.empty() || md.edges.empty() || md.faces.empty()) {
            continue;
        }
        std::vector<aiFace> facesOut;
        facesOut.reserve(md.faces.size() * 2);
        std::vector<unsigned int> indexScratch;

        auto edgeEndpoints = [&](int32_t ref, int32_t &a, int32_t &b) -> bool {
            int32_t idx = ref;
            bool reverse = false;
            if (ref < 0) {
                idx = -ref - 1;
                reverse = true;
            }
            if (idx < 0 || static_cast<size_t>(idx) >= md.edges.size()) {
                return false;
            }
            const Edge &e = md.edges[static_cast<size_t>(idx)];
            if (reverse) {
                a = e.v1;
                b = e.v0;
            } else {
                a = e.v0;
                b = e.v1;
            }
            return true;
        };

        for (const std::vector<int32_t> &refs : md.faces) {
            if (refs.size() < 3) {
                ++facesDropped;
                continue;
            }
            std::vector<int32_t> loop;
            loop.reserve(refs.size() + 1);
            bool ok = true;
            for (size_t ri = 0; ri < refs.size(); ++ri) {
                int32_t a = 0, b = 0;
                if (!edgeEndpoints(refs[ri], a, b)) {
                    ok = false;
                    break;
                }
                if (a < 0 || b < 0 || static_cast<size_t>(a) >= md.vertices.size() ||
                        static_cast<size_t>(b) >= md.vertices.size()) {
                    ok = false;
                    break;
                }
                if (ri == 0) {
                    loop.push_back(a);
                    loop.push_back(b);
                } else {
                    if (loop.back() != a) {
                        ok = false;
                        break;
                    }
                    loop.push_back(b);
                }
            }
            if (!ok || loop.size() < 3) {
                ++facesDropped;
                continue;
            }
            if (loop.front() == loop.back()) {
                loop.pop_back();
            }
            if (loop.size() < 3) {
                ++facesDropped;
                continue;
            }
            // Fan triangulate
            for (size_t k = 1; k + 1 < loop.size(); ++k) {
                aiFace face;
                face.mNumIndices = 3;
                face.mIndices = new unsigned int[3];
                face.mIndices[0] = static_cast<unsigned int>(loop[0]);
                face.mIndices[1] = static_cast<unsigned int>(loop[k]);
                face.mIndices[2] = static_cast<unsigned int>(loop[k + 1]);
                facesOut.push_back(face);
            }
        }

        if (facesOut.empty()) {
            continue;
        }

        aiMesh *mesh = new aiMesh();
        mesh->mName.Set(md.name);
        mesh->mMaterialIndex = 0;
        mesh->mPrimitiveTypes = aiPrimitiveType_TRIANGLE;
        mesh->mNumVertices = static_cast<unsigned int>(md.vertices.size());
        mesh->mVertices = new aiVector3D[mesh->mNumVertices];
        std::memcpy(mesh->mVertices, md.vertices.data(), sizeof(aiVector3D) * mesh->mNumVertices);
        mesh->mNumFaces = static_cast<unsigned int>(facesOut.size());
        mesh->mFaces = new aiFace[mesh->mNumFaces];
        for (unsigned int fi = 0; fi < mesh->mNumFaces; ++fi) {
            mesh->mFaces[fi] = facesOut[fi];
            facesOut[fi].mIndices = nullptr; // ownership moved
        }

        BuiltMesh bm;
        bm.meshIndex = aiMeshes.size();
        bm.name = md.name;
        bm.parent = md.parent;
        built.push_back(bm);
        aiMeshes.push_back(mesh);
        totalTris += mesh->mNumFaces;
        totalVerts += mesh->mNumVertices;
    }

    // ---- Scene graph ----
    pScene->mNumMaterials = 1;
    pScene->mMaterials = new aiMaterial *[1];
    pScene->mMaterials[0] = new aiMaterial();
    {
        aiString matName("MA_Default");
        pScene->mMaterials[0]->AddProperty(&matName, AI_MATKEY_NAME);
    }

    pScene->mNumMeshes = static_cast<unsigned int>(aiMeshes.size());
    if (!aiMeshes.empty()) {
        pScene->mMeshes = new aiMesh *[aiMeshes.size()];
        for (size_t i = 0; i < aiMeshes.size(); ++i) {
            pScene->mMeshes[i] = aiMeshes[i];
        }
    } else {
        pScene->mFlags |= AI_SCENE_FLAGS_INCOMPLETE;
    }

    pScene->mRootNode = new aiNode();
    pScene->mRootNode->mName.Set("MA_Root");

    std::unordered_map<std::string, aiNode *> nodeByName;
    nodeByName.reserve(xforms.size() + built.size() + 4);

    auto makeLocalMatrix = [](const XformData &xf) -> aiMatrix4x4 {
        aiMatrix4x4 S, Rx, Ry, Rz, T;
        const aiVector3D scale = xf.hasS ? xf.s : aiVector3D(1.f, 1.f, 1.f);
        aiMatrix4x4::Scaling(scale, S);
        const float d2r = static_cast<float>(AI_MATH_PI) / 180.f;
        if (xf.hasR) {
            aiMatrix4x4::RotationX(xf.r.x * d2r, Rx);
            aiMatrix4x4::RotationY(xf.r.y * d2r, Ry);
            aiMatrix4x4::RotationZ(xf.r.z * d2r, Rz);
        }
        if (xf.hasT) {
            aiMatrix4x4::Translation(xf.t, T);
        }
        // Maya local: T * Rz * Ry * Rx * S
        return T * Rz * Ry * Rx * S;
    };

    // Create transform nodes first
    for (const XformData &xf : xforms) {
        if (xf.isSharedDefault) {
            continue;
        }
        aiNode *node = new aiNode();
        node->mName.Set(xf.name);
        node->mTransformation = makeLocalMatrix(xf);
        node->mMetaData = new aiMetadata();
        node->mMetaData->Add("MA_nodeType", aiString("transform"));
        if (!xf.parent.empty()) {
            node->mMetaData->Add("MA_parentName", aiString(xf.parent));
        }
        if (!xf.gozBrushId.empty()) {
            node->mMetaData->Add("MA_GoZBrushID", aiString(xf.gozBrushId));
        }
        nodeByName[xf.name] = node;
    }

    // Mesh nodes (one node per mesh, with mesh index)
    for (const BuiltMesh &bm : built) {
        aiNode *node = new aiNode();
        node->mName.Set(bm.name);
        node->mNumMeshes = 1;
        node->mMeshes = new unsigned int[1];
        node->mMeshes[0] = static_cast<unsigned int>(bm.meshIndex);
        node->mMetaData = new aiMetadata();
        node->mMetaData->Add("MA_nodeType", aiString("mesh"));
        if (!bm.parent.empty()) {
            node->mMetaData->Add("MA_parentName", aiString(bm.parent));
        }
        nodeByName[bm.name] = node;
    }

    // Parenting
    std::vector<aiNode *> roots;
    auto adopt = [&](aiNode *child, const std::string &parentName) {
        if (!parentName.empty()) {
            auto it = nodeByName.find(parentName);
            if (it != nodeByName.end()) {
                aiNode *par = it->second;
                // append child
                const unsigned int n = par->mNumChildren;
                aiNode **nchildren = new aiNode *[n + 1];
                for (unsigned int i = 0; i < n; ++i) {
                    nchildren[i] = par->mChildren[i];
                }
                nchildren[n] = child;
                delete[] par->mChildren;
                par->mChildren = nchildren;
                par->mNumChildren = n + 1;
                child->mParent = par;
                return;
            }
        }
        roots.push_back(child);
        child->mParent = pScene->mRootNode;
    };

    for (const XformData &xf : xforms) {
        if (xf.isSharedDefault) {
            continue;
        }
        adopt(nodeByName[xf.name], xf.parent);
    }
    for (const BuiltMesh &bm : built) {
        adopt(nodeByName[bm.name], bm.parent);
    }

    pScene->mRootNode->mNumChildren = static_cast<unsigned int>(roots.size());
    if (!roots.empty()) {
        pScene->mRootNode->mChildren = new aiNode *[roots.size()];
        for (size_t i = 0; i < roots.size(); ++i) {
            pScene->mRootNode->mChildren[i] = roots[i];
        }
    }

    pScene->mMetaData = new aiMetadata();
    pScene->mMetaData->Add("MA_mayaVersion", aiString(mayaVersion));
    pScene->mMetaData->Add("MA_product", aiString(product));
    pScene->mMetaData->Add("MA_units", aiString(unitsLine));
    pScene->mMetaData->Add("MA_createNodeCount", createNodeCount);
    pScene->mMetaData->Add("MA_transformCount", static_cast<uint64_t>(xforms.size()));
    pScene->mMetaData->Add("MA_meshCount", static_cast<uint64_t>(meshes.size()));
    pScene->mMetaData->Add("MA_meshesEmitted", static_cast<uint64_t>(aiMeshes.size()));
    pScene->mMetaData->Add("MA_verticesEmitted", totalVerts);
    pScene->mMetaData->Add("MA_trianglesEmitted", totalTris);
    pScene->mMetaData->Add("MA_facesDropped", facesDropped);
    pScene->mMetaData->Add("MA_geometryDecoded", !aiMeshes.empty());

    {
        std::ostringstream oss;
        oss << "MA: '" << pFile << "' maya='" << (mayaVersion.empty() ? "?" : mayaVersion)
            << "' meshesEmitted=" << aiMeshes.size() << " verts=" << totalVerts << " tris=" << totalTris
            << " facesDropped=" << facesDropped;
        ASSIMP_LOG_INFO(oss.str());
    }
}

} // namespace Assimp

#endif // !! ASSIMP_BUILD_NO_MA_IMPORTER
