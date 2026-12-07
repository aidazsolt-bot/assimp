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
#include "AbstractImportExportBase.h"
#include "UnitTestPCH.h"

#include "../../code/AssetLib/Blender/BlenderPath.h"

#include <assimp/SpatialSort.h>
#include <assimp/commonMetaData.h>
#include <assimp/metadata.h>
#include <assimp/postprocess.h>
#include <assimp/scene.h>
#include <assimp/sidecar.h>
#include <assimp/Importer.hpp>
#include <cstring>
#include <fstream>
#include <functional>

using namespace Assimp;

class utBlenderImporterExporter : public AbstractImportExportBase {
public:
    virtual bool importerTest() {
        Assimp::Importer importer;
        const aiScene *scene = importer.ReadFile(ASSIMP_TEST_MODELS_DIR "/BLEND/box.blend", aiProcess_ValidateDataStructure);
        return nullptr != scene;
    }
};

TEST_F(utBlenderImporterExporter, importBlenFromFileTest) {
    EXPECT_TRUE(importerTest());
}

TEST(utBlenderImporter, import4cubes) {
    Assimp::Importer importer;
    const aiScene *scene = importer.ReadFile(ASSIMP_TEST_MODELS_DIR "/BLEND/4Cubes4Mats_248.blend", aiProcess_ValidateDataStructure);
    ASSERT_NE(nullptr, scene);
}

TEST(utBlenderImporter, import269_regress1) {
    Assimp::Importer importer;
    const aiScene *scene = importer.ReadFile(ASSIMP_TEST_MODELS_DIR "/BLEND/blender_269_regress1.blend", aiProcess_ValidateDataStructure);
    ASSERT_NE(nullptr, scene);
}

TEST(utBlenderImporter, importBlenderDefault248) {
    Assimp::Importer importer;
    const aiScene *scene = importer.ReadFile(ASSIMP_TEST_MODELS_DIR "/BLEND/BlenderDefault_248.blend", aiProcess_ValidateDataStructure);
    ASSERT_NE(nullptr, scene);
}

TEST(utBlenderImporter, importBlenderDefault250) {
    Assimp::Importer importer;
    const aiScene *scene = importer.ReadFile(ASSIMP_TEST_MODELS_DIR "/BLEND/BlenderDefault_250.blend", aiProcess_ValidateDataStructure);
    ASSERT_NE(nullptr, scene);
}

TEST(utBlenderImporter, importBlenderDefault250ZstdCompressed) {
    Assimp::Importer importer;
    const aiScene *scene = importer.ReadFile(ASSIMP_TEST_MODELS_DIR "/BLEND/BlenderDefault_250_zstd.blend", aiProcess_ValidateDataStructure);
    EXPECT_NE(nullptr, scene);
}

TEST(utBlenderImporter, importBlenderFormatV1Header) {
    // Blender 5.0 format-v1 container (ZSTD + BLENDER17-01v0500). Must not hit
    // "invalid size of file block". Mesh count depends on AttributeStorage hydrate;
    // GN-only / CD-attribute meshes may be 0. Sidecar still reports format v1.
    Assimp::Importer importer;
    const aiScene *scene = importer.ReadFile(
            ASSIMP_TEST_MODELS_DIR "/BLEND/BlenderFormatV1_Header.blend", 0);
    ASSERT_NE(nullptr, scene) << importer.GetErrorString();
    EXPECT_EQ(std::string::npos, std::string(importer.GetErrorString()).find("invalid size of file block"));
    EXPECT_GE(scene->mNumMeshes, 1u);
    ASSERT_NE(nullptr, scene->mMetaData);
    ASSERT_NE(0, aiSceneHasSceneSidecar(scene));
    const aiSceneSidecar *ssc = aiGetSceneSidecar(scene);
    ASSERT_NE(nullptr, ssc);
    ASSERT_NE(nullptr, ssc->mExtensionsJson);
    EXPECT_NE(nullptr, std::strstr(ssc->mExtensionsJson, "\"formatVersion\":1"));
    EXPECT_NE(nullptr, std::strstr(ssc->mExtensionsJson, "\"blenderFileVersion\":500"));
    EXPECT_NE(nullptr, std::strstr(ssc->mExtensionsJson, "BLEND_file"));
}

