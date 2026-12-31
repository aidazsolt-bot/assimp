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
#include <rapidjson/document.h>
#include <assimp/Importer.hpp>
#include <cstring>
#include <fstream>
#include <functional>
#include <set>
#include <string>

using namespace Assimp;

class utBlenderImporterExporter : public AbstractImportExportBase {
public:
    virtual bool importerTest() {
        Assimp::Importer importer;
        const aiScene *scene = importer.ReadFile(ASSIMP_TEST_MODELS_DIR "/BLEND/box.blend", aiProcess_ValidateDataStructure);
        return nullptr != scene;
    }
};

TEST(utBlenderImporter, hairObjectInstancesDoNotUseParticleStateAsTransform) {
    const char *path = "/usr/src/TestAdnroidNDKSDK/3D-Objekte/formats/blend/Simple Realistic Grass.blend";
    if (!std::ifstream(path, std::ios::binary)) {
        GTEST_SKIP() << "Simple Realistic Grass.blend not present";
    }
    Assimp::Importer importer;
    const aiScene *scene = importer.ReadFile(path, 0);
    ASSERT_NE(nullptr, scene) << importer.GetErrorString();
    const aiPhysicsSidecar *sidecar = aiGetPhysicsSidecar(scene);
    ASSERT_NE(nullptr, sidecar);
    ASSERT_NE(nullptr, sidecar->mExtensionsJson);
    rapidjson::Document doc;
    doc.Parse(sidecar->mExtensionsJson);
    ASSERT_FALSE(doc.HasParseError());
    ASSERT_TRUE(doc.HasMember("BLEND_point_instancers"));
    const auto &nodes = doc["BLEND_point_instancers"]["nodes"];
    ASSERT_TRUE(nodes.IsArray());
    ASSERT_EQ(1u, nodes.Size());
    const auto &node = nodes[0];
    ASSERT_TRUE(node.HasMember("part_kind"));
    EXPECT_STREQ("hair", node["part_kind"].GetString());
    ASSERT_TRUE(node.HasMember("arraysResolved"));
    EXPECT_FALSE(node["arraysResolved"].GetBool());
    EXPECT_FALSE(node.HasMember("positions"));
    ASSERT_TRUE(node.HasMember("hostEval"));
    EXPECT_STREQ("host", node["hostEval"]["arraysOwner"].GetString());
    EXPECT_STREQ("hair_path_v1", node["hostEval"]["recipe"].GetString());
    const auto &particles = doc["BLEND_physics_particles"]["nodes"];
    bool hasHairKeys = false;
    for (const auto &entry : particles.GetArray()) {
        if (entry.HasMember("settings") && entry["settings"].IsObject() &&
                entry["settings"].HasMember("hairPaths")) {
            hasHairKeys = true;
            const auto &hair = entry["settings"]["hairPaths"];
            ASSERT_TRUE(hair.HasMember("positionsSpace"));
            EXPECT_STREQ("hair", hair["positionsSpace"].GetString());
            ASSERT_TRUE(hair.HasMember("weights"));
            ASSERT_TRUE(hair.HasMember("editflags"));
            EXPECT_EQ(hair["keyCount"].GetUint(), hair["weights"].Size());
            EXPECT_EQ(hair["keyCount"].GetUint(), hair["editflags"].Size());
            EXPECT_FLOAT_EQ(1.0f, hair["weights"][0].GetFloat());
            EXPECT_EQ(8, hair["editflags"][0].GetInt());
            ASSERT_TRUE(hair.HasMember("particleIndices"));
            ASSERT_TRUE(hair.HasMember("sizes"));
            EXPECT_EQ(hair["strandCount"].GetUint(), hair["particleIndices"].Size());
            EXPECT_EQ(hair["strandCount"].GetUint(), hair["sizes"].Size());
            EXPECT_EQ(0u, hair["particleIndices"][0].GetUint());
            EXPECT_FLOAT_EQ(0.0885258466f, hair["sizes"][0].GetFloat());
        }
    }
    EXPECT_TRUE(hasHairKeys);
    const aiSceneSidecar *sceneSidecar = aiGetSceneSidecar(scene);
    ASSERT_NE(nullptr, sceneSidecar);
    ASSERT_NE(nullptr, sceneSidecar->mExtensionsJson);
    rapidjson::Document sceneDoc;
    sceneDoc.Parse(sceneSidecar->mExtensionsJson);
    ASSERT_FALSE(sceneDoc.HasParseError());
    const auto &plane = sceneDoc["BLEND_scene"]["dna"]["ids"]["OB"]["Plane"];
    const auto &system = plane["particlesystem"][0];
    ASSERT_TRUE(system.HasMember("clmdStatus"));
    EXPECT_STREQ("null", system["clmdStatus"].GetString());
    bool displace = false;
    bool laplacian = false;
    for (const auto &modifier : plane["modifiers"].GetArray()) {
        if (!modifier.HasMember("_dna")) continue;
        const char *type = modifier["_dna"].GetString();
        if (std::strcmp(type, "DisplaceModifierData") == 0) {
            displace = true;
            EXPECT_TRUE(modifier.HasMember("strength"));
            EXPECT_TRUE(modifier.HasMember("midlevel"));
            EXPECT_FALSE(modifier.HasMember("payloadStatus"));
        } else if (std::strcmp(type, "LaplacianSmoothModifierData") == 0) {
            laplacian = true;
            EXPECT_TRUE(modifier.HasMember("lambda"));
            EXPECT_TRUE(modifier.HasMember("repeat"));
            EXPECT_FALSE(modifier.HasMember("payloadStatus"));
        }
    }
    EXPECT_TRUE(displace);
    EXPECT_TRUE(laplacian);
}

