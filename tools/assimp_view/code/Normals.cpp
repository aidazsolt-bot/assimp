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

#include "assimp_view.h"

#include "PostProcessing/CalcTangentsProcess.h"
#include "PostProcessing/GenFaceNormalsProcess.h"
#include "PostProcessing/GenVertexNormalsProcess.h"
#include "PostProcessing/JoinVerticesProcess.h"
#include "PostProcessing/MakeVerboseFormat.h"

#include <assimp/Exceptional.h>
#include <string>

namespace AssimpView {

using namespace Assimp;

bool g_bWasFlipped = false;
float g_smoothAngle = 80.f;

//-------------------------------------------------------------------------------
// Flip all normal vectors
//-------------------------------------------------------------------------------
void AssetHelper::FlipNormalsInt() {
    // invert all normal vectors
    for (unsigned int i = 0; i < this->pcScene->mNumMeshes; ++i) {
        aiMesh *pcMesh = this->pcScene->mMeshes[i];

        if (!pcMesh->mNormals) {
            continue;
        }

        for (unsigned int a = 0; a < pcMesh->mNumVertices; ++a) {
            pcMesh->mNormals[a] *= -1.0f;
        }
    }
}

//-------------------------------------------------------------------------------
void AssetHelper::FlipNormals() {
    FlipNormalsInt();

    // recreate native data (keep materials/textures/UI tree)
    AssimpViewer::DeleteAssetData(true);
    AssimpViewer::CreateAssetData(true);
    g_bWasFlipped = !g_bWasFlipped;
}

//-------------------------------------------------------------------------------
static void ClearMeshTangents(aiMesh *mesh) {
    if (!mesh) {
        return;
    }
    delete[] mesh->mTangents;
    mesh->mTangents = nullptr;
    delete[] mesh->mBitangents;
    mesh->mBitangents = nullptr;
}

//-------------------------------------------------------------------------------
// Set the normal set of the scene
//-------------------------------------------------------------------------------
void AssetHelper::SetNormalSet(unsigned int iSet) {
    try {
        // we need to build an unique set of vertices for this ...
        {
            auto *pcProcess = new MakeVerboseFormatProcess();
            pcProcess->Execute(pcScene);
            delete pcProcess;

            for (unsigned int i = 0; i < pcScene->mNumMeshes; ++i) {
                aiMesh *mesh = pcScene->mMeshes[i];
                if (!apcMeshes[i]->pvOriginalNormals && mesh->mNormals) {
                    apcMeshes[i]->uNumOriginalNormals = mesh->mNumVertices;
                    apcMeshes[i]->pvOriginalNormals = new aiVector3D[mesh->mNumVertices];
                    memcpy(apcMeshes[i]->pvOriginalNormals, mesh->mNormals,
                            mesh->mNumVertices * sizeof(aiVector3D));
                }
                delete[] mesh->mNormals;
                mesh->mNormals = nullptr;
                // Drop stale tangents so CalcTangentsProcess regenerates them
                ClearMeshTangents(mesh);
            }
        }

        // now we can start to calculate a new set of normals
        if (HARD == iSet) {
            auto *pcProcess = new GenFaceNormalsProcess();
            pcProcess->Execute(pcScene);
            FlipNormalsInt();
            delete pcProcess;
        } else if (SMOOTH == iSet) {
            auto *pcProcess = new GenVertexNormalsProcess();
            pcProcess->SetMaxSmoothAngle((float)AI_DEG_TO_RAD(g_smoothAngle));
            pcProcess->Execute(pcScene);
            FlipNormalsInt();
            delete pcProcess;
        } else if (ORIGINAL == iSet) {
            for (unsigned int i = 0; i < pcScene->mNumMeshes; ++i) {
                aiMesh *mesh = pcScene->mMeshes[i];
                MeshHelper *helper = apcMeshes[i];
                if (!helper->pvOriginalNormals || helper->uNumOriginalNormals == 0) {
                    continue;
                }
                if (helper->uNumOriginalNormals != mesh->mNumVertices) {
                    CLogDisplay::Instance().AddEntry(
                            "[ERROR] Original normals vertex count mismatch - cannot restore",
                            D3DCOLOR_ARGB(0xFF, 0xFF, 0, 0));
                    continue;
                }
                delete[] mesh->mNormals;
                mesh->mNormals = new aiVector3D[mesh->mNumVertices];
                memcpy(mesh->mNormals, helper->pvOriginalNormals,
                        mesh->mNumVertices * sizeof(aiVector3D));
            }
        }

        // recalculate tangents and bitangents for the new normals
        Assimp::BaseProcess *pcProcess = new CalcTangentsProcess();
        pcProcess->Execute(pcScene);
        delete pcProcess;

        // join the mesh vertices again
        pcProcess = new JoinVerticesProcess();
        pcProcess->Execute(pcScene);
        delete pcProcess;

        iNormalSet = iSet;

        if (g_bWasFlipped) {
            FlipNormalsInt();
        }

        // recreate native VB/IB; keep materials (Reset would release live textures)
        AssimpViewer::DeleteAssetData(true);
        AssimpViewer::CreateAssetData(true);
    } catch (const std::exception &ex) {
        CLogDisplay::Instance().AddEntry(
                std::string("[ERROR] Normal set switch failed: ") + ex.what(),
                D3DCOLOR_ARGB(0xFF, 0xFF, 0, 0));
    }
}

} // namespace AssimpView