TEST(utBlenderImporter, importBlenderDefault250Compressed) {
    Assimp::Importer importer;
    const aiScene *scene = importer.ReadFile(ASSIMP_TEST_MODELS_DIR "/BLEND/BlenderDefault_250_Compressed.blend", aiProcess_ValidateDataStructure);
    ASSERT_NE(nullptr, scene);
}

TEST(utBlenderImporter, importBlenderDefault262) {
    Assimp::Importer importer;
    const aiScene *scene = importer.ReadFile(ASSIMP_TEST_MODELS_DIR "/BLEND/BlenderDefault_262.blend", aiProcess_ValidateDataStructure);
    // Previously aborted on dangling DNA pointers; now treated as null like Blender.
    ASSERT_NE(nullptr, scene) << importer.GetErrorString();
}

TEST(utBlenderImporter, importBlenderDefault269) {
    Assimp::Importer importer;
    const aiScene *scene = importer.ReadFile(ASSIMP_TEST_MODELS_DIR "/BLEND/BlenderDefault_269.blend", aiProcess_ValidateDataStructure);
    ASSERT_NE(nullptr, scene);
}

TEST(utBlenderImporter, importBlenderDefault271) {
    Assimp::Importer importer;
    const aiScene *scene = importer.ReadFile(ASSIMP_TEST_MODELS_DIR "/BLEND/BlenderDefault_271.blend", aiProcess_ValidateDataStructure);
    ASSERT_NE(nullptr, scene);
}

TEST(utBlenderImporter, importBlenderDefault293) {
    Assimp::Importer importer;
    const aiScene *scene = importer.ReadFile(ASSIMP_TEST_MODELS_DIR "/BLEND/BlenderDefault_276.blend", aiProcess_ValidateDataStructure);
    ASSERT_NE(nullptr, scene);
}

TEST(utBlenderImporter, importCubeHierarchy_248) {
    Assimp::Importer importer;
    const aiScene *scene = importer.ReadFile(ASSIMP_TEST_MODELS_DIR "/BLEND/CubeHierarchy_248.blend", aiProcess_ValidateDataStructure);
    ASSERT_NE(nullptr, scene);
}

TEST(utBlenderImporter, importHuman) {
    Assimp::Importer importer;
    const aiScene *scene = importer.ReadFile(ASSIMP_TEST_MODELS_DIR "/BLEND/HUMAN.blend", aiProcess_ValidateDataStructure);
    ASSERT_NE(nullptr, scene);
}

static bool BlendNodeTreeHasNamePrefix(const aiNode *n, const char *prefix) {
    if (n == nullptr || prefix == nullptr) {
        return false;
    }
    if (std::strncmp(n->mName.C_Str(), prefix, std::strlen(prefix)) == 0) {
        return true;
    }
    for (unsigned i = 0; i < n->mNumChildren; ++i) {
        if (BlendNodeTreeHasNamePrefix(n->mChildren[i], prefix)) {
            return true;
        }
    }
    return false;
}

TEST(utBlenderImporter, importMirroredCube_252) {
    Assimp::Importer importer;
    const aiScene *scene = importer.ReadFile(ASSIMP_TEST_MODELS_DIR "/BLEND/MirroredCube_252.blend", aiProcess_ValidateDataStructure);
    ASSERT_NE(nullptr, scene);
    // DNA Mirror modifier -> empty Modifier:* inventory child on the owning object.
    ASSERT_TRUE(BlendNodeTreeHasNamePrefix(scene->mRootNode, "Modifier:"));
    ASSERT_GE(scene->mNumMeshes, 1u);
    unsigned mirroredMeshes = 0;
    for (unsigned int i = 0; i < scene->mNumMeshes; ++i) {
        const aiMeshSidecar *sidecar = aiGetMeshSidecar(scene, i);
        ASSERT_NE(nullptr, sidecar);
        ASSERT_NE(nullptr, sidecar->mExtensionsJson);
        EXPECT_NE(nullptr, std::strstr(sidecar->mExtensionsJson, "\"bindingStatus\":\"no_armature_modifier\""));
        if (std::strstr(sidecar->mExtensionsJson, "\"modifierName\":\"Mirror\"")) {
            ++mirroredMeshes;
            EXPECT_NE(nullptr, std::strstr(sidecar->mExtensionsJson, "\"status\":\"not_evaluated\""));
        }
        EXPECT_EQ(0u, scene->mMeshes[i]->mNumBones);
    }
    // Mirror is Presence only: no mirrored mesh copy is created.
    EXPECT_EQ(scene->mNumMeshes, mirroredMeshes);
}

