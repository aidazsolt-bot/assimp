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
 *  Experimental Maya ASCII (.ma) importer — hierarchy + mesh size metadata.
 *  Vertex/edge/face array decode is not implemented yet (see doc/MAYA.md).
 */

#ifndef ASSIMP_BUILD_NO_MA_IMPORTER

#include "MAImporter.h"

#include <assimp/importerdesc.h>
#include <assimp/material.h>
#include <assimp/metadata.h>
#include <assimp/scene.h>
#include <assimp/DefaultLogger.hpp>
#include <assimp/IOSystem.hpp>
#include <assimp/Importer.hpp>

#include <cstdio>
#include <cstring>
#include <memory>
#include <sstream>

namespace Assimp {

static const aiImporterDesc desc = {
    "Maya ASCII Importer (experimental)",
    "",
    "",
    "Reads .ma headers and createNode hierarchy; mesh .vt/.ed/.fc decode TBD. "
    "See doc/MAYA.md. .mb not supported.",
    aiImporterFlags_SupportTextFlavour,
    0,
    0,
    0,
    0,
    "ma"
};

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
static std::string MatchQuoted(const std::string &s, const char *key) {
    const std::string pat = std::string(key) + " \"";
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

static uint64_t MatchSizeAttr(const std::string &s, const char *attr) {
    // setAttr -s N ".vt";
    const std::string needle = std::string("\".") + attr + "\"";
    if (s.find(needle) == std::string::npos) {
        return 0;
    }
    const size_t ps = s.find("-s ");
    if (ps == std::string::npos) {
        return 0;
    }
    unsigned long long v = 0;
    if (std::sscanf(s.c_str() + ps, "-s %llu", &v) == 1) {
        return static_cast<uint64_t>(v);
    }
    return 0;
}

// ------------------------------------------------------------------------------------------------
void MAImporter::InternReadFile(const std::string &pFile, aiScene *pScene, IOSystem *pIOHandler) {
    std::unique_ptr<IOStream> stream(pIOHandler->Open(pFile, "rb"));
    if (!stream) {
        throw DeadlyImportError("MA: failed to open file ", pFile);
    }

    // Stream line-oriented parse (Hydralisk_ma.ma is ~605 MiB — do not slurp).
    std::vector<NodeRec> nodes;
    nodes.reserve(128);
    std::unordered_map<std::string, size_t> indexByName;
    NodeRec *current = nullptr;

    std::string mayaVersion;
    std::string product;
    std::string unitsLine;
    uint64_t createNodeCount = 0;
    uint64_t meshNodeCount = 0;
    uint64_t transformNodeCount = 0;
    uint64_t vtTotal = 0;
    uint64_t fcTotal = 0;

    std::string line;
    line.reserve(4096);
    char buf[8192];
    std::string carry;

    auto flushLine = [&](std::string &raw) {
        // Strip CR
        while (!raw.empty() && (raw.back() == '\r' || raw.back() == '\n')) {
            raw.pop_back();
        }
        std::string s = raw;
        // Trim leading whitespace for command detect
        size_t i = 0;
        while (i < s.size() && (s[i] == ' ' || s[i] == '\t')) {
            ++i;
        }
        const char *cmd = s.c_str() + i;

        if (std::strncmp(cmd, "requires maya ", 14) == 0) {
            mayaVersion = MatchQuoted(s, "maya");
            if (mayaVersion.empty()) {
                // requires maya "2009";
                const size_t q = s.find('"');
                if (q != std::string::npos) {
                    const size_t q2 = s.find('"', q + 1);
                    if (q2 != std::string::npos) {
                        mayaVersion = s.substr(q + 1, q2 - q - 1);
                    }
                }
            }
        } else if (std::strncmp(cmd, "currentUnit", 11) == 0) {
            unitsLine = s.substr(i);
        } else if (std::strncmp(cmd, "fileInfo \"product\"", 18) == 0 ||
                   std::strncmp(cmd, "fileInfo \"version\"", 18) == 0) {
            if (product.empty() && s.find("\"product\"") != std::string::npos) {
                const size_t q = s.find('"', s.find("\"product\"") + 9);
                // fileInfo "product" "Maya Unlimited 2009";
                size_t q1 = s.find('"');
                q1 = s.find('"', q1 + 1);
                const size_t q2 = s.find('"', q1 + 1);
                const size_t q3 = s.find('"', q2 + 1);
                if (q2 != std::string::npos && q3 != std::string::npos) {
                    product = s.substr(q2 + 1, q3 - q2 - 1);
                }
            }
        } else if (std::strncmp(cmd, "createNode ", 11) == 0) {
            ++createNodeCount;
            NodeRec rec;
            // createNode TYPE ...
            {
                const char *p = cmd + 11;
                while (*p == ' ') {
                    ++p;
                }
                const char *e = p;
                while (*e && *e != ' ' && *e != '\t') {
                    ++e;
                }
                rec.type.assign(p, e);
            }
            rec.name = MatchQuoted(s, "-n");
            rec.parent = MatchQuoted(s, "-p");
            rec.isSharedDefault = (s.find(" -s ") != std::string::npos || s.find("\t-s ") != std::string::npos ||
                                   s.find("createNode " + rec.type + " -s ") != std::string::npos);
            if (rec.type == "mesh") {
                ++meshNodeCount;
            } else if (rec.type == "transform") {
                ++transformNodeCount;
            }
            if (!rec.name.empty()) {
                indexByName[rec.name] = nodes.size();
                nodes.push_back(std::move(rec));
                current = &nodes.back();
            } else {
                current = nullptr;
            }
        } else if (current != nullptr && std::strncmp(cmd, "setAttr", 7) == 0) {
            if (current->type == "mesh") {
                if (uint64_t n = MatchSizeAttr(s, "vt")) {
                    current->vtCount = n;
                    vtTotal += n;
                }
                if (uint64_t n = MatchSizeAttr(s, "ed")) {
                    current->edCount = n;
                }
                if (uint64_t n = MatchSizeAttr(s, "fc")) {
                    current->fcCount = n;
                    fcTotal += n;
                }
            }
            if (s.find("GoZBrushID") != std::string::npos && s.find("-type \"string\"") != std::string::npos) {
                const size_t t = s.rfind('"');
                if (t != std::string::npos) {
                    const size_t t0 = s.rfind('"', t - 1);
                    if (t0 != std::string::npos) {
                        current->gozBrushId = s.substr(t0 + 1, t - t0 - 1);
                    }
                }
            }
        }
    };

    while (size_t n = stream->Read(buf, 1, sizeof(buf))) {
        carry.append(buf, n);
        size_t start = 0;
        for (;;) {
            const size_t nl = carry.find('\n', start);
            if (nl == std::string::npos) {
                carry.erase(0, start);
                break;
            }
            line.assign(carry, start, nl - start);
            start = nl + 1;
            flushLine(line);
        }
    }
    if (!carry.empty()) {
        flushLine(carry);
    }

    {
        std::ostringstream oss;
        oss << "MA: '" << pFile << "' maya='" << (mayaVersion.empty() ? "?" : mayaVersion)
            << "' createNodes=" << createNodeCount << " transforms=" << transformNodeCount
            << " meshes=" << meshNodeCount << " vtDeclared=" << vtTotal << " fcDeclared=" << fcTotal
            << " - mesh array decode not implemented yet";
        ASSIMP_LOG_INFO(oss.str());
    }

    pScene->mFlags |= AI_SCENE_FLAGS_INCOMPLETE;
    pScene->mRootNode = new aiNode();
    pScene->mRootNode->mName.Set("MA_Root");
    pScene->mNumMaterials = 1;
    pScene->mMaterials = new aiMaterial *[1];
    pScene->mMaterials[0] = new aiMaterial();
    {
        aiString matName("MA_Default");
        pScene->mMaterials[0]->AddProperty(&matName, AI_MATKEY_NAME);
    }

    pScene->mMetaData = new aiMetadata();
    pScene->mMetaData->Add("MA_mayaVersion", aiString(mayaVersion));
    pScene->mMetaData->Add("MA_product", aiString(product));
    pScene->mMetaData->Add("MA_units", aiString(unitsLine));
    pScene->mMetaData->Add("MA_createNodeCount", createNodeCount);
    pScene->mMetaData->Add("MA_transformCount", transformNodeCount);
    pScene->mMetaData->Add("MA_meshCount", meshNodeCount);
    pScene->mMetaData->Add("MA_vtDeclaredTotal", vtTotal);
    pScene->mMetaData->Add("MA_fcDeclaredTotal", fcTotal);
    pScene->mMetaData->Add("MA_geometryDecoded", false);

    // Build a flat list of interesting nodes (skip default cameras/lights shared -s) as children of root.
    // Full parenting via -p is recorded in metadata; deep tree wiring comes with mesh decode.
    std::vector<size_t> emit;
    for (size_t i = 0; i < nodes.size(); ++i) {
        const NodeRec &n = nodes[i];
        if (n.isSharedDefault) {
            continue;
        }
        if (n.type != "transform" && n.type != "mesh") {
            continue;
        }
        emit.push_back(i);
    }

    pScene->mRootNode->mNumChildren = static_cast<unsigned int>(emit.size());
    if (!emit.empty()) {
        pScene->mRootNode->mChildren = new aiNode *[emit.size()];
    }
    for (size_t ci = 0; ci < emit.size(); ++ci) {
        const NodeRec &n = nodes[emit[ci]];
        aiNode *node = new aiNode();
        node->mName.Set(n.name);
        node->mParent = pScene->mRootNode;
        node->mMetaData = new aiMetadata();
        node->mMetaData->Add("MA_nodeType", aiString(n.type));
        if (!n.parent.empty()) {
            node->mMetaData->Add("MA_parentName", aiString(n.parent));
        }
        if (n.type == "mesh") {
            node->mMetaData->Add("MA_vtCount", n.vtCount);
            node->mMetaData->Add("MA_edCount", n.edCount);
            node->mMetaData->Add("MA_fcCount", n.fcCount);
        }
        if (!n.gozBrushId.empty()) {
            node->mMetaData->Add("MA_GoZBrushID", aiString(n.gozBrushId));
        }
        pScene->mRootNode->mChildren[ci] = node;
    }
}

} // namespace Assimp

#endif // !! ASSIMP_BUILD_NO_MA_IMPORTER
