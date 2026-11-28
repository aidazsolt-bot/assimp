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
    "Maya ASCII .ma: hierarchy, polymesh .vt/.ed/.fc, uvsp/mu UVs, lambert/phong/blinn/mia colors. See doc/MAYA.md.",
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

static bool ParseFloat3(const std::string &s, aiColor3D &out) {
    const size_t t = s.find("-type \"float3\"");
    if (t == std::string::npos) {
        return false;
    }
    const char *p = s.c_str() + t + 14;
    float a = 0, b = 0, c = 0;
    if (std::sscanf(p, " %f %f %f", &a, &b, &c) != 3) {
        return false;
    }
    out = aiColor3D(a, b, c);
    return true;
}

/** True when setAttr targets the exact quoted short name (e.g. ".c", ".S01"). */
static bool AttrQuoted(const std::string &cmd, const char *attr) {
    const std::string key = std::string("\"") + attr + "\"";
    return cmd.find(key) != std::string::npos;
}

/** Parse `setAttr ".name" <float>` (no -type). */
static bool ParseFloatScalar(const std::string &cmd, const char *attr, float &out) {
    if (!AttrQuoted(cmd, attr) || cmd.find("-type ") != std::string::npos) {
        return false;
    }
    const std::string key = std::string("\"") + attr + "\"";
    const size_t p = cmd.find(key);
    if (p == std::string::npos) {
        return false;
    }
    const char *s = cmd.c_str() + p + key.size();
    float v = 0.f;
    if (std::sscanf(s, " %f", &v) != 1) {
        return false;
    }
    out = v;
    return true;
}

static bool SplitPlug(const std::string &plug, std::string &node, std::string &attr) {
    const size_t dot = plug.rfind('.');
    if (dot == std::string::npos || dot == 0 || dot + 1 >= plug.size()) {
        return false;
    }
    node = plug.substr(0, dot);
    attr = plug.substr(dot); // includes leading '.'
    if (!node.empty() && node[0] == ':') {
        node.erase(0, 1);
    }
    return !node.empty() && attr.size() >= 2;
}

/**
 * Mental Ray mib_cie_d: CIE Illuminant D chromaticity from CCT (Kelvin), then
 * scale by intensity. Formula: CIE 15 / Autodesk MR "Light Utilities" (mib_cie_d).
 * Valid T in [4000, 25000]. Returns false outside range (leave unresolved).
 */
static bool EvalMibCieD(float temperatureK, float intensity, aiColor3D &out) {
    if (!(temperatureK >= 4000.f && temperatureK <= 25000.f)) {
        return false;
    }
    const double T = static_cast<double>(temperatureK);
    const double T2 = T * T;
    const double T3 = T2 * T;
    double xd = 0.0;
    if (T <= 7000.0) {
        xd = -4.6070e9 / T3 + 2.9678e6 / T2 + 0.09911e3 / T + 0.244063;
    } else {
        xd = -2.0064e9 / T3 + 1.9018e6 / T2 + 0.24748e3 / T + 0.237040;
    }
    const double yd = -3.000 * xd * xd + 2.870 * xd - 0.275;
    if (!(yd > 1e-8)) {
        return false;
    }
    // Y = intensity (MR: intensity scales returned color; default 1 when omitted).
    const double Y = static_cast<double>(intensity);
    const double X = xd * Y / yd;
    const double Z = (1.0 - xd - yd) * Y / yd;
    // XYZ (CIE D white) -> linear sRGB (IEC 61966-2-1 / D65 matrix).
    const float r = static_cast<float>(3.2404542 * X - 1.5371385 * Y - 0.4985314 * Z);
    const float g = static_cast<float>(-0.9692660 * X + 1.8760108 * Y + 0.0415560 * Z);
    const float b = static_cast<float>(0.0556434 * X - 0.2040259 * Y + 1.0572252 * Z);
    out = aiColor3D(r, g, b);
    return true;
}