TEST(utBlenderImporter, importNoisyTexturedCube_VoronoiGlob_248) {
    Assimp::Importer importer;
    const aiScene *scene = importer.ReadFile(ASSIMP_TEST_MODELS_DIR "/BLEND/NoisyTexturedCube_VoronoiGlob_248.blend", aiProcess_ValidateDataStructure);
    ASSERT_NE(nullptr, scene);
}

TEST(utBlenderImporter, importSmoothVsSolidCube_248) {
    Assimp::Importer importer;
    const aiScene *scene = importer.ReadFile(ASSIMP_TEST_MODELS_DIR "/BLEND/SmoothVsSolidCube_248.blend", aiProcess_ValidateDataStructure);
    ASSERT_NE(nullptr, scene);
}

TEST(utBlenderImporter, importSuzanne_248) {
    Assimp::Importer importer;
    const aiScene *scene = importer.ReadFile(ASSIMP_TEST_MODELS_DIR "/BLEND/Suzanne_248.blend", aiProcess_ValidateDataStructure);
    ASSERT_NE(nullptr, scene);
}

TEST(utBlenderImporter, importSuzanneSubdiv_252) {
    Assimp::Importer importer;
    const aiScene *scene = importer.ReadFile(ASSIMP_TEST_MODELS_DIR "/BLEND/SuzanneSubdiv_252.blend", aiProcess_ValidateDataStructure);
    ASSERT_NE(nullptr, scene);

    // check approximate shape by averaging together all vertices
    ASSERT_EQ(scene->mNumMeshes, 1u);
    aiVector3D vertexAvg(0.0, 0.0, 0.0);
    for (unsigned int i = 0; i < scene->mNumMeshes; i++) {
        const aiMesh *mesh = scene->mMeshes[i];
        ASSERT_NE(mesh, nullptr);

        ai_real invVertexCount = 1.0 / mesh->mNumVertices;
        for (unsigned int j = 0; j < mesh->mNumVertices; j++) {
            vertexAvg += mesh->mVertices[j] * invVertexCount;
        }
    }

    // must not be inf or nan
    ASSERT_TRUE(std::isfinite(vertexAvg.x));
    ASSERT_TRUE(std::isfinite(vertexAvg.y));
    ASSERT_TRUE(std::isfinite(vertexAvg.z));
    EXPECT_NEAR(vertexAvg.x, 6.4022515289252624e-08, 0.0001);
    EXPECT_NEAR(vertexAvg.y, 0.060569953173398972, 0.0001);
    EXPECT_NEAR(vertexAvg.z, 0.31429031491279602, 0.0001);
}

TEST(utBlenderImporter, importTexturedCube_ImageGlob_248) {
    Assimp::Importer importer;
    const aiScene *scene = importer.ReadFile(ASSIMP_TEST_MODELS_DIR "/BLEND/TexturedCube_ImageGlob_248.blend", aiProcess_ValidateDataStructure);
    ASSERT_NE(nullptr, scene);
}

TEST(utBlenderImporter, importTexturedPlane_ImageUv_248) {
    Assimp::Importer importer;
    const aiScene *scene = importer.ReadFile(ASSIMP_TEST_MODELS_DIR "/BLEND/TexturedPlane_ImageUv_248.blend", aiProcess_ValidateDataStructure);
    ASSERT_NE(nullptr, scene);
}