TEST(utBlenderImporter, childParticleInterpolationIsNotTruncated) {
    const char *path = "/usr/src/TestAdnroidNDKSDK/3D-Objekte/formats/blend/2.x/tiger/tiger.blend";
    if (!std::ifstream(path, std::ios::binary)) {
        GTEST_SKIP() << "Tiger blend not present";
    }
    Assimp::Importer importer;
    const aiScene *scene = importer.ReadFile(path, 0);
    ASSERT_NE(nullptr, scene) << importer.GetErrorString();
    const aiPhysicsSidecar *sidecar = aiGetPhysicsSidecar(scene);
    ASSERT_NE(nullptr, sidecar);
    ASSERT_NE(nullptr, sidecar->mExtensionsJson);
    rapidjson::Document doc;
    doc.Parse(sidecar->mExtensionsJson);
    ASSERT_FALSE(doc.HasParseError());
    ASSERT_TRUE(doc.HasMember("BLEND_physics_particles"));
    bool found = false;
    for (const auto &node : doc["BLEND_physics_particles"]["nodes"].GetArray()) {
        if (!node.HasMember("system") || std::strcmp(node["system"].GetString(), "headFur") != 0 ||
                !node.HasMember("settings") || !node["settings"].HasMember("childHairPaths")) {
            continue;
        }
        found = true;
        const auto &child = node["settings"]["childHairPaths"];
        EXPECT_FALSE(child["arraysResolved"].GetBool());
        ASSERT_EQ(458080u, child["strandCount"].GetUint());
        ASSERT_TRUE(child.HasMember("pa"));
        ASSERT_TRUE(child.HasMember("w"));
        ASSERT_EQ(458080u * 4, child["pa"].Size());
        ASSERT_EQ(458080u * 4, child["w"].Size());
        EXPECT_EQ(1, child["pa"][0].GetInt());
        EXPECT_EQ(371, child["pa"][1].GetInt());
        EXPECT_EQ(297, child["pa"][2].GetInt());
        EXPECT_EQ(-1, child["pa"][3].GetInt());
        EXPECT_FLOAT_EQ(0.6846293807f, child["w"][0].GetFloat());
        EXPECT_FLOAT_EQ(0.1833165437f, child["w"][1].GetFloat());
        EXPECT_FLOAT_EQ(0.1320541352f, child["w"][2].GetFloat());
        EXPECT_FLOAT_EQ(0.0f, child["w"][458080u * 4 - 1].GetFloat());
        break;
    }
    EXPECT_TRUE(found);
    doc.SetNull();
    doc.GetAllocator().Clear();
    const aiSceneSidecar *sceneSidecar = aiGetSceneSidecar(scene);
    ASSERT_NE(nullptr, sceneSidecar);
    ASSERT_NE(nullptr, sceneSidecar->mExtensionsJson);
    doc.Parse(sceneSidecar->mExtensionsJson);
    ASSERT_FALSE(doc.HasParseError());
    const auto &object = doc["BLEND_scene"]["dna"]["ids"]["OB"]["tigerBody_geo"];
    ASSERT_TRUE(object.HasMember("particlesystem"));
    bool foundHead = false;
    bool foundBody = false;
    for (const auto &system : object["particlesystem"].GetArray()) {
        if (!system.HasMember("name") || !system.HasMember("particles")) continue;
        const char *name = system["name"].GetString();
        const unsigned expected = std::strcmp(name, "headFur") == 0 ? 6544 :
                                  std::strcmp(name, "bodyFur") == 0 ? 10549 :
                                                                      0;
        if (expected == 0) continue;
        if (std::strcmp(name, "headFur") == 0)
            foundHead = true;
        else
            foundBody = true;
        const auto &particles = system["particles"];
        ASSERT_TRUE(particles.IsArray());
        ASSERT_EQ(expected, particles.Size());
        const auto &last = particles[expected - 1];
        EXPECT_TRUE(last.HasMember("state"));
        EXPECT_TRUE(last.HasMember("prev_state"));
        EXPECT_TRUE(last.HasMember("size"));
        EXPECT_TRUE(last.HasMember("flag"));
        ASSERT_TRUE(last.HasMember("hair"));
        ASSERT_TRUE(last["hair"].IsArray());
        ASSERT_FALSE(last["hair"].Empty());
        EXPECT_TRUE(last["hair"][0].HasMember("weight"));
    }
    EXPECT_TRUE(foundHead);
    EXPECT_TRUE(foundBody);
}

