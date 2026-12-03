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

/** @file ZTLImporter.h
 *  Experimental importer for Pixologic/Maxon ZBrush Tool (.ztl) files.
 *
 *  The on-disk format is proprietary. Coverage and TLV layout are documented in
 *  doc/ZTL.md (version matrix + schematic). Summary:
 *
 *  Supported (polymesh SubTools with coded arrays):
 *    - ZBrush 4.0: nested codec tag 5
 *    - ZBrush 4.x R3+ (e.g. 4.31): nested codec tag 6
 *    - Vertices (stride 12), faces (16), polygroups (4), optional UVs (8 when valid),
 *      tool transform (inv-scale + Y/Z flip)
 *
 *  Not supported: materials/BPR, polypaint, layers, ZSphere cages as cages,
 *  GoZ sidecars, textures, animation, .zpr projects as projects.
 */
#pragma once
#ifndef AI_ZTL_IMPORTER_H_INCLUDED
#define AI_ZTL_IMPORTER_H_INCLUDED

#include <assimp/BaseImporter.h>
#include <assimp/types.h>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace Assimp {

class ZTLImporter : public BaseImporter {
public:
    ZTLImporter();
    ~ZTLImporter() override;

    bool CanRead(const std::string &pFile, IOSystem *pIOHandler, bool checkSig) const override;

protected:
    const aiImporterDesc *GetInfo() const override;

    void InternReadFile(const std::string &pFile, aiScene *pScene, IOSystem *pIOHandler) override;

private:
    struct HeaderInfo {
        std::string copyright;
        std::string version; ///< e.g. "4.31"
        size_t dataOffset = 0; ///< first block marker, if found
    };

    struct BlockInfo {
        size_t offset = 0;
        uint16_t tag = 0;
        uint32_t size = 0; ///< full record length from START through END
    };

    /** One coded array (outer tag 3/4 + nested codec tag 5 or 6). */
    struct CodedArray {
        uint32_t elementCount = 0;
        uint32_t strideBytes = 0; ///< 12 = float3/fixed3, 16 = face quad, 4 = polygroup, 8 = UV-like
        uint16_t codecTag = 0; ///< 5 = ZBrush 4.0, 6 = ZBrush 4.x R3+
        uint32_t chunkHeaderSkip = 4; ///< 0 for codec tag 5, 4 for codec tag 6 (bytes before PackBits)
        uint32_t recordBytes = 0; ///< outer TLV record length (START..END)
        size_t outerOffset = 0;
        size_t innerOffset = 0;
        uint32_t uncompressedBytes = 0;
        uint32_t numChunks = 0;
        size_t chunkSizesOffset = 0;
        size_t chunksDataOffset = 0;
    };

    /** Legacy alias used by older metadata paths (vertex arrays only). */
    struct MeshChunk {
        uint32_t vertexCount = 0;
        size_t outerOffset = 0;
        size_t innerOffset = 0;
        uint32_t uncompressedBytes = 0;
        uint16_t elementBytes = 0;
        uint16_t strideBytes = 0;
        size_t payloadOffset = 0;
        size_t payloadBytes = 0;
    };

    struct WorldTransform {
        size_t offset = 0;
        float invScale = 1.f; ///< 1 / uniform scale from ZBrush tool transform
        aiVector3D translation;
    };

    struct DecodedSubTool {
        std::string name;
        std::vector<aiVector3D> vertices;
        std::vector<aiVector3D> uvs; ///< populated only when stride-8 UV decode looks valid
        std::vector<uint32_t> faceIndices; ///< flat v0,v1,v2,v3 per face
        std::vector<uint32_t> polygroups; ///< one id per face (ZBrush polygroup)
        uint32_t faceCount = 0;
        uint32_t hullVertexCount = 0; ///< decoded stride-12 hull N before Adaptive-Skin emit trim
        uint32_t indexedVertexCount = 0; ///< maxFaceIndex+1 (may be < hullVertexCount on Adaptive Skin)
        size_t vertexArrayOffset = 0;
        size_t faceArrayOffset = 0;
        size_t uvArrayOffset = 0; ///< 0 if none / rejected
        size_t polygroupArrayOffset = 0; ///< 0 if none
        bool hasTransform = false;
        float transformInvScale = 1.f;
        aiVector3D transformTranslation;
        bool hasValidUVs = false;
    };

    static bool LooksLikeZTL(const char *buffer, size_t length);
    static HeaderInfo ParseHeader(const char *buffer, size_t length);
    static std::vector<BlockInfo> ScanBlocks(const char *buffer, size_t length, size_t startOffset);
    static std::vector<CodedArray> FindCodedArrays(const char *buffer, size_t length);
    static std::vector<MeshChunk> FindMeshChunks(const char *buffer, size_t length);
    static std::vector<WorldTransform> FindWorldTransforms(const char *buffer, size_t length);
    static bool DecodeVertexArray(const char *buffer, size_t length, const CodedArray &array, std::vector<aiVector3D> &out);
    static bool DecodeFaceArray(const char *buffer, size_t length, const CodedArray &array, std::vector<uint32_t> &outQuads, uint32_t &outFaceCount);
    static bool DecodeUvArray(const char *buffer, size_t length, const CodedArray &array, std::vector<aiVector3D> &out, bool &outValid);
    static bool DecodePolygroupArray(const char *buffer, size_t length, const CodedArray &array, std::vector<uint32_t> &out);
    static std::vector<DecodedSubTool> BuildSubTools(const char *buffer, size_t length, const std::vector<CodedArray> &arrays);
};

} // namespace Assimp

#endif // AI_ZTL_IMPORTER_H_INCLUDED