TEST(utBlenderImporter, importTexturedPlane_ImageUvPacked_248) {
    Assimp::Importer importer;
    const aiScene *scene = importer.ReadFile(ASSIMP_TEST_MODELS_DIR "/BLEND/TexturedPlane_ImageUvPacked_248.blend", aiProcess_ValidateDataStructure);
    ASSERT_NE(nullptr, scene);
}

TEST(utBlenderImporter, importTorusLightsCams_250_compressed) {
    Assimp::Importer importer;
    const aiScene *scene = importer.ReadFile(ASSIMP_TEST_MODELS_DIR "/BLEND/TorusLightsCams_250_compressed.blend", aiProcess_ValidateDataStructure);
    ASSERT_NE(nullptr, scene);
}

TEST(utBlenderImporter, import_yxa_1) {
    Assimp::Importer importer;
    const aiScene *scene = importer.ReadFile(ASSIMP_TEST_MODELS_DIR "/BLEND/yxa_1.blend", aiProcess_ValidateDataStructure);
    ASSERT_NE(nullptr, scene);
}

TEST(utBlenderImporter, importBob) {
    Assimp::Importer importer;
    const aiScene *scene = importer.ReadFile(ASSIMP_TEST_MODELS_NONBSD_DIR "/BLEND/Bob.blend", aiProcess_ValidateDataStructure);
    ASSERT_NE(nullptr, scene);
}

TEST(utBlenderImporter, importFleurOptonl) {
    Assimp::Importer importer;
    const aiScene *scene = importer.ReadFile(ASSIMP_TEST_MODELS_NONBSD_DIR "/BLEND/fleurOptonl.blend", aiProcess_ValidateDataStructure);
    ASSERT_NE(nullptr, scene);
}

TEST(utBlenderImporter, importBoxHasNoLinkedLibraryMetadata) {
    Assimp::Importer importer;
    const aiScene *scene = importer.ReadFile(ASSIMP_TEST_MODELS_DIR "/BLEND/box.blend", aiProcess_ValidateDataStructure);
    ASSERT_NE(nullptr, scene);
    if (scene->mMetaData != nullptr) {
        EXPECT_FALSE(scene->mMetaData->HasKey("BLEND.library.0.filename"));
    }
}

TEST(utBlenderPath, linkedLibTextureRematerializeToHost) {
    // classroom.blend layout: DNA //textures/zapBook.jpg lives beside books.blend;
    // Host resolves against the main scene dir -> assets/books/textures/zapBook.jpg.
    // //../../textures/_baseTextures/... from assets/books collapses to textures/_baseTextures/...
    using Assimp::Blender::BlendEmitHostRelativeExternalPath;
    const std::string host = "/scene/classroom";
    const std::string books = "/scene/classroom/assets/books";
    EXPECT_EQ("assets/books/textures/zapBook.jpg",
            BlendEmitHostRelativeExternalPath(host, books, "//textures\\zapBook.jpg"));
    EXPECT_EQ("textures/_baseTextures/base_leather.jpg",
            BlendEmitHostRelativeExternalPath(host, books, "//..\\..\\textures\\_baseTextures\\base_leather.jpg"));
    EXPECT_EQ("assets/officeSupplies/textures/pencil_color.png",
            BlendEmitHostRelativeExternalPath(host, "/scene/classroom/assets/officeSupplies",
                    "//textures/pencil_color.png"));
    // Host-owned Image: // relative to main stays main-relative.
    EXPECT_EQ("textures/_baseTextures/base_woodFloor.jpg",
            BlendEmitHostRelativeExternalPath(host, host, "//textures/_baseTextures/base_woodFloor.jpg"));
}