TEST(utBlenderImporter, emitterParticleStateIsWorldSpace) {
    const char *path = "/usr/src/TestAdnroidNDKSDK/3D-Objekte/formats/blend/Blender Hair Particles with Physics/test 2.blend";
    if (!std::ifstream(path, std::ios::binary)) {
        GTEST_SKIP() << "Hair Physics blend not present";
    }
    Assimp::Importer importer;
    const aiScene *scene = importer.ReadFile(path, 0);
    ASSERT_NE(nullptr, scene) << importer.GetErrorString();
    const aiPhysicsSidecar *sidecar = aiGetPhysicsSidecar(scene);
    ASSERT_NE(nullptr, sidecar);
    ASSERT_NE(nullptr, sidecar->mExtensionsJson);
    rapidjson::Document doc;
    doc.Parse(sidecar->mExtensionsJson);
    ASSERT_FALSE(doc.HasParseError());
    ASSERT_TRUE(doc.HasMember("BLEND_point_instancers"));
    const auto &nodes = doc["BLEND_point_instancers"]["nodes"];
    ASSERT_TRUE(nodes.IsArray());
    ASSERT_EQ(4u, nodes.Size());
    for (const auto &node : nodes.GetArray()) {
        ASSERT_TRUE(node["arraysResolved"].GetBool());
        EXPECT_STREQ("emitter", node["part_kind"].GetString());
        EXPECT_STREQ("world", node["positionsSpace"].GetString());
        EXPECT_STREQ("world", node["orientsSpace"].GetString());
        EXPECT_STREQ("particle_size", node["scalesMeaning"].GetString());
        EXPECT_FALSE(node.HasMember("scalesSpace"));
        EXPECT_EQ(150u, node["positions"].Size());
    }
    bool foundHair = false;
    for (const auto &node : doc["BLEND_physics_particles"]["nodes"].GetArray()) {
        if (!node.HasMember("settings") || !node["settings"].HasMember("childHairPaths")) continue;
        const auto &settings = node["settings"];
        if (settings["childHairPaths"]["strandCount"].GetUint() != 5000) continue;
        foundHair = true;
        const auto &hair = settings["hairPaths"];
        EXPECT_STREQ("hair", hair["positionsSpace"].GetString());
        EXPECT_FALSE(hair.HasMember("worldPositions"));
        ASSERT_TRUE(hair.HasMember("weights"));
        ASSERT_TRUE(hair.HasMember("editflags"));
        EXPECT_EQ(hair["keyCount"].GetUint(), hair["weights"].Size());
        const auto &child = settings["childHairPaths"];
        ASSERT_TRUE(child.HasMember("pa"));
        ASSERT_TRUE(child.HasMember("w"));
        EXPECT_EQ(20000u, child["pa"].Size());
        EXPECT_EQ(20000u, child["w"].Size());
    }
    EXPECT_TRUE(foundHair);
    doc.SetNull();
    doc.GetAllocator().Clear();
    const aiSceneSidecar *sceneSidecar = aiGetSceneSidecar(scene);
    ASSERT_NE(nullptr, sceneSidecar);
    ASSERT_NE(nullptr, sceneSidecar->mExtensionsJson);
    doc.Parse(sceneSidecar->mExtensionsJson);
    ASSERT_FALSE(doc.HasParseError());
    const auto &system = doc["BLEND_scene"]["dna"]["ids"]["OB"]["Sphere"]["particlesystem"][0];
    ASSERT_TRUE(system.HasMember("clmdStatus"));
    EXPECT_STREQ("resolved", system["clmdStatus"].GetString());
    ASSERT_TRUE(system.HasMember("clmd"));
    EXPECT_TRUE(system["clmd"].HasMember("sim_parms"));
    EXPECT_TRUE(system["clmd"].HasMember("coll_parms"));
}

TEST(utBlenderImporter, cityscapesStillRequestsHostDistribution) {
    const char *path = "/usr/src/TestAdnroidNDKSDK/3D-Objekte/formats/blend/2.x/Blade runner style Cityscapes.blend";
    if (!std::ifstream(path, std::ios::binary)) {
        GTEST_SKIP() << "Cityscapes blend not present";
    }
    Assimp::Importer importer;
    const aiScene *scene = importer.ReadFile(path, 0);
    ASSERT_NE(nullptr, scene) << importer.GetErrorString();
    const aiPhysicsSidecar *sidecar = aiGetPhysicsSidecar(scene);
    ASSERT_NE(nullptr, sidecar);
    ASSERT_NE(nullptr, sidecar->mExtensionsJson);
    rapidjson::Document doc;
    doc.Parse(sidecar->mExtensionsJson);
    ASSERT_FALSE(doc.HasParseError());
    ASSERT_TRUE(doc.HasMember("BLEND_point_instancers"));
    const auto &nodes = doc["BLEND_point_instancers"]["nodes"];
    ASSERT_TRUE(nodes.IsArray());
    ASSERT_EQ(2u, nodes.Size());
    for (const auto &node : nodes.GetArray()) {
        EXPECT_FALSE(node["arraysResolved"].GetBool());
        EXPECT_STREQ("face_area_seed_v1", node["hostEval"]["recipe"].GetString());
    }
}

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
#ifndef ASSIMP_BLEND_SUPPORT_ZSTD
    GTEST_SKIP() << "Assimp built without ZSTD support";
#endif
    Assimp::Importer importer;
    const aiScene *scene = importer.ReadFile(ASSIMP_TEST_MODELS_DIR "/BLEND/BlenderDefault_250_zstd.blend", aiProcess_ValidateDataStructure);
    EXPECT_NE(nullptr, scene);
}

