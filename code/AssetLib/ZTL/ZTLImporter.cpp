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

/** @file ZTLImporter.cpp
 *  Experimental ZBrush Tool (.ztl) importer.
 */

#ifndef ASSIMP_BUILD_NO_ZTL_IMPORTER

#include "ZTLImporter.h"

#include <assimp/ByteSwapper.h>
#include <assimp/DefaultLogger.hpp>
#include <assimp/IOSystem.hpp>
#include <assimp/importerdesc.h>
#include <assimp/material.h>
#include <assimp/metadata.h>
#include <assimp/scene.h>

#include <cstring>
#include <memory>
#include <sstream>

namespace Assimp {
namespace {

// File magic observed on ZBrush 4.x tools (ASCII, null-padded copyright follows).
static constexpr char kMagic[] = "ZBrush File";
static constexpr size_t kMagicLen = sizeof(kMagic) - 1;

// Little-endian block framing (community RE notes; see JensRestemeier/zbrformat).
static constexpr uint32_t kBlockStart = 0x00018003u;
static constexpr uint32_t kBlockEnd = 0x00008803u;

// Mesh wrapper / codec tags seen around duplicated vertex-count markers.
static constexpr uint16_t kTagMeshOuter = 3;
static constexpr uint16_t kTagMeshCodec = 6;

static constexpr aiImporterDesc desc = {
        "ZBrush Tool (ZTL) Importer",
        "",
        "",
        "Experimental: proprietary format; position codec incomplete.",
        aiImporterFlags_SupportBinaryFlavour | aiImporterFlags_LimitedSupport | aiImporterFlags_Experimental,
        0,
        0,
        0,
        0,
        "ztl" };

static uint32_t ReadU32LE(const char *p) {
    uint32_t v = 0;
    std::memcpy(&v, p, 4);
    AI_SWAP4(v);
    return v;
}

static uint16_t ReadU16LE(const char *p) {
    uint16_t v = 0;
    std::memcpy(&v, p, 2);
    AI_SWAP2(v);
    return v;
}

static std::string ReadCString(const char *begin, const char *end) {
    const char *p = begin;
    while (p < end && *p != '\0') {
        ++p;
    }
    return std::string(begin, p);
}

static bool RecordLooksValid(const char *buffer, size_t length, size_t offset, uint32_t recordSize) {
    if (offset + 10 > length || recordSize < 14) {
        return false;
    }
    if (offset + static_cast<size_t>(recordSize) > length) {
        return false;
    }
    if (ReadU32LE(buffer + offset) != kBlockStart) {
        return false;
    }
    const size_t endOff = offset + static_cast<size_t>(recordSize) - 4;
    return ReadU32LE(buffer + endOff) == kBlockEnd;
}

} // namespace

// ------------------------------------------------------------------------------------------------
ZTLImporter::ZTLImporter() = default;

// ------------------------------------------------------------------------------------------------
ZTLImporter::~ZTLImporter() = default;

// ------------------------------------------------------------------------------------------------
bool ZTLImporter::LooksLikeZTL(const char *buffer, size_t length) {
    if (buffer == nullptr || length < kMagicLen) {
        return false;
    }
    return std::memcmp(buffer, kMagic, kMagicLen) == 0;
}

// ------------------------------------------------------------------------------------------------
bool ZTLImporter::CanRead(const std::string &pFile, IOSystem *pIOHandler, bool /*checkSig*/) const {
    if (pIOHandler == nullptr) {
        return false;
    }
    std::unique_ptr<IOStream> stream(pIOHandler->Open(pFile, "rb"));
    if (!stream) {
        return false;
    }
    char head[64] = {};
    const size_t read = stream->Read(head, 1, sizeof(head));
    return LooksLikeZTL(head, read);
}

// ------------------------------------------------------------------------------------------------
const aiImporterDesc *ZTLImporter::GetInfo() const {
    return &desc;
}

// ------------------------------------------------------------------------------------------------
ZTLImporter::HeaderInfo ZTLImporter::ParseHeader(const char *buffer, size_t length) {
    HeaderInfo info;
    if (!LooksLikeZTL(buffer, length)) {
        throw DeadlyImportError("ZTL: missing 'ZBrush File' magic");
    }

    const char *const end = buffer + length;
    info.copyright = ReadCString(buffer, end);

    // After the copyright C-string there is a short opaque prefix, then the
    // reversed extension marker "LTZ" and a version string such as "4.31".
    const char *ltz = nullptr;
    for (const char *p = buffer + info.copyright.size(); p + 3 < end; ++p) {
        if (p[0] == 'L' && p[1] == 'T' && p[2] == 'Z') {
            ltz = p;
            break;
        }
        if (static_cast<size_t>(p - buffer) > 256) {
            break;
        }
    }
    if (ltz != nullptr && ltz + 4 < end) {
        const char *ver = ltz + 4;
        while (ver < end && ver < ltz + 16 && (*ver < 0x20 || *ver > 0x7e)) {
            ++ver;
        }
        if (ver < end && *ver >= '0' && *ver <= '9') {
            info.version = ReadCString(ver, end);
        }
    }

    for (size_t i = 0; i + 4 <= length; ++i) {
        if (ReadU32LE(buffer + i) == kBlockStart) {
            info.dataOffset = i;
            break;
        }
        if (i > 512) {
            break;
        }
    }
    return info;
}

// ------------------------------------------------------------------------------------------------
std::vector<ZTLImporter::BlockInfo> ZTLImporter::ScanBlocks(const char *buffer, size_t length, size_t startOffset) {
    std::vector<BlockInfo> blocks;
    if (buffer == nullptr || startOffset >= length) {
        return blocks;
    }

    for (size_t i = startOffset; i + 10 <= length;) {
        if (ReadU32LE(buffer + i) != kBlockStart) {
            ++i;
            continue;
        }
        BlockInfo b;
        b.offset = i;
        b.tag = ReadU16LE(buffer + i + 4);
        b.size = ReadU32LE(buffer + i + 6);
        blocks.push_back(b);
        i += 4;
        if (blocks.size() > 500000) {
            ASSIMP_LOG_WARN("ZTL: block scan capped (file may be corrupt)");
            break;
        }
    }
    return blocks;
}

// ------------------------------------------------------------------------------------------------
std::vector<ZTLImporter::MeshChunk> ZTLImporter::FindMeshChunks(const char *buffer, size_t length) {
    std::vector<MeshChunk> chunks;
    if (buffer == nullptr || length < 64) {
        return chunks;
    }

    // Pattern (Hydralisk ZBrush 4.x / companion OBJ vertex counts):
    //   START tag=3 recordLen
    //     u32 unknownA (often 1024)
    //     u32 12
    //     u8  1
    //     u32 NV
    //     u32 NV          // duplicated vertex count
    //     u8  1           // separator before nested codec block
    //     START tag=6 recordLen
    //       u32 NV*12     // claimed uncompressed float3 byte count
    //       u16 12        // element size
    //       u16 12        // stride
    //       u32 1
    //       [encoded payload ...]
    //       END
    //     END
    for (size_t i = 0; i + 48 < length;) {
        if (ReadU32LE(buffer + i) != kBlockStart) {
            ++i;
            continue;
        }
        const uint16_t tag = ReadU16LE(buffer + i + 4);
        const uint32_t recordSize = ReadU32LE(buffer + i + 6);
        if (tag != kTagMeshOuter || !RecordLooksValid(buffer, length, i, recordSize)) {
            ++i;
            continue;
        }

        const size_t payload = i + 10;
        // Layout: u32 unknownA, u32 12, u8 1, u32 NV, u32 NV, u8 1, then nested START.
        if (payload + 18 > length) {
            ++i;
            continue;
        }
        const uint32_t fieldTwelve = ReadU32LE(buffer + payload + 4);
        const uint8_t fieldOne = static_cast<uint8_t>(buffer[payload + 8]);
        const uint32_t nv0 = ReadU32LE(buffer + payload + 9);
        const uint32_t nv1 = ReadU32LE(buffer + payload + 13);
        const uint8_t sep = static_cast<uint8_t>(buffer[payload + 17]);
        if (fieldTwelve != 12 || fieldOne != 1 || sep != 1 || nv0 == 0 || nv0 != nv1 || nv0 > 50000000u) {
            ++i;
            continue;
        }

        const size_t afterCounts = payload + 18;
        if (afterCounts + 10 > length || ReadU32LE(buffer + afterCounts) != kBlockStart) {
            ++i;
            continue;
        }
        const uint16_t innerTag = ReadU16LE(buffer + afterCounts + 4);
        const uint32_t innerSize = ReadU32LE(buffer + afterCounts + 6);
        if (innerTag != kTagMeshCodec || !RecordLooksValid(buffer, length, afterCounts, innerSize)) {
            ++i;
            continue;
        }

        const size_t innerPayload = afterCounts + 10;
        if (innerPayload + 12 > length) {
            ++i;
            continue;
        }
        const uint32_t uncompressed = ReadU32LE(buffer + innerPayload);
        const uint16_t elem = ReadU16LE(buffer + innerPayload + 4);
        const uint16_t stride = ReadU16LE(buffer + innerPayload + 6);
        const uint32_t flag = ReadU32LE(buffer + innerPayload + 8);
        const uint64_t expect = static_cast<uint64_t>(nv0) * 12ull;
        if (uncompressed != expect || elem != 12 || stride != 12 || flag != 1) {
            ++i;
            continue;
        }

        MeshChunk chunk;
        chunk.vertexCount = nv0;
        chunk.outerOffset = i;
        chunk.innerOffset = afterCounts;
        chunk.uncompressedBytes = uncompressed;
        chunk.elementBytes = elem;
        chunk.strideBytes = stride;
        chunk.payloadOffset = innerPayload + 12;
        // Payload runs until the inner END marker.
        const size_t innerEnd = afterCounts + static_cast<size_t>(innerSize) - 4;
        if (chunk.payloadOffset > innerEnd) {
            ++i;
            continue;
        }
        chunk.payloadBytes = innerEnd - chunk.payloadOffset;
        chunks.push_back(chunk);

        // Jump past this outer record to avoid re-scanning nested starts.
        i += static_cast<size_t>(recordSize);
    }
    return chunks;
}

// ------------------------------------------------------------------------------------------------
void ZTLImporter::InternReadFile(const std::string &pFile, aiScene *pScene, IOSystem *pIOHandler) {
    std::unique_ptr<IOStream> file(pIOHandler->Open(pFile, "rb"));
    if (!file) {
        throw DeadlyImportError("ZTL: failed to open file ", pFile);
    }

    const size_t fileSize = static_cast<size_t>(file->FileSize());
    if (fileSize < kMagicLen + 16) {
        throw DeadlyImportError("ZTL: file too small");
    }

    std::vector<char> buffer(fileSize);
    if (file->Read(buffer.data(), 1, fileSize) != fileSize) {
        throw DeadlyImportError("ZTL: failed to read file ", pFile);
    }

    const HeaderInfo header = ParseHeader(buffer.data(), buffer.size());
    const std::vector<BlockInfo> blocks = ScanBlocks(buffer.data(), buffer.size(), header.dataOffset);
    const std::vector<MeshChunk> meshes = FindMeshChunks(buffer.data(), buffer.size());

    {
        std::ostringstream oss;
        oss << "ZTL: '" << pFile << "' version='" << (header.version.empty() ? "?" : header.version)
            << "' size=" << fileSize << " blocks=" << blocks.size() << " meshChunks=" << meshes.size()
            << " - position codec not decoded yet (chunk headers only)";
        ASSIMP_LOG_WARN(oss.str());
    }

    pScene->mFlags |= AI_SCENE_FLAGS_INCOMPLETE;
    pScene->mRootNode = new aiNode();
    pScene->mRootNode->mName.Set("ZTL_Root");
    pScene->mNumMeshes = 0;
    pScene->mMeshes = nullptr;
    pScene->mNumMaterials = 1;
    pScene->mMaterials = new aiMaterial *[1];
    pScene->mMaterials[0] = new aiMaterial();
    aiString matName("ZTL_Placeholder");
    pScene->mMaterials[0]->AddProperty(&matName, AI_MATKEY_NAME);

    pScene->mMetaData = new aiMetadata();
    pScene->mMetaData->Add("ZTL_copyright", aiString(header.copyright));
    if (!header.version.empty()) {
        pScene->mMetaData->Add("ZTL_version", aiString(header.version));
    }
    pScene->mMetaData->Add("ZTL_blockCount", static_cast<uint64_t>(blocks.size()));
    pScene->mMetaData->Add("ZTL_meshChunkCount", static_cast<uint64_t>(meshes.size()));
    pScene->mMetaData->Add("ZTL_geometryDecoded", false);

    if (!meshes.empty()) {
        pScene->mRootNode->mNumChildren = static_cast<unsigned int>(meshes.size());
        pScene->mRootNode->mChildren = new aiNode *[meshes.size()];
        for (size_t mi = 0; mi < meshes.size(); ++mi) {
            const MeshChunk &chunk = meshes[mi];
            aiNode *node = new aiNode();
            {
                std::ostringstream name;
                name << "ZTL_SubTool_" << mi;
                node->mName.Set(name.str());
            }
            node->mParent = pScene->mRootNode;
            node->mMetaData = new aiMetadata();
            node->mMetaData->Add("ZTL_vertexCount", static_cast<uint64_t>(chunk.vertexCount));
            node->mMetaData->Add("ZTL_uncompressedBytes", static_cast<uint64_t>(chunk.uncompressedBytes));
            node->mMetaData->Add("ZTL_payloadBytes", static_cast<uint64_t>(chunk.payloadBytes));
            node->mMetaData->Add("ZTL_elementBytes", static_cast<uint32_t>(chunk.elementBytes));
            node->mMetaData->Add("ZTL_strideBytes", static_cast<uint32_t>(chunk.strideBytes));
            node->mMetaData->Add("ZTL_outerOffset", static_cast<uint64_t>(chunk.outerOffset));
            node->mMetaData->Add("ZTL_payloadOffset", static_cast<uint64_t>(chunk.payloadOffset));
            pScene->mRootNode->mChildren[mi] = node;
        }
    }
}

} // namespace Assimp

#endif // !! ASSIMP_BUILD_NO_ZTL_IMPORTER