TEST(utBlenderImporter, armatureInputCarriesSmoothFlagAndCreaseBuffers) {
    // Optional live asset (not in-repo). Skip when absent.
    const char *cat =
            "/usr/src/TestAdnroidNDKSDK/3D-Objekte/formats/blend/Rigged and animated Cat/cat.blend";
    {
        std::ifstream in(cat, std::ios::binary);
        if (!in) {
            GTEST_SKIP() << "cat.blend not present";
        }
    }
    Assimp::Importer importer;
    const aiScene *scene = importer.ReadFile(cat, 0);
    ASSERT_NE(nullptr, scene) << importer.GetErrorString();
    bool sawInput = false;
    for (unsigned int i = 0; i < scene->mNumMeshes; ++i) {
        const aiMeshSidecar *sc = aiGetMeshSidecar(scene, i);
        if (sc == nullptr || sc->mExtensionsJson == nullptr || !std::strstr(sc->mExtensionsJson, "\"topologyUnread\"")) {
            continue;
        }
        sawInput = true;
        EXPECT_NE(nullptr, std::strstr(sc->mExtensionsJson, "\"baseFaceSmoothBuffer\""));
        EXPECT_NE(nullptr, std::strstr(sc->mExtensionsJson, "\"baseLoopEdgeCreaseBuffer\""));
        unsigned int faces = 0, loops = 0, smooth = 0, creaseLoops = 0;
        for (unsigned int b = 0; b < sc->mNumBuffers; ++b) {
            const char *n = sc->mBuffers[b].mName.C_Str();
            if (!std::strcmp(n, "baseLoopTotal")) faces = sc->mBuffers[b].mNumElements;
            if (!std::strcmp(n, "baseLoopVertex")) loops = sc->mBuffers[b].mNumElements;
            if (!std::strcmp(n, "baseFaceSmooth")) smooth = sc->mBuffers[b].mNumElements;
            if (!std::strcmp(n, "baseLoopEdgeCrease")) creaseLoops = sc->mBuffers[b].mNumElements;
        }
        EXPECT_GT(faces, 0u);
        EXPECT_EQ(faces, smooth);
        EXPECT_EQ(loops, creaseLoops);
    }
    EXPECT_TRUE(sawInput);
}

TEST(utBlenderImporter, cameraNodeCarriesShiftAndSensorFit) {
    // Optional live asset (not in-repo). Skip when absent.
    const char *file =
            "/usr/src/TestAdnroidNDKSDK/3D-Objekte/formats/blend/3.x/Water Caustics.blend";
    {
        std::ifstream in(file, std::ios::binary);
        if (!in) {
            GTEST_SKIP() << "Water Caustics.blend not present";
        }
    }
    Assimp::Importer importer;
    const aiScene *scene = importer.ReadFile(file, 0);
    ASSERT_NE(nullptr, scene) << importer.GetErrorString();
    std::function<const aiNode *(const aiNode *)> find = [&](const aiNode *n) -> const aiNode * {
        if (n->mMetaData != nullptr && n->mMetaData->HasKey("$cam.blend.shift_y")) {
            return n;
        }
        for (unsigned int i = 0; i < n->mNumChildren; ++i) {
            if (const aiNode *r = find(n->mChildren[i])) {
                return r;
            }
        }
        return nullptr;
    };
    const aiNode *cam = find(scene->mRootNode);
    ASSERT_NE(nullptr, cam);
    float shiftY = 0.f;
    ASSERT_TRUE(cam->mMetaData->Get("$cam.blend.shift_y", shiftY));
    EXPECT_NEAR(-0.701f, shiftY, 1e-3f);
    aiString fit;
    ASSERT_TRUE(cam->mMetaData->Get("$cam.blend.sensor_fit", fit));
    EXPECT_STREQ("AUTO", fit.C_Str());
}