TEST(utBlenderImporter, importBlenderFormatV1Header) {
#ifndef ASSIMP_BLEND_SUPPORT_ZSTD
    GTEST_SKIP() << "Assimp built without ZSTD support";
#endif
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
    rapidjson::Document doc;
    doc.Parse(ssc->mExtensionsJson);
    ASSERT_FALSE(doc.HasParseError());
    const auto &modifiers = doc["BLEND_scene"]["dna"]["ids"]["OB"]["Cube"]["modifiers"];
    bool foundNodes = false;
    for (const auto &modifier : modifiers.GetArray()) {
        if (!modifier.HasMember("_dna") || std::strcmp(modifier["_dna"].GetString(), "NodesModifierData") != 0) continue;
        foundNodes = true;
        EXPECT_FALSE(modifier.HasMember("payloadStatus"));
        EXPECT_TRUE(modifier.HasMember("flag"));
        EXPECT_TRUE(modifier.HasMember("bakes_num"));
    }
    EXPECT_TRUE(foundNodes);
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
        // 2.5x stores smoothresh as short (degrees).
        EXPECT_NE(nullptr, std::strstr(sidecar->mExtensionsJson, "\"smoothreshUnit\":\"deg\""));
        if (std::strstr(sidecar->mExtensionsJson, "\"modifierName\":\"Mirror\"")) {
            ++mirroredMeshes;
            EXPECT_NE(nullptr, std::strstr(sidecar->mExtensionsJson, "\"status\":\"not_evaluated\""));
        }
        EXPECT_EQ(0u, scene->mMeshes[i]->mNumBones);
    }
    // Mirror is Presence only: no mirrored mesh copy is created, only the owning object's mesh carries the record.
    EXPECT_EQ(1u, mirroredMeshes);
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
    EXPECT_NEAR(vertexAvg.z, 0.31444501876831055, 0.0001);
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

