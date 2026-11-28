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

/** @file MAImporter.h
 *  Experimental importer for Autodesk Maya ASCII (.ma) files.
 *  Coverage and RE notes: doc/MAYA.md
 */
#pragma once
#ifndef AI_MA_IMPORTER_H_INCLUDED
#define AI_MA_IMPORTER_H_INCLUDED

#include <assimp/BaseImporter.h>
#include <assimp/material.h>
#include <assimp/types.h>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace Assimp {

class MAImporter : public BaseImporter {
public:
    MAImporter();
    ~MAImporter() override;

    bool CanRead(const std::string &pFile, IOSystem *pIOHandler, bool checkSig) const override;

protected:
    const aiImporterDesc *GetInfo() const override;
    void InternReadFile(const std::string &pFile, aiScene *pScene, IOSystem *pIOHandler) override;

private:
    struct Edge {
        int32_t v0 = 0;
        int32_t v1 = 0;
        int32_t smooth = 0;
    };

    struct FaceData {
        std::vector<int32_t> edgeRefs; ///< signed Maya edge refs
        std::vector<int32_t> uvRefs; ///< optional mu UV indices (same count as corners)
    };

    struct MeshData {
        std::string name;
        std::string parent;
        std::vector<aiVector3D> vertices;
        std::vector<aiVector3D> uvs; ///< uvst[0].uvsp as (u,v,0)
        std::vector<Edge> edges;
        std::vector<FaceData> faces;
        uint64_t declaredVt = 0;
        uint64_t declaredEd = 0;
        uint64_t declaredFc = 0;
    };

    struct XformData {
        std::string name;
        std::string parent;
        bool isSharedDefault = false;
        bool hasT = false, hasR = false, hasS = false;
        aiVector3D t, r, s = aiVector3D(1.f, 1.f, 1.f);
        std::string gozBrushId;
    };

    struct ColorAttr {
        bool has = false;
        aiColor3D v;
    };

    struct FloatAttr {
        bool has = false;
        float v = 0.f;
    };

    struct ShaderData {
        std::string name;
        std::string type; ///< lambert, phong, blinn, mia_material_x, ...
        ColorAttr diffuse;
        ColorAttr ambient;
        ColorAttr specular;
        ColorAttr emissive;
        ColorAttr transparent;
        ColorAttr reflective;
        FloatAttr diffuseWeight; ///< mia S00
        FloatAttr reflectivity; ///< phong/blinn .rfl or mia S03
        FloatAttr shininess; ///< phong .cp (cosinePower)
        FloatAttr reflGloss; ///< mia S05 (1 = mirror)
        std::string diffuseConnectedFrom; ///< e.g. mib_cie_d1.S02 when .c is driven
    };

    static bool LooksLikeMayaAscii(const char *buffer, size_t length);
};

} // namespace Assimp

#endif // AI_MA_IMPORTER_H_INCLUDED