TEST(utBlenderImporter, importClassroomLinkedLibTexturesHostRelative) {
    // Optional live asset (not in-repo). Skip when absent.
    const char *classroom =
            "/usr/src/TestAdnroidNDKSDK/3D-Objekte/formats/blend/2.x/classroom/classroom.blend";
    {
        std::ifstream in(classroom, std::ios::binary);
        if (!in) {
            GTEST_SKIP() << "classroom.blend not present";
        }
    }
    Assimp::Importer importer;
    const aiScene *scene = importer.ReadFile(classroom, 0);
    ASSERT_NE(nullptr, scene) << importer.GetErrorString();
    ASSERT_NE(nullptr, scene->mMetaData);
    EXPECT_TRUE(scene->mMetaData->HasKey("BLEND.library.0.filename"));

    bool sawZap = false;
    bool sawLeather = false;
    bool sawPencil = false;
    bool sawZapSidecarMap = false;
    for (unsigned i = 0; i < scene->mNumMaterials; ++i) {
        const aiMaterial *m = scene->mMaterials[i];
        for (int t = aiTextureType_NONE; t <= aiTextureType_UNKNOWN; ++t) {
            const unsigned n = m->GetTextureCount(static_cast<aiTextureType>(t));
            for (unsigned s = 0; s < n; ++s) {
                aiString p;
                m->GetTexture(static_cast<aiTextureType>(t), s, &p);
                const char *c = p.C_Str();
                if (std::strstr(c, "zapBook.jpg")) {
                    EXPECT_STREQ("assets/books/textures/zapBook.jpg", c);
                    sawZap = true;
                }
                if (std::strstr(c, "base_leather.jpg")) {
                    EXPECT_STREQ("textures/_baseTextures/base_leather.jpg", c);
                    sawLeather = true;
                }
                if (std::strstr(c, "pencil_color.png")) {
                    EXPECT_STREQ("assets/officeSupplies/textures/pencil_color.png", c);
                    sawPencil = true;
                }
                // Lib-local emit must not leave raw //.. escapes or bare textures\zapBook.
                EXPECT_EQ(nullptr, std::strstr(c, ".."));
            }
        }
        aiString matName;
        m->Get(AI_MATKEY_NAME, matName);
        if (std::strcmp(matName.C_Str(), "zapBook_color") == 0 && aiSceneHasMaterialSidecar(scene)) {
            const aiMaterialSidecar *ms = aiGetMaterialSidecar(scene, i);
            ASSERT_NE(nullptr, ms);
            ASSERT_NE(nullptr, ms->mExtensionsJson);
            EXPECT_NE(nullptr, std::strstr(ms->mExtensionsJson,
                    "\"baseColor\":\"assets/books/textures/zapBook.jpg\""));
            EXPECT_EQ(nullptr, std::strstr(ms->mExtensionsJson, "\"baseColor\":\"//textures"));
            sawZapSidecarMap = true;
        }
    }
    EXPECT_TRUE(sawZap);
    EXPECT_TRUE(sawLeather);
    EXPECT_TRUE(sawPencil);
    EXPECT_TRUE(sawZapSidecarMap);
}

/// This test contains a default cube with subdivision surface modifier and a default cube with subdivision surface applied.
/// The modifier is Presence only: the modifier cube keeps its authored (base) topology, the applied cube is the evaluated one.
TEST_F(utBlenderImporterExporter, importBlendWithSubdivisionSurface) {
    Assimp::Importer importer;
    const aiScene *scene = importer.ReadFile(ASSIMP_TEST_MODELS_DIR "/BLEND/subdivision_test_277.blend", aiProcess_ValidateDataStructure);
    EXPECT_NE(nullptr, scene);
    EXPECT_EQ(scene->mNumMeshes, 2u);
    EXPECT_NE(scene->mMeshes[0]->mNumVertices, scene->mMeshes[1]->mNumVertices);
    bool sawSubdivisionTransfer = false;
    for (unsigned int i = 0; i < scene->mNumMeshes; ++i) {
        const aiMeshSidecar *sidecar = aiGetMeshSidecar(scene, i);
        if (sidecar != nullptr && sidecar->mExtensionsJson != nullptr &&
                std::strstr(sidecar->mExtensionsJson, "\"modifierName\":\"Subsurf\"")) {
            sawSubdivisionTransfer = true;
            EXPECT_EQ(24u, scene->mMeshes[i]->mNumVertices);
            EXPECT_NE(nullptr, std::strstr(sidecar->mExtensionsJson, "\"status\":\"not_evaluated\""));
        }
    }
    EXPECT_TRUE(sawSubdivisionTransfer);

    SpatialSort spatialSortVertices0;
    spatialSortVertices0.Fill(scene->mMeshes[0]->mVertices, scene->mMeshes[0]->mNumVertices, sizeof(aiVector3D), true);

    for (unsigned int i = 0; i < scene->mMeshes[1]->mNumVertices; ++i) {
        auto positionMesh1 = scene->mMeshes[1]->mVertices[i];
        std::vector<unsigned int> spatialSortResult;
        spatialSortVertices0.FindPositions(positionMesh1, 1.0e-6f, spatialSortResult);

        EXPECT_TRUE(scene->mMeshes[0]->mVertices[spatialSortResult[0]].Equal(positionMesh1));
    }
}

