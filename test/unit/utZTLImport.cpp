/*
---------------------------------------------------------------------------
Open Asset Import Library (assimp)
---------------------------------------------------------------------------
*/

#include "UnitTestPCH.h"

#include <assimp/Importer.hpp>
#include <assimp/metadata.h>
#include <assimp/scene.h>

using namespace Assimp;

class utZTLImport : public ::testing::Test {};

TEST_F(utZTLImport, identifyMinimalHeader) {
    Importer importer;
    const aiScene *scene = importer.ReadFile(ASSIMP_TEST_MODELS_DIR "/ZTL/minimal_header.ztl", 0);
    ASSERT_NE(nullptr, scene);
    EXPECT_NE(0u, scene->mFlags & AI_SCENE_FLAGS_INCOMPLETE);
    ASSERT_NE(nullptr, scene->mRootNode);
    ASSERT_NE(nullptr, scene->mMetaData);

    bool geometryDecoded = true;
    ASSERT_TRUE(scene->mMetaData->Get("ZTL_geometryDecoded", geometryDecoded));
    EXPECT_FALSE(geometryDecoded);

    aiString version;
    ASSERT_TRUE(scene->mMetaData->Get("ZTL_version", version));
    EXPECT_STREQ("4.31", version.C_Str());

    uint64_t meshChunks = 0;
    ASSERT_TRUE(scene->mMetaData->Get("ZTL_meshChunkCount", meshChunks));
    EXPECT_EQ(1u, meshChunks);
    ASSERT_EQ(1u, scene->mRootNode->mNumChildren);
    ASSERT_NE(nullptr, scene->mRootNode->mChildren[0]->mMetaData);
    uint64_t vertexCount = 0;
    ASSERT_TRUE(scene->mRootNode->mChildren[0]->mMetaData->Get("ZTL_vertexCount", vertexCount));
    EXPECT_EQ(2u, vertexCount);
    uint64_t uncompressed = 0;
    ASSERT_TRUE(scene->mRootNode->mChildren[0]->mMetaData->Get("ZTL_uncompressedBytes", uncompressed));
    EXPECT_EQ(24u, uncompressed);
}

TEST_F(utZTLImport, canReadExtension) {
    Importer importer;
    EXPECT_NE(nullptr, importer.GetImporter("ztl"));
}