TEST(utBlenderImporter, skinnedMeshKeepsAuthoredTopologyBuffers) {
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
    bool sawSkinned = false;
    for (unsigned int i = 0; i < scene->mNumMeshes; ++i) {
        const aiMesh *mesh = scene->mMeshes[i];
        const aiMeshSidecar *sc = aiGetMeshSidecar(scene, i);
        if (sc == nullptr) {
            continue;
        }
        const bool hasDeformSidecar = sc->mExtensionsJson != nullptr &&
                                      (std::strstr(sc->mExtensionsJson, "\"deformVerts\"") != nullptr ||
                                              std::strstr(sc->mExtensionsJson, "\"BLEND_skinningBinding\"") != nullptr);
        if (mesh->mNumBones == 0 && !hasDeformSidecar) {
            continue;
        }
        sawSkinned = true;
        // Subsurf is not evaluated, so the authored buffers match the aiMesh topology 1:1.
        unsigned int smooth = 0, cornerEdge = 0, loopEdgeCrease = 0;
        for (unsigned int b = 0; b < sc->mNumBuffers; ++b) {
            const char *n = sc->mBuffers[b].mName.C_Str();
            if (!std::strcmp(n, "faceSmooth")) smooth = sc->mBuffers[b].mNumElements;
            if (!std::strcmp(n, "cornerEdge")) cornerEdge = sc->mBuffers[b].mNumElements;
            if (!std::strcmp(n, "loopEdgeCrease")) loopEdgeCrease = sc->mBuffers[b].mNumElements;
        }
        EXPECT_EQ(mesh->mNumFaces, smooth);
        EXPECT_EQ(mesh->mNumVertices, cornerEdge);
        // cat.blend 2.77 DNA authors MEdge.crease on Cube.001 (all zeros); omit when unread.
        if (!std::strcmp(mesh->mName.C_Str(), "Cube.001")) {
            EXPECT_EQ(mesh->mNumVertices, loopEdgeCrease);
        }
    }
    EXPECT_TRUE(sawSkinned);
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

TEST(utBlenderImporter, cameraDofEnabledFollowsDnaFlag) {
    // 0al73: Water Caustics Camera bpy dof.use_dof=False; focus object Room stays.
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
    const aiSceneSidecar *ssc = aiGetSceneSidecar(scene);
    ASSERT_NE(nullptr, ssc);
    ASSERT_NE(nullptr, ssc->mExtensionsJson);
    rapidjson::Document doc;
    doc.Parse(ssc->mExtensionsJson);
    ASSERT_FALSE(doc.HasParseError());
    ASSERT_TRUE(doc.HasMember("cameras"));
    ASSERT_TRUE(doc["cameras"].IsArray());
    ASSERT_FALSE(doc["cameras"].Empty());
    const auto &cam = doc["cameras"][0];
    ASSERT_TRUE(cam.HasMember("BLEND_camera_dof"));
    const auto &dof = cam["BLEND_camera_dof"];
    ASSERT_TRUE(dof.HasMember("enabled"));
    EXPECT_FALSE(dof["enabled"].GetBool());
    ASSERT_TRUE(dof.HasMember("dna"));
    ASSERT_TRUE(dof["dna"].HasMember("flag"));
    EXPECT_EQ(0, dof["dna"]["flag"].GetInt() & 1);
    ASSERT_TRUE(dof["dna"].HasMember("use_dof"));
    EXPECT_FALSE(dof["dna"]["use_dof"].GetBool());
    ASSERT_TRUE(dof.HasMember("focusObject"));
    EXPECT_STREQ("Room", dof["focusObject"].GetString());
}

TEST(utBlenderImporter, nodeTexNoiseStorageIsLoadVersioned) {
    // 0al74: tiger.blend 2.80 SDNA NodeTexNoise is only NodeTexBase; bpy after load is FBM/3D/True.
    const char *file = "/usr/src/TestAdnroidNDKSDK/3D-Objekte/formats/blend/2.x/tiger/tiger.blend";
    {
        std::ifstream in(file, std::ios::binary);
        if (!in) {
            GTEST_SKIP() << "Tiger blend not present";
        }
    }
    Assimp::Importer importer;
    const aiScene *scene = importer.ReadFile(file, 0);
    ASSERT_NE(nullptr, scene) << importer.GetErrorString();
    bool found = false;
    for (unsigned int i = 0; i < scene->mNumMaterials; ++i) {
        const aiMaterialSidecar *ms = aiGetMaterialSidecar(scene, i);
        if (ms == nullptr || ms->mExtensionsJson == nullptr) {
            continue;
        }
        rapidjson::Document doc;
        doc.Parse(ms->mExtensionsJson);
        if (doc.HasParseError() || !doc.HasMember("BLEND_shader_network")) {
            continue;
        }
        const auto &nodes = doc["BLEND_shader_network"]["nodes"];
        if (!nodes.IsArray()) {
            continue;
        }
        for (const auto &n : nodes.GetArray()) {
            if (!n.HasMember("storage") || !n["storage"].IsObject()) {
                continue;
            }
            const auto &st = n["storage"];
            if (!st.HasMember("dna") || std::strcmp(st["dna"].GetString(), "NodeTexNoise") != 0) {
                continue;
            }
            found = true;
            ASSERT_TRUE(st.HasMember("dimensions"));
            EXPECT_EQ(3, st["dimensions"].GetInt());
            ASSERT_TRUE(st.HasMember("type"));
            EXPECT_EQ(1, st["type"].GetInt());
            ASSERT_TRUE(st.HasMember("typeName"));
            EXPECT_STREQ("FBM", st["typeName"].GetString());
            ASSERT_TRUE(st.HasMember("normalize"));
            EXPECT_EQ(1, st["normalize"].GetInt());
        }
    }
    EXPECT_TRUE(found);
}

TEST(utBlenderImporter, shaderNetworkCategoryWalkAndEngineSettings) {
    const char *fixture = "/usr/src/TestAdnroidNDKSDK/Assimp-Arris.Git.2026/tmp/shader_nodes/all_shadernodes.blend";
    {
        std::ifstream in(fixture, std::ios::binary);
        if (!in) {
            GTEST_SKIP() << "all_shadernodes.blend fixture not present";
        }
    }
    Assimp::Importer importer;
    const aiScene *scene = importer.ReadFile(fixture, 0);
    ASSERT_NE(nullptr, scene) << importer.GetErrorString();
    ASSERT_GT(scene->mNumMaterials, 0u);
    const aiMaterialSidecar *ms = aiGetMaterialSidecar(scene, 0);
    ASSERT_NE(nullptr, ms);
    ASSERT_NE(nullptr, ms->mExtensionsJson);
    rapidjson::Document doc;
    doc.Parse(ms->mExtensionsJson);
    ASSERT_FALSE(doc.HasParseError());
    ASSERT_TRUE(doc.HasMember("BLEND_shader_network"));
    const auto &net = doc["BLEND_shader_network"];
    ASSERT_TRUE(net.HasMember("nodes"));
    bool sawTexCoord = false, sawValToRGB = false, sawMath = false, sawIES = false, sawToRGB = false, sawEevee = false;
    bool sawNoise = false, sawMix = false, sawMap = false, sawBool = false, sawRot = false;
    for (const auto &n : net["nodes"].GetArray()) {
        if (!n.HasMember("idname") || !n["idname"].IsString()) {
            continue;
        }
        const char *id = n["idname"].GetString();
        ASSERT_TRUE(n.HasMember("category")) << id;
        ASSERT_TRUE(n.HasMember("menuPath")) << id;
        if (std::strcmp(id, "ShaderNodeTexCoord") == 0) {
            sawTexCoord = true;
            EXPECT_STREQ("Input", n["category"].GetString());
        } else if (std::strcmp(id, "ShaderNodeValToRGB") == 0) {
            sawValToRGB = true;
            EXPECT_STREQ("Color", n["category"].GetString());
        } else if (std::strcmp(id, "ShaderNodeMath") == 0) {
            sawMath = true;
            EXPECT_STREQ("Math", n["category"].GetString());
            EXPECT_STREQ("Utilities/Math", n["menuPath"].GetString());
        } else if (std::strcmp(id, "ShaderNodeTexIES") == 0) {
            sawIES = true;
            ASSERT_TRUE(n.HasMember("kind"));
            EXPECT_STREQ("TexIES", n["kind"].GetString());
        } else if (std::strcmp(id, "ShaderNodeShaderToRGB") == 0) {
            sawToRGB = true;
            EXPECT_STREQ("ShaderToRGB", n["kind"].GetString());
        } else if (std::strcmp(id, "ShaderNodeEeveeSpecular") == 0) {
            sawEevee = true;
            EXPECT_STREQ("EeveeSpecular", n["kind"].GetString());
        } else if (std::strcmp(id, "ShaderNodeTexNoise") == 0) {
            sawNoise = true;
            ASSERT_TRUE(n.HasMember("storage"));
            EXPECT_EQ(1, n["storage"]["type"].GetInt());
            EXPECT_EQ(1, n["storage"]["normalize"].GetInt());
            ASSERT_TRUE(n.HasMember("properties"));
            EXPECT_STREQ("FBM", n["properties"]["noise_type"].GetString());
            EXPECT_TRUE(n["properties"]["normalize"].GetBool());
        } else if (std::strcmp(id, "ShaderNodeMix") == 0) {
            sawMix = true;
            ASSERT_TRUE(n.HasMember("properties"));
            EXPECT_TRUE(n["properties"]["clamp_factor"].GetBool());
            for (const auto &s : n["inSockets"].GetArray()) {
                if (s.HasMember("typeName") && std::strcmp(s["typeName"].GetString(), "ROTATION") == 0) {
                    sawRot = s.HasMember("rotation");
                }
            }
        } else if (std::strcmp(id, "ShaderNodeMapRange") == 0) {
            sawMap = true;
            EXPECT_STREQ("Math", n["category"].GetString());
            ASSERT_TRUE(n.HasMember("properties"));
            EXPECT_TRUE(n["properties"]["clamp"].GetBool());
            EXPECT_EQ(10, n["properties"]["data_type_code"].GetInt());
        } else if (std::strcmp(id, "ShaderNodeBsdfPrincipled") == 0) {
            ASSERT_TRUE(n.HasMember("properties"));
            ASSERT_TRUE(n["properties"].HasMember("distribution"));
            EXPECT_STREQ(n["distribution"].GetString(), n["properties"]["distribution"].GetString());
            for (const auto &s : n["inSockets"].GetArray()) {
                if (s.HasMember("identifier") && std::strcmp(s["identifier"].GetString(), "Thin Wall") == 0) {
                    sawBool = s.HasMember("value") && s["value"].IsBool();
                }
            }
        }
        if (n.HasMember("outSockets")) {
            int expectIndex = 0;
            for (const auto &s : n["outSockets"].GetArray()) {
                ASSERT_TRUE(s.HasMember("index"));
                EXPECT_EQ(expectIndex++, s["index"].GetInt());
                EXPECT_TRUE(s.HasMember("identifier"));
                EXPECT_TRUE(s.HasMember("type"));
                EXPECT_FALSE(s.HasMember("useCount"));
                EXPECT_FALSE(s.HasMember("usedBy"));
                EXPECT_FALSE(s.HasMember("shared"));
                EXPECT_FALSE(s.HasMember("isFinal"));
            }
        }
        if (n.HasMember("inSockets")) {
            int expectIndex = 0;
            for (const auto &s : n["inSockets"].GetArray()) {
                ASSERT_TRUE(s.HasMember("index"));
                EXPECT_EQ(expectIndex++, s["index"].GetInt());
            }
        }
    }
    EXPECT_TRUE(sawTexCoord && sawValToRGB && sawMath && sawIES && sawToRGB && sawEevee);
    EXPECT_TRUE(sawNoise && sawMix && sawMap && sawBool && sawRot);
    ASSERT_TRUE(net.HasMember("eeveeRoots"));
    ASSERT_TRUE(net.HasMember("cyclesRoots"));
    ASSERT_TRUE(net.HasMember("activeEeveeOutputs"));
    EXPECT_STREQ("Material Output", net["activeEeveeOutputs"][0].GetString());
    ASSERT_TRUE(doc.HasMember("BLEND_material_settings"));
    EXPECT_STREQ("OPAQUE", doc["BLEND_material_settings"]["blend_method"].GetString());
    EXPECT_STREQ("DITHERED", doc["BLEND_material_settings"]["surface_render_method"].GetString());
    EXPECT_FALSE(net.HasMember("sharedResults"));
}

TEST(utBlenderImporter, cityscapesBrickFlattenAndSharedWalk) {
    const char *file = "/usr/src/TestAdnroidNDKSDK/3D-Objekte/formats/blend/2.x/Blade runner style Cityscapes.blend";
    {
        std::ifstream in(file, std::ios::binary);
        if (!in) {
            GTEST_SKIP() << "Cityscapes blend not present";
        }
    }
    Assimp::Importer importer;
    const aiScene *scene = importer.ReadFile(file, 0);
    ASSERT_NE(nullptr, scene) << importer.GetErrorString();
    bool brickOk = false;
    bool sharedOk = false;
    for (unsigned int i = 0; i < scene->mNumMaterials; ++i) {
        const aiMaterialSidecar *ms = aiGetMaterialSidecar(scene, i);
        if (ms == nullptr || ms->mExtensionsJson == nullptr) {
            continue;
        }
        rapidjson::Document doc;
        doc.Parse(ms->mExtensionsJson);
        if (doc.HasParseError() || !doc.HasMember("BLEND_shader_network")) {
            continue;
        }
        const auto &net = doc["BLEND_shader_network"];
        EXPECT_FALSE(net.HasMember("sharedResults"));
        if (net.HasMember("links") && net["links"].IsArray()) {
            int objectConsumers = 0;
            for (const auto &lk : net["links"].GetArray()) {
                if (lk.HasMember("from") && lk["from"].IsString() &&
                        std::strcmp(lk["from"].GetString(), "Texture Coordinate") == 0 &&
                        lk.HasMember("fromSock") && lk["fromSock"].IsString() &&
                        std::strcmp(lk["fromSock"].GetString(), "Object") == 0) {
                    ++objectConsumers;
                }
            }
            if (objectConsumers >= 2) {
                sharedOk = true;
            }
        }
        for (const auto &n : net["nodes"].GetArray()) {
            if (!n.HasMember("storage") || !n["storage"].IsObject()) {
                continue;
            }
            if (!n["storage"].HasMember("dna") || std::strcmp(n["storage"]["dna"].GetString(), "NodeTexBrick") != 0) {
                continue;
            }
            ASSERT_TRUE(n.HasMember("offset_frequency"));
            EXPECT_EQ(n["storage"]["offset_freq"].GetInt(), n["offset_frequency"].GetInt());
            EXPECT_EQ(2, n["offset_frequency"].GetInt());
            brickOk = true;
        }
    }
    EXPECT_TRUE(brickOk);
    EXPECT_TRUE(sharedOk);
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

static void CollectBlenderNodeNames(const aiNode *node, std::set<std::string> &names) {
    if (node == nullptr) {
        return;
    }
    names.insert(node->mName.C_Str());
    for (unsigned int i = 0; i < node->mNumChildren; ++i) {
        CollectBlenderNodeNames(node->mChildren[i], names);
    }
}

static unsigned int ExpectSkinnedBoneNamesMatchNodes(const aiScene *scene) {
    if (scene == nullptr || scene->mRootNode == nullptr) {
        ADD_FAILURE() << "scene/root missing";
        return 0;
    }
    std::set<std::string> nodes;
    CollectBlenderNodeNames(scene->mRootNode, nodes);
    unsigned int skinnedMeshes = 0;
    for (unsigned int mi = 0; mi < scene->mNumMeshes; ++mi) {
        const aiMesh *mesh = scene->mMeshes[mi];
        if (mesh == nullptr || mesh->mNumBones == 0) {
            continue;
        }
        ++skinnedMeshes;
        for (unsigned int bi = 0; bi < mesh->mNumBones; ++bi) {
            const char *boneName = mesh->mBones[bi]->mName.C_Str();
            EXPECT_NE(nullptr, std::strchr(boneName, '|')) << boneName;
            EXPECT_EQ(1u, nodes.count(boneName)) << mesh->mName.C_Str() << " bone " << boneName;
        }
    }
    return skinnedMeshes;
}

TEST(utBlenderImporter, skinnedMeshBoneNamesMatchArmatureNodes) {
    // classroom.blend converts the jalousie meshes before their sibling store armatures.
    // cat.blend parents the skinned meshes under the armature. Both must bind to Armature|Bone.
    const char *classroom =
            "/usr/src/TestAdnroidNDKSDK/3D-Objekte/formats/blend/2.x/classroom/classroom.blend";
    const char *cat =
            "/usr/src/TestAdnroidNDKSDK/3D-Objekte/formats/blend/Rigged and animated Cat/cat.blend";
    bool ran = false;
    {
        std::ifstream in(classroom, std::ios::binary);
        if (in) {
            Assimp::Importer importer;
            const aiScene *scene = importer.ReadFile(classroom, 0);
            ASSERT_NE(nullptr, scene) << importer.GetErrorString();
            const unsigned int skinned = ExpectSkinnedBoneNamesMatchNodes(scene);
            // classroom jalousies are Assimp LBS only when deformflag is VGROUP without constraints.
            if (skinned == 0u) {
                bool sawDeformSidecar = false;
                for (unsigned int i = 0; i < scene->mNumMeshes; ++i) {
                    const aiMeshSidecar *sc = aiGetMeshSidecar(scene, i);
                    if (sc != nullptr && sc->mExtensionsJson != nullptr &&
                            std::strstr(sc->mExtensionsJson, "\"deformVerts\"") != nullptr) {
                        sawDeformSidecar = true;
                        break;
                    }
                }
                EXPECT_TRUE(sawDeformSidecar);
            }
            ran = true;
        }
    }
    {
        std::ifstream in(cat, std::ios::binary);
        if (in) {
            Assimp::Importer importer;
            const aiScene *scene = importer.ReadFile(cat, 0);
            ASSERT_NE(nullptr, scene) << importer.GetErrorString();
            const unsigned int skinned = ExpectSkinnedBoneNamesMatchNodes(scene);
            bool sawDeformSidecar = false;
            for (unsigned int i = 0; i < scene->mNumMeshes; ++i) {
                const aiMeshSidecar *sc = aiGetMeshSidecar(scene, i);
                if (sc != nullptr && sc->mExtensionsJson != nullptr &&
                        std::strstr(sc->mExtensionsJson, "\"deformVerts\"") != nullptr &&
                        std::strstr(sc->mExtensionsJson, "\"vertex_group_names\"") != nullptr) {
                    sawDeformSidecar = true;
                    break;
                }
            }
            EXPECT_TRUE(sawDeformSidecar);
            // Constraints / Preserve Volume: typed aiBone is not the Host path.
            (void)skinned;
            ran = true;
        }
    }
    if (!ran) {
        GTEST_SKIP() << "classroom.blend and cat.blend not present";
    }
}

/// This test contains a default cube with subdivision surface modifier and a default cube with subdivision surface applied.
/// The modifier is Presence only: the modifier cube keeps its authored (base) topology, the applied cube is the evaluated one.
TEST_F(utBlenderImporterExporter, importBlendWithSubdivisionSurface) {
    Assimp::Importer importer;
    const aiScene *scene = importer.ReadFile(ASSIMP_TEST_MODELS_DIR "/BLEND/subdivision_test_277.blend", aiProcess_ValidateDataStructure);
    ASSERT_NE(nullptr, scene);
    ASSERT_EQ(scene->mNumMeshes, 2u);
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

TEST(utBlenderImporter, uv1AuthoredAllZeroUvMapIsEmitted) {
    const char *path = "/usr/src/TestAdnroidNDKSDK/3D-Objekte/formats/blend/5.x/raycast-line.blend";
    if (!std::ifstream(path, std::ios::binary)) {
        GTEST_SKIP() << "raycast-line.blend not present";
    }
    Assimp::Importer importer;
    const aiScene *scene = importer.ReadFile(path, 0);
    ASSERT_NE(nullptr, scene) << importer.GetErrorString();

    auto nodeHasMeshNamed = [&](const aiNode *n, const char *want, const aiMesh *&outMesh) -> bool {
        std::function<bool(const aiNode *)> walk = [&](const aiNode *node) -> bool {
            if (node == nullptr) {
                return false;
            }
            const bool hit = std::strcmp(node->mName.C_Str(), want) == 0;
            for (unsigned int i = 0; i < node->mNumMeshes; ++i) {
                const aiMesh *mesh = scene->mMeshes[node->mMeshes[i]];
                if (mesh == nullptr) {
                    continue;
                }
                if (hit || std::strcmp(mesh->mName.C_Str(), want) == 0) {
                    outMesh = mesh;
                    return true;
                }
            }
            for (unsigned int c = 0; c < node->mNumChildren; ++c) {
                if (walk(node->mChildren[c])) {
                    return true;
                }
            }
            return false;
        };
        return walk(n);
    };

    const aiMesh *cyl = nullptr;
    ASSERT_TRUE(nodeHasMeshNamed(scene->mRootNode, "Cylinder.020", cyl) ||
                nodeHasMeshNamed(scene->mRootNode, "GEO-Chest_Connector", cyl));
    ASSERT_NE(nullptr, cyl);
    EXPECT_GE(cyl->GetNumUVChannels(), 1u);
    ASSERT_NE(nullptr, cyl->mTextureCoords[0]);
    ASSERT_GT(cyl->mNumVertices, 0u);

    const aiMesh *cube002 = nullptr;
    if (nodeHasMeshNamed(scene->mRootNode, "Cube.002", cube002) ||
            nodeHasMeshNamed(scene->mRootNode, "GEO-Head_plates", cube002)) {
        ASSERT_NE(nullptr, cube002);
        EXPECT_GE(cube002->GetNumUVChannels(), 1u);
    }
}

TEST(utBlenderImporter, skeletonArmXrayDeformSidecarPresence) {
    const char *path = "/usr/src/TestAdnroidNDKSDK/3D-Objekte/formats/blend/5.x/skeleton-arm-xray.blend";
    if (!std::ifstream(path, std::ios::binary)) {
        GTEST_SKIP() << "skeleton-arm-xray.blend not present";
    }
    Assimp::Importer importer;
    const aiScene *scene = importer.ReadFile(path, 0);
    ASSERT_NE(nullptr, scene) << importer.GetErrorString();

    bool sawPlane002 = false;
    bool sawPlane003 = false;
    for (unsigned int i = 0; i < scene->mNumMeshes; ++i) {
        const aiMesh *mesh = scene->mMeshes[i];
        if (mesh == nullptr) {
            continue;
        }
        const char *name = mesh->mName.C_Str();
        const bool is002 = std::strstr(name, "Plane.002") != nullptr;
        const bool is003 = std::strstr(name, "Plane.003") != nullptr;
        if (!is002 && !is003) {
            continue;
        }
        if (is002) {
            sawPlane002 = true;
        }
        if (is003) {
            sawPlane003 = true;
        }
        EXPECT_EQ(0u, mesh->mNumBones);
        const aiMeshSidecar *sc = aiGetMeshSidecar(scene, i);
        ASSERT_NE(nullptr, sc);
        ASSERT_NE(nullptr, sc->mExtensionsJson);
        EXPECT_NE(nullptr, std::strstr(sc->mExtensionsJson, "\"vertex_group_names\""));
        EXPECT_NE(nullptr, std::strstr(sc->mExtensionsJson, "\"deformVerts\""));
        EXPECT_NE(nullptr, std::strstr(sc->mExtensionsJson, "\"deformflag\""));
    }
    EXPECT_TRUE(sawPlane002);
    EXPECT_TRUE(sawPlane003);
}