TEST(utBlenderImporter, sceneTimingSidecarS0Test) {
    Assimp::Importer importer;
    const aiScene *scene = importer.ReadFile(
            ASSIMP_TEST_MODELS_DIR "/BLEND/SidecarSceneTiming/SidecarSceneTiming.blend",
            aiProcess_ValidateDataStructure);
    ASSERT_NE(nullptr, scene);
    ASSERT_NE(nullptr, scene->mMetaData);

    aiString format;
    ASSERT_TRUE(scene->mMetaData->Get(AI_METADATA_SOURCE_FORMAT, format));
    EXPECT_STREQ("blend", format.C_Str());

    ASSERT_NE(0, aiSceneHasSceneSidecar(scene));
    const aiSceneSidecar *ssc = aiGetSceneSidecar(scene);
    ASSERT_NE(nullptr, ssc);
    ASSERT_NE(nullptr, ssc->mExtensionsJson);
    const char *j = ssc->mExtensionsJson;
    EXPECT_NE(nullptr, std::strstr(j, "\"schemaVersion\":1"));
    EXPECT_NE(nullptr, std::strstr(j, "\"format\":\"blend\""));
    EXPECT_NE(nullptr, std::strstr(j, "\"metersPerUnit\":"));
    EXPECT_NE(nullptr, std::strstr(j, "\"startTimeCode\":"));
    EXPECT_NE(nullptr, std::strstr(j, "\"endTimeCode\":"));
    EXPECT_NE(nullptr, std::strstr(j, "\"framesPerSecond\":"));
    EXPECT_NE(nullptr, std::strstr(j, "\"poseSemantics\""));
    EXPECT_NE(nullptr, std::strstr(j, "\"evaluatedPoseEmitted\":false"));
    EXPECT_NE(nullptr, std::strstr(j, "\"storedPoseFrame\":\"not guaranteed to match the current scene frame\""));
    EXPECT_NE(nullptr, std::strstr(j, "\"defbase\""));
}

TEST(utBlenderImporter, categorySidecarsS1toS8Test) {
    Assimp::Importer importer;
    const aiScene *scene = importer.ReadFile(
            ASSIMP_TEST_MODELS_DIR "/BLEND/SidecarSceneTiming/SidecarSceneTiming.blend",
            0);
    ASSERT_NE(nullptr, scene);
    ASSERT_NE(nullptr, scene->mMetaData);

    // S1 mesh CustomData inventory (may be empty layers array, but bag present)
    EXPECT_NE(0, aiSceneHasMeshSidecar(scene));
    ASSERT_GE(scene->mNumMeshes, 1u);
    const aiMeshSidecar *meshSc = aiGetMeshSidecar(scene, 0);
    ASSERT_NE(nullptr, meshSc);
    ASSERT_NE(nullptr, meshSc->mExtensionsJson);
    EXPECT_NE(nullptr, std::strstr(meshSc->mExtensionsJson, "customDataLayers"));
    EXPECT_NE(nullptr, std::strstr(meshSc->mExtensionsJson, "\"BLEND_skinningBinding\""));
    EXPECT_NE(nullptr, std::strstr(meshSc->mExtensionsJson, "\"bindingStatus\":\"no_armature_modifier\""));
    EXPECT_NE(nullptr, std::strstr(meshSc->mExtensionsJson, "\"armatureModifierCount\":0"));

    // S3 material bag
    EXPECT_NE(0, aiSceneHasMaterialSidecar(scene));
    ASSERT_GE(scene->mNumMaterials, 1u);
    const aiMaterialSidecar *matSc = aiGetMaterialSidecar(scene, 0);
    ASSERT_NE(nullptr, matSc);
    ASSERT_NE(nullptr, matSc->mExtensionsJson);
    EXPECT_NE(nullptr, std::strstr(matSc->mExtensionsJson, "BLEND_shader"));
    // Typed HostEval gate: network bag -> $mat.blend.shaderNetworkEval=host
    if (std::strstr(matSc->mExtensionsJson, "BLEND_shader_network") != nullptr) {
        aiString evalOwner;
        ASSERT_EQ(AI_SUCCESS,
                scene->mMaterials[0]->Get("$mat.blend.shaderNetworkEval", 0, 0, evalOwner));
        EXPECT_STREQ("host", evalOwner.C_Str());
        // hostProcedural MATKEY only when bag lists kinds (Presence; may be absent).
        if (std::strstr(matSc->mExtensionsJson, "\"hostProcedural\"") != nullptr) {
            aiString hostProc;
            ASSERT_EQ(AI_SUCCESS,
                    scene->mMaterials[0]->Get("$mat.blend.hostProcedural", 0, 0, hostProc));
            EXPECT_GT(hostProc.length, 0u);
        }
    }

    // S4 cameras/lights + S8 skipped in heap scene JSON
    ASSERT_NE(0, aiSceneHasSceneSidecar(scene));
    const aiSceneSidecar *ssc = aiGetSceneSidecar(scene);
    ASSERT_NE(nullptr, ssc);
    ASSERT_NE(nullptr, ssc->mExtensionsJson);
    const char *sj = ssc->mExtensionsJson;
    EXPECT_NE(nullptr, std::strstr(sj, "\"cameras\""));
    EXPECT_NE(nullptr, std::strstr(sj, "\"lights\""));
    EXPECT_NE(nullptr, std::strstr(sj, "\"skipped\""));

    // Default cube fixture has no Soft/Cloth/Fluid modifiers -> physics sidecar absent
    EXPECT_EQ(0, aiSceneHasPhysicsSidecar(scene));
}