static std::string StripSuffix(const std::string &s, const char *suffix) {
    const size_t n = std::strlen(suffix);
    if (s.size() >= n && s.compare(s.size() - n, n, suffix) == 0) {
        return s.substr(0, s.size() - n);
    }
    return {};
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
    Fc,
    Uvsp };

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
    ShaderData *curShader = nullptr;
    std::string curNodeName;
    AttrMode mode = AttrMode::None;
    FcParseState fcState;
    std::vector<float> vtAcc;
    std::vector<int32_t> edAcc;
    std::vector<float> uvAcc;

    std::vector<ShaderData> shaders;
    std::unordered_map<std::string, std::string> sgToShader; ///< shadingEngine -> surface shader
    std::unordered_map<std::string, std::string> meshToSG; ///< mesh shape -> shadingEngine
    /// Authored float3 plugs on any node (for resolving color connectAttr).
    std::unordered_map<std::string, std::unordered_map<std::string, aiColor3D>> nodeColorAttrs;
    /// Mental Ray utility scalars (mib_cie_d: S00=temperature, S01=intensity).
    struct MrUtilData {
        std::string type; ///< mib_cie_d, ...
        bool hasTemperature = false;
        bool hasIntensity = false;
        float temperature = 0.f;
        float intensity = 1.f; ///< MR default when .S01 omitted from ASCII
    };
    std::unordered_map<std::string, MrUtilData> mrUtils;

    std::string mayaVersion;
    std::string product;
    std::string unitsLine;
    uint64_t createNodeCount = 0;
    uint64_t setAttrCount = 0;
    uint64_t connectAttrCount = 0;
    uint64_t requiresCount = 0;
    uint64_t fileInfoCount = 0;
    uint64_t otherCmdCount = 0;
    uint64_t vtChunkCount = 0;
    uint64_t edChunkCount = 0;
    uint64_t fcChunkCount = 0;
    uint64_t uvspChunkCount = 0;
    uint64_t vtChunkBytes = 0;
    uint64_t edChunkBytes = 0;
    uint64_t fcChunkBytes = 0;
    uint64_t uvspChunkBytes = 0;
    uint64_t createNodeOtherCount = 0;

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
        } else if (mode == AttrMode::Uvsp && curMesh != nullptr && uvAcc.size() >= 2) {
            const size_t n = uvAcc.size() / 2;
            curMesh->uvs.reserve(curMesh->uvs.size() + n);
            for (size_t i = 0; i + 1 < uvAcc.size(); i += 2) {
                curMesh->uvs.emplace_back(uvAcc[i], uvAcc[i + 1], 0.f);
            }
        }
        vtAcc.clear();
        edAcc.clear();
        uvAcc.clear();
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
                FaceData fd;
                fd.edgeRefs = std::move(fcState.curFace);
                curMesh->faces.push_back(std::move(fd));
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
            if (!curMesh->faces.empty()) {
                curMesh->faces.back().uvRefs.clear();
                curMesh->faces.back().uvRefs.reserve(static_cast<size_t>(fcState.remaining));
            }
            fcState.wait = (fcState.remaining > 0) ? W::MuRefs : W::Tag;
            break;
        case W::MuRefs:
            if (IsIntToken(tok) && !curMesh->faces.empty()) {
                curMesh->faces.back().uvRefs.push_back(std::stoi(tok));
            }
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
            ++vtChunkCount;
            vtChunkBytes += static_cast<uint64_t>(cmd.size());
            std::vector<std::string> toks;
            // Numbers after the attribute path
            const size_t br = cmd.find("\".vt[");
            const size_t close = cmd.find(']', br);
            size_t dataAt = (close == std::string::npos) ? std::string::npos : close + 1;
            // Attribute is written as ".vt[0:N]" - skip the closing quote before values.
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
            ++edChunkCount;
            edChunkBytes += static_cast<uint64_t>(cmd.size());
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
        const bool hasUvsp = cmd.find(".uvsp[") != std::string::npos;
        if (hasUvsp && curMesh != nullptr) {
            finishAttr();
            mode = AttrMode::Uvsp;
            ++uvspChunkCount;
            uvspChunkBytes += static_cast<uint64_t>(cmd.size());
            std::vector<std::string> toks;
            // Values follow -type "float2" when present, else after the closing quote of the attr path.
            size_t dataAt = cmd.find("-type \"float2\"");
            if (dataAt != std::string::npos) {
                dataAt += 14;
            } else {
                const size_t br = cmd.find(".uvsp[");
                const size_t close = cmd.find(']', br);
                dataAt = (close == std::string::npos) ? std::string::npos : close + 1;
                if (dataAt != std::string::npos && dataAt < cmd.size() && cmd[dataAt] == '"') {
                    ++dataAt;
                }
            }
            if (dataAt != std::string::npos) {
                Tokenize(cmd.c_str() + dataAt, cmd.c_str() + cmd.size(), toks);
                for (const std::string &t : toks) {
                    uvAcc.push_back(std::strtof(t.c_str(), nullptr));
                }
            }
            return;
        }
        if (isPolyFaces && curMesh != nullptr && hasFcRange) {
            finishAttr();
            mode = AttrMode::Fc;
            ++fcChunkCount;
            fcChunkBytes += static_cast<uint64_t>(cmd.size());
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
            // Face chunks often end at ';' - flush mode after command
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

        // Cache authored float3 on the current node (any type) for connectAttr resolve.
        aiColor3D anyCol;
        if (!curNodeName.empty() && ParseFloat3(cmd, anyCol)) {
            for (const char *a : { ".c", ".color", ".S01", ".S02", ".S04", ".ambc", ".sc", ".it", ".tr" }) {
                if (AttrQuoted(cmd, a)) {
                    nodeColorAttrs[curNodeName][a] = anyCol;
                    break;
                }
            }
        }

        // mib_cie_d scalars: S00=temperature (K), S01=intensity.
        if (!curNodeName.empty()) {
            auto uIt = mrUtils.find(curNodeName);
            if (uIt != mrUtils.end() && uIt->second.type == "mib_cie_d") {
                float f = 0.f;
                if (ParseFloatScalar(cmd, ".S00", f)) {
                    uIt->second.hasTemperature = true;
                    uIt->second.temperature = f;
                }
                if (ParseFloatScalar(cmd, ".S01", f)) {
                    uIt->second.hasIntensity = true;
                    uIt->second.intensity = f;
                }
            }
        }

        // Surface-shader color / scalar channels (only when values are authored).
        if (curShader != nullptr) {
            aiColor3D col;
            float f = 0.f;
            const bool isMia = (curShader->type == "mia_material_x" || curShader->type == "mia_material");

            if ((AttrQuoted(cmd, ".c") || AttrQuoted(cmd, ".color")) && ParseFloat3(cmd, col)) {
                curShader->diffuse.has = true;
                curShader->diffuse.v = col;
            }
            if ((AttrQuoted(cmd, ".ambc") || AttrQuoted(cmd, ".ambientColor")) && ParseFloat3(cmd, col)) {
                curShader->ambient.has = true;
                curShader->ambient.v = col;
            }
            if ((AttrQuoted(cmd, ".sc") || AttrQuoted(cmd, ".specularColor")) && ParseFloat3(cmd, col)) {
                curShader->specular.has = true;
                curShader->specular.v = col;
            }
            if ((AttrQuoted(cmd, ".it") || AttrQuoted(cmd, ".incandescence")) && ParseFloat3(cmd, col)) {
                curShader->emissive.has = true;
                curShader->emissive.v = col;
            }
            if ((AttrQuoted(cmd, ".tr") || AttrQuoted(cmd, ".transparency")) && ParseFloat3(cmd, col)) {
                curShader->transparent.has = true;
                curShader->transparent.v = col;
            }
            if (AttrQuoted(cmd, ".rfl") && ParseFloatScalar(cmd, ".rfl", f)) {
                curShader->reflectivity.has = true;
                curShader->reflectivity.v = f;
            } else if (AttrQuoted(cmd, ".reflectivity") && ParseFloatScalar(cmd, ".reflectivity", f)) {
                curShader->reflectivity.has = true;
                curShader->reflectivity.v = f;
            }
            if (AttrQuoted(cmd, ".cp") && ParseFloatScalar(cmd, ".cp", f)) {
                curShader->shininess.has = true;
                curShader->shininess.v = f;
            } else if (AttrQuoted(cmd, ".cosinePower") && ParseFloatScalar(cmd, ".cosinePower", f)) {
                curShader->shininess.has = true;
                curShader->shininess.v = f;
            }

            // mia_material_x short names (Mental Ray architectural):
            // S00 diffuse_weight, S01 diffuse, S03 reflectivity, S04 refl_color, S05 refl_gloss
            if (isMia) {
                if (AttrQuoted(cmd, ".S01") && ParseFloat3(cmd, col)) {
                    curShader->diffuse.has = true;
                    curShader->diffuse.v = col;
                }
                if (AttrQuoted(cmd, ".S04") && ParseFloat3(cmd, col)) {
                    curShader->reflective.has = true;
                    curShader->reflective.v = col;
                    if (!curShader->specular.has) {
                        curShader->specular.has = true;
                        curShader->specular.v = col;
                    }
                }
                if (ParseFloatScalar(cmd, ".S00", f)) {
                    curShader->diffuseWeight.has = true;
                    curShader->diffuseWeight.v = f;
                }
                if (ParseFloatScalar(cmd, ".S03", f)) {
                    curShader->reflectivity.has = true;
                    curShader->reflectivity.v = f;
                }
                if (ParseFloatScalar(cmd, ".S05", f)) {
                    curShader->reflGloss.has = true;
                    curShader->reflGloss.v = f;
                }
            }
        }
    };

    auto handleConnectAttr = [&](const std::string &cmd) {
        // connectAttr "src" "dst" ...
        const size_t q0 = cmd.find('"');
        if (q0 == std::string::npos) {
            return;
        }
        const size_t q1 = cmd.find('"', q0 + 1);
        const size_t q2 = cmd.find('"', q1 == std::string::npos ? cmd.size() : q1 + 1);
        const size_t q3 = cmd.find('"', q2 == std::string::npos ? cmd.size() : q2 + 1);
        if (q1 == std::string::npos || q2 == std::string::npos || q3 == std::string::npos) {
            return;
        }
        const std::string src = cmd.substr(q0 + 1, q1 - q0 - 1);
        const std::string dst = cmd.substr(q2 + 1, q3 - q2 - 1);

        const std::string mesh = StripSuffix(src, ".iog");
        const std::string sgFromDsm = StripSuffix(dst, ".dsm");
        if (!mesh.empty() && !sgFromDsm.empty()) {
            // Drop leading ':' on default nodes (:initialShadingGroup)
            std::string sg = sgFromDsm;
            if (!sg.empty() && sg[0] == ':') {
                sg.erase(0, 1);
            }
            meshToSG[mesh] = sg;
            return;
        }

        const std::string shaderOc = StripSuffix(src, ".oc");
        const std::string sgSs = StripSuffix(dst, ".ss");
        if (!shaderOc.empty() && !sgSs.empty()) {
            sgToShader[sgSs] = shaderOc;
            return;
        }

        // Mental Ray mia: shader.msg -> SG.mims / .mips / .miss
        const std::string shaderMsg = StripSuffix(src, ".msg");
        if (!shaderMsg.empty()) {
            std::string sg;
            for (const char *suf : { ".mims", ".mips", ".miss" }) {
                sg = StripSuffix(dst, suf);
                if (!sg.empty()) {
                    break;
                }
            }
            if (!sg.empty()) {
                sgToShader[sg] = shaderMsg;
                return;
            }
        }

        // Color plug wiring: authored float3, or mib_cie_d.S02 via CIE-D(T, intensity).
        std::string dstNode, dstAttr, srcNode, srcAttr;
        if (SplitPlug(dst, dstNode, dstAttr) && SplitPlug(src, srcNode, srcAttr)) {
            ShaderData *dstShader = nullptr;
            for (ShaderData &sh : shaders) {
                if (sh.name == dstNode) {
                    dstShader = &sh;
                    break;
                }
            }
            if (dstShader != nullptr) {
                const bool isDiffusePlug = (dstAttr == ".c" || dstAttr == ".color" || dstAttr == ".S01");
                const bool isSpecularPlug = (dstAttr == ".sc" || dstAttr == ".specularColor" || dstAttr == ".S04");
                const bool isAmbientPlug = (dstAttr == ".ambc" || dstAttr == ".ambientColor");
                const bool isEmissivePlug = (dstAttr == ".it" || dstAttr == ".incandescence");
                const bool isTransparentPlug = (dstAttr == ".tr" || dstAttr == ".transparency");
                aiColor3D resolvedCol;
                bool haveResolved = false;
                auto srcIt = nodeColorAttrs.find(srcNode);
                if (srcIt != nodeColorAttrs.end()) {
                    auto aIt = srcIt->second.find(srcAttr);
                    if (aIt != srcIt->second.end()) {
                        resolvedCol = aIt->second;
                        haveResolved = true;
                    }
                }
                // mib_cie_d output (S02): CIE-D from authored temperature + intensity
                // (intensity defaults to 1 only when .S01 was omitted from ASCII).
                if (!haveResolved && (srcAttr == ".S02" || srcAttr == ".out" || srcAttr == ".oc")) {
                    auto uIt = mrUtils.find(srcNode);
                    if (uIt != mrUtils.end() && uIt->second.type == "mib_cie_d" && uIt->second.hasTemperature) {
                        const float inten = uIt->second.hasIntensity ? uIt->second.intensity : 1.f;
                        if (EvalMibCieD(uIt->second.temperature, inten, resolvedCol)) {
                            haveResolved = true;
                            nodeColorAttrs[srcNode][srcAttr] = resolvedCol;
                        }
                    }
                }
                if (haveResolved) {
                    if (isDiffusePlug) {
                        dstShader->diffuse.has = true;
                        dstShader->diffuse.v = resolvedCol;
                        dstShader->diffuseConnectedFrom = src;
                    } else if (isSpecularPlug) {
                        dstShader->specular.has = true;
                        dstShader->specular.v = resolvedCol;
                        if (dstAttr == ".S04") {
                            dstShader->reflective.has = true;
                            dstShader->reflective.v = resolvedCol;
                        }
                    } else if (isAmbientPlug) {
                        dstShader->ambient.has = true;
                        dstShader->ambient.v = resolvedCol;
                    } else if (isEmissivePlug) {
                        dstShader->emissive.has = true;
                        dstShader->emissive.v = resolvedCol;
                    } else if (isTransparentPlug) {
                        dstShader->transparent.has = true;
                        dstShader->transparent.v = resolvedCol;
                    }
                } else if (isDiffusePlug && !dstShader->diffuse.has) {
                    dstShader->diffuseConnectedFrom = src;
                }
            }
        }
    };

    auto cmdIsBlank = [](const std::string &s) -> bool {
        for (char c : s) {
            if (c != ' ' && c != '\t' && c != '\n' && c != '\r') {
                return false;
            }
        }
        return true;
    };

    // Stream file; accumulate until ';' for each MEL command (geometry cmds can be multi-MB).
    std::string cmd;
    cmd.reserve(1 << 20);
    char buf[1 << 16];
    while (size_t nread = stream->Read(buf, 1, sizeof(buf))) {
        for (size_t i = 0; i < nread; ++i) {
            const char ch = buf[i];
            if (ch == ';') {
                // Trim leading whitespace; also peel full-line // comments that may have
                // been buffered before the first real MEL statement (header block).
                size_t start = 0;
                while (start < cmd.size()) {
                    while (start < cmd.size() && (cmd[start] == ' ' || cmd[start] == '\t' || cmd[start] == '\n' ||
                                                         cmd[start] == '\r')) {
                        ++start;
                    }
                    if (start + 1 < cmd.size() && cmd[start] == '/' && cmd[start + 1] == '/') {
                        // Capture //Maya ASCII <ver> scene when present.
                        if (mayaVersion.empty() && cmd.compare(start, 13, "//Maya ASCII ") == 0) {
                            size_t vs = start + 13;
                            size_t ve = vs;
                            while (ve < cmd.size() && cmd[ve] != ' ' && cmd[ve] != '\n' && cmd[ve] != '\r') {
                                ++ve;
                            }
                            if (ve > vs) {
                                mayaVersion = cmd.substr(vs, ve - vs);
                            }
                        }
                        while (start < cmd.size() && cmd[start] != '\n') {
                            ++start;
                        }
                        continue;
                    }
                    break;
                }
                std::string one = cmd.substr(start);
                cmd.clear();

                if (one.empty() || (one.size() >= 2 && one[0] == '/' && one[1] == '/')) {
                    continue;
                }

                if (one.compare(0, 11, "createNode ") == 0) {
                    finishAttr();
                    ++createNodeCount;
                    curXform = nullptr;
                    curMesh = nullptr;
                    curShader = nullptr;
                    curNodeName.clear();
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
                        ++createNodeOtherCount;
                        continue;
                    }
                    curNodeName = name;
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
                    } else if (type == "lambert" || type == "phong" || type == "phongE" || type == "blinn" ||
                               type == "mia_material_x" || type == "mia_material") {
                        ShaderData sh;
                        sh.name = name;
                        sh.type = type;
                        shaders.push_back(std::move(sh));
                        curShader = &shaders.back();
                    } else if (type == "mib_cie_d") {
                        MrUtilData u;
                        u.type = type;
                        mrUtils[name] = u;
                        ++createNodeOtherCount;
                    } else {
                        // shadingEngine / utilities / other: keep curNodeName for float3 cache
                        ++createNodeOtherCount;
                    }
                } else if (one.compare(0, 7, "setAttr") == 0) {
                    ++setAttrCount;
                    handleSetAttr(one);
                } else if (one.compare(0, 12, "connectAttr ") == 0) {
                    ++connectAttrCount;
                    handleConnectAttr(one);
                } else if (one.compare(0, 8, "requires") == 0) {
                    ++requiresCount;
                    if (one.compare(0, 14, "requires maya ") == 0) {
                        const size_t q = one.find('"');
                        const size_t q2 = (q == std::string::npos) ? std::string::npos : one.find('"', q + 1);
                        if (q != std::string::npos && q2 != std::string::npos) {
                            mayaVersion = one.substr(q + 1, q2 - q - 1);
                        }
                    }
                } else if (one.compare(0, 11, "currentUnit") == 0) {
                    unitsLine = one;
                } else if (one.compare(0, 8, "fileInfo") == 0) {
                    ++fileInfoCount;
                    if (one.find("fileInfo \"product\"") != std::string::npos) {
                        const size_t q1 = one.find('"');
                        const size_t q2 = one.find('"', q1 + 1);
                        const size_t q3 = one.find('"', q2 + 1);
                        const size_t q4 = one.find('"', q3 + 1);
                        if (q3 != std::string::npos && q4 != std::string::npos) {
                            product = one.substr(q3 + 1, q4 - q3 - 1);
                        }
                    }
                } else {
                    ++otherCmdCount;
                }
            } else {
                // Skip // comment lines that start at blank accumulator / after newline.
                if (ch == '/' && cmdIsBlank(cmd)) {
                    cmd.push_back(ch);
                    continue;
                }
                if (ch == '/' && !cmd.empty() && cmd.back() == '/') {
                    bool prefixBlank = true;
                    for (size_t k = 0; k + 1 < cmd.size(); ++k) {
                        const char c = cmd[k];
                        if (c != ' ' && c != '\t' && c != '\n' && c != '\r') {
                            prefixBlank = false;
                            break;
                        }
                    }
                    if (prefixBlank) {
                        std::string line = "//";
                        while (i + 1 < nread && buf[i + 1] != '\n') {
                            ++i;
                            line.push_back(buf[i]);
                        }
                        if (mayaVersion.empty() && line.compare(0, 13, "//Maya ASCII ") == 0) {
                            size_t vs = 13;
                            size_t ve = vs;
                            while (ve < line.size() && line[ve] != ' ' && line[ve] != '\r') {
                                ++ve;
                            }
                            if (ve > vs) {
                                mayaVersion = line.substr(vs, ve - vs);
                            }
                        }
                        cmd.clear();
                        continue;
                    }
                }
                cmd.push_back(ch);
            }
        }
    }
    finishAttr();

    // Late-resolve mib_cie_d -> shader color if connectAttr ran before scalars, or S02 only.
    for (ShaderData &sh : shaders) {
        if (sh.diffuse.has || sh.diffuseConnectedFrom.empty()) {
            continue;
        }
        std::string srcNode, srcAttr;
        if (!SplitPlug(sh.diffuseConnectedFrom, srcNode, srcAttr)) {
            continue;
        }
        auto uIt = mrUtils.find(srcNode);
        if (uIt == mrUtils.end() || uIt->second.type != "mib_cie_d" || !uIt->second.hasTemperature) {
            continue;
        }
        const float inten = uIt->second.hasIntensity ? uIt->second.intensity : 1.f;
        aiColor3D col;
        if (EvalMibCieD(uIt->second.temperature, inten, col)) {
            sh.diffuse.has = true;
            sh.diffuse.v = col;
        }
    }

    // ---- Materials (default + authored shaders) ----
    std::unordered_map<std::string, unsigned int> shaderToMatIndex;
    std::vector<aiMaterial *> aiMats;
    uint64_t materialsWithDiffuse = 0;
    uint64_t materialsWithSpecular = 0;
    uint64_t materialsWithConnectedDiffuse = 0;
    {
        aiMaterial *def = new aiMaterial();
        aiString matName("MA_Default");
        def->AddProperty(&matName, AI_MATKEY_NAME);
        aiMats.push_back(def);
    }
    for (const ShaderData &sh : shaders) {
        aiMaterial *mat = new aiMaterial();
        aiString matName(sh.name);
        mat->AddProperty(&matName, AI_MATKEY_NAME);
        {
            aiString shType(sh.type);
            mat->AddProperty(&shType, "$mat.mayaShaderType", 0, 0);
        }

        if (sh.diffuse.has) {
            aiColor3D c = sh.diffuse.v;
            // mia: diffuse_weight (S00) multiplies authored diffuse color when both present.
            if (sh.diffuseWeight.has) {
                c.r *= sh.diffuseWeight.v;
                c.g *= sh.diffuseWeight.v;
                c.b *= sh.diffuseWeight.v;
            }
            mat->AddProperty(&c, 1, AI_MATKEY_COLOR_DIFFUSE);
            mat->AddProperty(&c, 1, AI_MATKEY_BASE_COLOR);
            ++materialsWithDiffuse;
        }
        if (sh.ambient.has) {
            aiColor3D c = sh.ambient.v;
            mat->AddProperty(&c, 1, AI_MATKEY_COLOR_AMBIENT);
        }
        if (sh.specular.has) {
            aiColor3D c = sh.specular.v;
            mat->AddProperty(&c, 1, AI_MATKEY_COLOR_SPECULAR);
            ++materialsWithSpecular;
        }
        if (sh.emissive.has) {
            aiColor3D c = sh.emissive.v;
            mat->AddProperty(&c, 1, AI_MATKEY_COLOR_EMISSIVE);
        }
        if (sh.reflective.has) {
            aiColor3D c = sh.reflective.v;
            mat->AddProperty(&c, 1, AI_MATKEY_COLOR_REFLECTIVE);
        }
        if (sh.transparent.has) {
            aiColor3D c = sh.transparent.v;
            mat->AddProperty(&c, 1, AI_MATKEY_COLOR_TRANSPARENT);
            const float opacity = 1.f - (c.r + c.g + c.b) / 3.f;
            mat->AddProperty(&opacity, 1, AI_MATKEY_OPACITY);
        }
        if (sh.reflectivity.has) {
            float r = sh.reflectivity.v;
            mat->AddProperty(&r, 1, AI_MATKEY_REFLECTIVITY);
        }
        if (sh.shininess.has) {
            float s = sh.shininess.v;
            mat->AddProperty(&s, 1, AI_MATKEY_SHININESS);
        }
        if (sh.diffuseWeight.has) {
            float w = sh.diffuseWeight.v;
            mat->AddProperty(&w, 1, "$mat.mayaDiffuseWeight", 0, 0);
        }
        if (sh.reflGloss.has) {
            float g = sh.reflGloss.v;
            mat->AddProperty(&g, 1, "$mat.mayaReflGloss", 0, 0);
        }
        if (!sh.diffuseConnectedFrom.empty()) {
            aiString src(sh.diffuseConnectedFrom);
            mat->AddProperty(&src, "$mat.mayaDiffuseConnectedFrom", 0, 0);
            ++materialsWithConnectedDiffuse;
            // If driven by mib_cie_d, also record authored intensity (even when emit used 1).
            std::string srcNode, srcAttr;
            if (SplitPlug(sh.diffuseConnectedFrom, srcNode, srcAttr)) {
                auto uIt = mrUtils.find(srcNode);
                if (uIt != mrUtils.end() && uIt->second.type == "mib_cie_d") {
                    if (uIt->second.hasTemperature) {
                        float t = uIt->second.temperature;
                        mat->AddProperty(&t, 1, "$mat.mayaCieTemperature", 0, 0);
                    }
                    if (uIt->second.hasIntensity) {
                        float inten = uIt->second.intensity;
                        mat->AddProperty(&inten, 1, "$mat.mayaCieIntensity", 0, 0);
                    }
                }
            }
        }

        shaderToMatIndex[sh.name] = static_cast<unsigned int>(aiMats.size());
        aiMats.push_back(mat);
    }

    auto materialIndexForMesh = [&](const std::string &meshName) -> unsigned int {
        auto sgIt = meshToSG.find(meshName);
        if (sgIt == meshToSG.end()) {
            return 0;
        }
        // initialShadingGroup / unknown SG -> default
        auto shIt = sgToShader.find(sgIt->second);
        if (shIt == sgToShader.end()) {
            return 0;
        }
        auto mi = shaderToMatIndex.find(shIt->second);
        if (mi == shaderToMatIndex.end()) {
            return 0;
        }
        return mi->second;
    };

    // ---- Build aiMeshes from vt/ed/fc (+ optional uvsp/mu) ----
    struct BuiltMesh {
        size_t meshIndex = 0;
        std::string name;
        std::string parent;
        bool hasUVs = false;
    };
    std::vector<BuiltMesh> built;
    std::vector<aiMesh *> aiMeshes;

    uint64_t totalTris = 0;
    uint64_t totalVerts = 0;
    uint64_t facesDropped = 0;
    uint64_t facesAuthored = 0;
    uint64_t meshesWithUVs = 0;
    uint64_t meshesSkippedIncomplete = 0;
    uint64_t meshesWithUvsp = 0;
    uint64_t declaredVtTotal = 0;
    uint64_t declaredEdTotal = 0;
    uint64_t declaredFcTotal = 0;
    uint64_t parsedVtTotal = 0;
    uint64_t parsedEdTotal = 0;
    uint64_t parsedFcTotal = 0;
    uint64_t parsedUvTotal = 0;

    for (MeshData &md : meshes) {
        declaredVtTotal += md.declaredVt;
        declaredEdTotal += md.declaredEd;
        declaredFcTotal += md.declaredFc;
        parsedVtTotal += static_cast<uint64_t>(md.vertices.size());
        parsedEdTotal += static_cast<uint64_t>(md.edges.size());
        parsedFcTotal += static_cast<uint64_t>(md.faces.size());
        parsedUvTotal += static_cast<uint64_t>(md.uvs.size());
        if (!md.uvs.empty()) {
            ++meshesWithUvsp;
        }
        if (md.vertices.empty() || md.edges.empty() || md.faces.empty()) {
            ++meshesSkippedIncomplete;
            continue;
        }
        facesAuthored += static_cast<uint64_t>(md.faces.size());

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

        // Expand+emit UVs only when every authored face that has edge refs also has a
        // matching mu list. Partial UV coverage is left unresolved (no invented (0,0)).
        bool wantUV = !md.uvs.empty();
        if (wantUV) {
            for (const FaceData &fd : md.faces) {
                if (fd.edgeRefs.size() >= 3 && fd.uvRefs.size() != fd.edgeRefs.size()) {
                    wantUV = false;
                    break;
                }
            }
        }

        std::vector<aiVector3D> outPos;
        std::vector<aiVector3D> outUV;
        std::vector<aiFace> facesOut;
        outPos.reserve(wantUV ? md.faces.size() * 3 : md.vertices.size());
        if (wantUV) {
            outUV.reserve(md.faces.size() * 3);
        } else {
            outPos = md.vertices;
        }
        facesOut.reserve(md.faces.size() * 2);

        for (const FaceData &fd : md.faces) {
            const std::vector<int32_t> &refs = fd.edgeRefs;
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

            std::vector<unsigned int> cornerIdx(loop.size());
            if (wantUV) {
                if (fd.uvRefs.size() != loop.size()) {
                    ++facesDropped;
                    continue;
                }
                for (size_t ci = 0; ci < loop.size(); ++ci) {
                    const int32_t uvi = fd.uvRefs[ci];
                    if (uvi < 0 || static_cast<size_t>(uvi) >= md.uvs.size()) {
                        ok = false;
                        break;
                    }
                    cornerIdx[ci] = static_cast<unsigned int>(outPos.size());
                    outPos.push_back(md.vertices[static_cast<size_t>(loop[ci])]);
                    outUV.push_back(md.uvs[static_cast<size_t>(uvi)]);
                }
                if (!ok) {
                    ++facesDropped;
                    continue;
                }
            } else {
                for (size_t ci = 0; ci < loop.size(); ++ci) {
                    cornerIdx[ci] = static_cast<unsigned int>(loop[ci]);
                }
            }

            for (size_t k = 1; k + 1 < cornerIdx.size(); ++k) {
                aiFace face;
                face.mNumIndices = 3;
                face.mIndices = new unsigned int[3];
                face.mIndices[0] = cornerIdx[0];
                face.mIndices[1] = cornerIdx[k];
                face.mIndices[2] = cornerIdx[k + 1];
                facesOut.push_back(face);
            }
        }

        if (facesOut.empty()) {
            continue;
        }

        aiMesh *mesh = new aiMesh();
        mesh->mName.Set(md.name);
        mesh->mMaterialIndex = materialIndexForMesh(md.name);
        mesh->mPrimitiveTypes = aiPrimitiveType_TRIANGLE;
        mesh->mNumVertices = static_cast<unsigned int>(outPos.size());
        mesh->mVertices = new aiVector3D[mesh->mNumVertices];
        std::memcpy(mesh->mVertices, outPos.data(), sizeof(aiVector3D) * mesh->mNumVertices);
        if (wantUV && outUV.size() == outPos.size()) {
            mesh->mTextureCoords[0] = new aiVector3D[mesh->mNumVertices];
            mesh->mNumUVComponents[0] = 2;
            std::memcpy(mesh->mTextureCoords[0], outUV.data(), sizeof(aiVector3D) * mesh->mNumVertices);
            ++meshesWithUVs;
        }
        mesh->mNumFaces = static_cast<unsigned int>(facesOut.size());
        mesh->mFaces = new aiFace[mesh->mNumFaces];
        for (unsigned int fi = 0; fi < mesh->mNumFaces; ++fi) {
            mesh->mFaces[fi] = facesOut[fi];
            facesOut[fi].mIndices = nullptr;
        }

        BuiltMesh bm;
        bm.meshIndex = aiMeshes.size();
        bm.name = md.name;
        bm.parent = md.parent;
        bm.hasUVs = mesh->mTextureCoords[0] != nullptr;
        built.push_back(bm);
        aiMeshes.push_back(mesh);
        totalTris += mesh->mNumFaces;
        totalVerts += mesh->mNumVertices;
    }

    // ---- Scene graph ----
    pScene->mNumMaterials = static_cast<unsigned int>(aiMats.size());
    pScene->mMaterials = new aiMaterial *[aiMats.size()];
    for (size_t i = 0; i < aiMats.size(); ++i) {
        pScene->mMaterials[i] = aiMats[i];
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
        node->mMetaData->Add("MA_hasUVs", bm.hasUVs);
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

    const uint64_t fileBytes = static_cast<uint64_t>(stream->FileSize());
    const uint64_t geoChunkBytes = vtChunkBytes + edChunkBytes + fcChunkBytes + uvspChunkBytes;
    const double geoChunkPct =
            (fileBytes > 0) ? (100.0 * static_cast<double>(geoChunkBytes) / static_cast<double>(fileBytes)) : 0.0;
    const double faceDiscardPct =
            (facesAuthored > 0) ? (100.0 * static_cast<double>(facesDropped) / static_cast<double>(facesAuthored)) : 0.0;
    const uint64_t meshesSkippedEmit = static_cast<uint64_t>(meshes.size()) - static_cast<uint64_t>(aiMeshes.size());

    pScene->mMetaData = new aiMetadata();
    pScene->mMetaData->Add("MA_mayaVersion", aiString(mayaVersion));
    pScene->mMetaData->Add("MA_product", aiString(product));
    pScene->mMetaData->Add("MA_units", aiString(unitsLine));
    pScene->mMetaData->Add("MA_fileBytes", fileBytes);
    pScene->mMetaData->Add("MA_createNodeCount", createNodeCount);
    pScene->mMetaData->Add("MA_createNodeOtherCount", createNodeOtherCount);
    pScene->mMetaData->Add("MA_setAttrCount", setAttrCount);
    pScene->mMetaData->Add("MA_connectAttrCount", connectAttrCount);
    pScene->mMetaData->Add("MA_requiresCount", requiresCount);
    pScene->mMetaData->Add("MA_fileInfoCount", fileInfoCount);
    pScene->mMetaData->Add("MA_otherCmdCount", otherCmdCount);
    pScene->mMetaData->Add("MA_vtChunkCount", vtChunkCount);
    pScene->mMetaData->Add("MA_edChunkCount", edChunkCount);
    pScene->mMetaData->Add("MA_fcChunkCount", fcChunkCount);
    pScene->mMetaData->Add("MA_uvspChunkCount", uvspChunkCount);
    pScene->mMetaData->Add("MA_vtChunkBytes", vtChunkBytes);
    pScene->mMetaData->Add("MA_edChunkBytes", edChunkBytes);
    pScene->mMetaData->Add("MA_fcChunkBytes", fcChunkBytes);
    pScene->mMetaData->Add("MA_uvspChunkBytes", uvspChunkBytes);
    pScene->mMetaData->Add("MA_geoChunkBytes", geoChunkBytes);
    pScene->mMetaData->Add("MA_geoChunkPercent", geoChunkPct);
    pScene->mMetaData->Add("MA_transformCount", static_cast<uint64_t>(xforms.size()));
    pScene->mMetaData->Add("MA_meshCount", static_cast<uint64_t>(meshes.size()));
    pScene->mMetaData->Add("MA_meshesEmitted", static_cast<uint64_t>(aiMeshes.size()));
    pScene->mMetaData->Add("MA_meshesSkippedIncomplete", meshesSkippedIncomplete);
    pScene->mMetaData->Add("MA_meshesSkippedEmit", meshesSkippedEmit);
    pScene->mMetaData->Add("MA_declaredVt", declaredVtTotal);
    pScene->mMetaData->Add("MA_declaredEd", declaredEdTotal);
    pScene->mMetaData->Add("MA_declaredFc", declaredFcTotal);
    pScene->mMetaData->Add("MA_parsedVt", parsedVtTotal);
    pScene->mMetaData->Add("MA_parsedEd", parsedEdTotal);
    pScene->mMetaData->Add("MA_parsedFc", parsedFcTotal);
    pScene->mMetaData->Add("MA_parsedUv", parsedUvTotal);
    pScene->mMetaData->Add("MA_verticesEmitted", totalVerts);
    pScene->mMetaData->Add("MA_trianglesEmitted", totalTris);
    pScene->mMetaData->Add("MA_facesAuthored", facesAuthored);
    pScene->mMetaData->Add("MA_facesDropped", facesDropped);
    pScene->mMetaData->Add("MA_faceDiscardPercent", faceDiscardPct);
    pScene->mMetaData->Add("MA_geometryDecoded", !aiMeshes.empty());
    pScene->mMetaData->Add("MA_meshesWithUvsp", meshesWithUvsp);
    pScene->mMetaData->Add("MA_meshesWithUVs", meshesWithUVs);
    pScene->mMetaData->Add("MA_shaderCount", static_cast<uint64_t>(shaders.size()));
    pScene->mMetaData->Add("MA_materialCount", static_cast<uint64_t>(aiMats.size()));
    pScene->mMetaData->Add("MA_materialsWithDiffuse", materialsWithDiffuse);
    pScene->mMetaData->Add("MA_materialsWithSpecular", materialsWithSpecular);
    pScene->mMetaData->Add("MA_materialsWithConnectedDiffuse", materialsWithConnectedDiffuse);
    pScene->mMetaData->Add("MA_meshShadingBindings", static_cast<uint64_t>(meshToSG.size()));

    {
        std::ostringstream oss;
        oss << "MA: '" << pFile << "' maya='" << (mayaVersion.empty() ? "?" : mayaVersion)
            << "' fileBytes=" << fileBytes << " geoChunkPct=" << geoChunkPct
            << " vt/ed/fcChunks=" << vtChunkCount << "/" << edChunkCount << "/" << fcChunkCount
            << " meshesEmitted=" << aiMeshes.size() << " verts=" << totalVerts << " tris=" << totalTris
            << " facesDropped=" << facesDropped << " (" << faceDiscardPct << "%)"
            << " meshesWithUVs=" << meshesWithUVs << " materials=" << aiMats.size()
            << " withDiffuse=" << materialsWithDiffuse << " withSpecular=" << materialsWithSpecular;
        ASSIMP_LOG_INFO(oss.str());
    }
}

} // namespace Assimp

#endif // !! ASSIMP_BUILD_NO_MA_IMPORTER