TEST(utBlenderImporter, shaderNetworkOutputTargetAndFlags) {
    Assimp::Importer importer;
    const aiScene *scene = importer.ReadFile(
            ASSIMP_TEST_MODELS_DIR "/BLEND/uvwsrc_named_uvmirror.blend",
            0);
    ASSERT_NE(nullptr, scene);
    ASSERT_GE(scene->mNumMaterials, 1u);
    ASSERT_NE(0, aiSceneHasMaterialSidecar(scene));
    const aiMaterialSidecar *matSc = aiGetMaterialSidecar(scene, 0);
    ASSERT_NE(nullptr, matSc);
    ASSERT_NE(nullptr, matSc->mExtensionsJson);
    const char *j = matSc->mExtensionsJson;
    ASSERT_NE(nullptr, std::strstr(j, "BLEND_shader_network"));
    EXPECT_NE(nullptr, std::strstr(j, "\"kind\":\"OutputMaterial\""));
    EXPECT_NE(nullptr, std::strstr(j, "\"targetCode\":0"));
    EXPECT_NE(nullptr, std::strstr(j, "\"target\":\"ALL\""));
    EXPECT_NE(nullptr, std::strstr(j, "\"isActiveOutput\":true"));
    EXPECT_NE(nullptr, std::strstr(j, "\"flag\":"));
    EXPECT_NE(nullptr, std::strstr(j, "\"name\":\"Displacement\""));
    EXPECT_NE(nullptr, std::strstr(j, "\"name\":\"Thickness\""));
    EXPECT_NE(nullptr, std::strstr(j, "\"toSock\":\"Surface\""));
    // Converted bNode.storage dumped under storage{} (not hull-specific top-level keys).
    EXPECT_NE(nullptr, std::strstr(j, "\"storage\":{\"dna\":\"NodeShaderUVMap\""));
    EXPECT_NE(nullptr, std::strstr(j, "\"uv_map\""));

    ASSERT_NE(0, aiSceneHasSceneSidecar(scene));
    const aiSceneSidecar *ssc = aiGetSceneSidecar(scene);
    ASSERT_NE(nullptr, ssc);
    ASSERT_NE(nullptr, ssc->mExtensionsJson);
    EXPECT_NE(nullptr, std::strstr(ssc->mExtensionsJson, "\"lineStyles\""));
}
