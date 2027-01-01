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
#include "UnitTestPCH.h"
#include "AssetLib/Blender/BlenderDnaDump.h"
#include "AssetLib/Blender/BlenderIntermediate.h"
#include "Common/ScenePrivate.h"
#include <assimp/MemoryIOWrapper.h>
#include <assimp/camera.h>
#include <assimp/light.h>
#include <assimp/mesh.h>
#include <assimp/texture.h>
#include <cstdio>

using namespace ::Assimp;
using namespace ::Assimp::Blender;

class BlenderIntermediateTest : public ::testing::Test {
    // empty
};

#define NAME_1 "name1"
#define NAME_2 "name2"

// Updated this test after fixing #1776:
// A comparator in C++ is used for ordering and must implement strict weak ordering,
// which means it must return false for equal values.
// The C++ standard defines and expects this behavior: true if lhs < rhs, false otherwise.
TEST_F(BlenderIntermediateTest, ConversionData_ObjectCompareTest) {
    Object obj1, obj2;
    strncpy(obj1.id.name, NAME_1, sizeof(obj1.id.name));
    strncpy(obj2.id.name, NAME_2, sizeof(obj2.id.name));

    Blender::ObjectCompare cmp_true_because_first_is_smaller_than_second;
    bool res(cmp_true_because_first_is_smaller_than_second(&obj1, &obj2));
    EXPECT_TRUE(res);

    Blender::ObjectCompare cmp_false_because_equal;
    res = cmp_false_because_equal(&obj1, &obj1);
    EXPECT_FALSE(res);

    Blender::ObjectCompare cmp_false_because_first_is_greater_than_second;
    res = cmp_false_because_first_is_greater_than_second(&obj2, &obj1);
    EXPECT_FALSE(res);

    Object prefix, extended;
    std::snprintf(prefix.id.name, sizeof(prefix.id.name), "%s", "OBstore_armature");
    std::snprintf(extended.id.name, sizeof(extended.id.name), "%s", "OBstore_armature.001");
    Blender::ObjectCompare cmp;
    EXPECT_TRUE(cmp(&prefix, &extended));
    EXPECT_FALSE(cmp(&extended, &prefix));
    EXPECT_FALSE(cmp(&prefix, &prefix));
}

TEST_F(BlenderIntermediateTest, UnboundAnimationSidecarIsAccessibleWithoutTypedAnimation) {
    aiScene scene;
    auto *sidecar = new aiAnimationSidecar();
    sidecar->mNumBuffers = 1;
    sidecar->mBuffers = new aiSidecarBuffer[1];
    sidecar->mBuffers[0].mName.Set("sample");
    ScenePriv(&scene)->mUnboundAnimationSidecars.push_back({ aiString("Action"), sidecar });

    ASSERT_EQ(0u, scene.mNumAnimations);
    EXPECT_TRUE(aiSceneHasAnimationSidecar(&scene));
    ASSERT_EQ(1u, aiGetNumUnboundAnimationSidecars(&scene));
    aiString name;
    const aiAnimationSidecar *actual = aiGetUnboundAnimationSidecar(&scene, 0, &name);
    ASSERT_NE(nullptr, actual);
    EXPECT_STREQ("Action", name.C_Str());
    ASSERT_EQ(1u, actual->mNumBuffers);
    EXPECT_STREQ("sample", actual->mBuffers[0].mName.C_Str());
    EXPECT_EQ(nullptr, aiGetUnboundAnimationSidecar(&scene, 1, nullptr));
    EXPECT_EQ(0u, aiGetNumUnboundAnimationSidecars(nullptr));
}

TEST_F(BlenderIntermediateTest, ParticleDnaArraysAreNotLimitedAndBoidPointersAreSingle) {
    constexpr size_t count = 70000;
    constexpr uint64_t particleAddress = 0x10000000;
    constexpr uint64_t boidAddress = 0x20000000;
    constexpr size_t particleSize = 12;
    std::vector<uint8_t> bytes(8 + count * particleSize + count * 4);
    auto writeLittle = [&bytes](size_t offset, uint64_t value, size_t width) {
        for (size_t i = 0; i < width; ++i)
            bytes[offset + i] = static_cast<uint8_t>(value >> (i * 8));
    };
    writeLittle(0, particleAddress, 8);
    for (size_t i = 0; i < count; ++i) {
        writeLittle(8 + i * particleSize, i, 4);
        writeLittle(8 + i * particleSize + 4, boidAddress + i * 4, 8);
        writeLittle(8 + count * particleSize + i * 4, i, 4);
    }

    FileDatabase db;
    db.i64bit = true;
    db.little = true;
    db.reader = std::make_shared<StreamReaderAny>(new MemoryIOStream(bytes.data(), bytes.size()), true);
    auto addStructure = [&db](const char *name, size_t size) -> Structure & {
        db.dna.indices[name] = db.dna.structures.size();
        db.dna.structures.emplace_back();
        Structure &structure = db.dna.structures.back();
        structure.name = name;
        structure.size = size;
        return structure;
    };
    auto addField = [](Structure &s, const char *name, const char *type, size_t offset, size_t size, unsigned flags) {
        Field f;
        f.dna_name = name;
        f.type = type;
        f.size = size;
        f.offset = offset;
        f.array_sizes[0] = f.array_sizes[1] = 1;
        f.pointer_depth = 0;
        for (char c : f.dna_name) {
            if (c == '*') {
                ++f.pointer_depth;
            }
        }
        f.flags = flags;
        size_t i = 0;
        while (i < f.dna_name.size() && f.dna_name[i] == '*') {
            ++i;
        }
        f.name = f.dna_name.substr(i);
        s.indices[f.name] = s.fields.size();
        s.fields.push_back(f);
    };
    Structure &system = addStructure("ParticleSystem", 8);
    addField(system, "*particles", "ParticleData", 0, 8, FieldFlag_Pointer);
    Structure &particle = addStructure("ParticleData", particleSize);
    addField(particle, "value", "int", 0, 4, 0);
    addField(particle, "*boid", "BoidParticle", 4, 8, FieldFlag_Pointer);
    Structure &boid = addStructure("BoidParticle", 4);
    addField(boid, "value", "int", 0, 4, 0);
    addStructure("int", 4);

    FileBlockHead particles{};
    particles.id = "DATA";
    particles.start = 8;
    particles.size = count * particleSize;
    particles.address.val = particleAddress;
    particles.dna_index = 1;
    particles.num = count;
    db.entries.push_back(particles);
    FileBlockHead boids{};
    boids.id = "DATA";
    boids.start = 8 + count * particleSize;
    boids.size = count * 4;
    boids.address.val = boidAddress;
    boids.dna_index = 2;
    boids.num = count;
    db.entries.push_back(boids);

    rapidjson::Document doc;
    doc.SetObject();
    BlendDnaDumper dumper(db);
    rapidjson::Value result = dumper.DumpStructAtPos("ParticleSystem", 0, 0, doc.GetAllocator());
    ASSERT_TRUE(result.HasMember("particles"));
    ASSERT_TRUE(result["particles"].IsArray());
    ASSERT_EQ(count, result["particles"].Size());
    const auto &last = result["particles"][count - 1];
    EXPECT_EQ(count - 1, last["value"].GetUint());
    ASSERT_TRUE(last.HasMember("boid"));
    ASSERT_TRUE(last["boid"].IsObject());
    EXPECT_EQ(count - 1, last["boid"]["value"].GetUint());
    EXPECT_FALSE(result.HasMember("_truncated"));
}

TEST_F(BlenderIntermediateTest, IdPropertyPayloadsRetainStoredStringAndDoubleArray) {
    constexpr size_t stringLength = 2050;
    constexpr size_t arrayCount = 70000;
    constexpr size_t propertySize = 24;
    constexpr size_t propertyStart = 32;
    constexpr size_t stringStart = propertyStart + 4 * propertySize;
    constexpr size_t arrayStart = stringStart + stringLength;
    constexpr size_t byteStart = arrayStart + arrayCount * 8;
    constexpr size_t childStart = byteStart + 4;
    constexpr uint64_t property1 = 0x10000000;
    constexpr uint64_t property2 = 0x10000100;
    constexpr uint64_t property3 = 0x10000200;
    constexpr uint64_t property4 = 0x10000300;
    constexpr uint64_t stringAddress = 0x20000000;
    constexpr uint64_t arrayAddress = 0x30000000;
    constexpr uint64_t byteAddress = 0x40000000;
    constexpr uint64_t childAddress = 0x50000000;
    std::vector<uint8_t> bytes(childStart + 2 * propertySize, 0);
    auto writeLittle = [&bytes](size_t offset, uint64_t value, size_t width) {
        for (size_t i = 0; i < width; ++i)
            bytes[offset + i] = static_cast<uint8_t>(value >> (i * 8));
    };
    writeLittle(0, property1, 8);
    writeLittle(8, property2, 8);
    writeLittle(16, property3, 8);
    writeLittle(24, property4, 8);
    writeLittle(propertyStart + 4, stringLength, 4);
    writeLittle(propertyStart + 8, stringAddress, 8);
    std::fill(bytes.begin() + stringStart, bytes.begin() + arrayStart - 1, 'x');
    bytes[stringStart + 123] = 0;
    const size_t second = propertyStart + propertySize;
    bytes[second] = 5;
    bytes[second + 1] = 8;
    writeLittle(second + 4, arrayCount, 4);
    writeLittle(second + 8, arrayAddress, 8);
    const double precise = 1.0000000000000002;
    uint64_t bits = 0;
    std::memcpy(&bits, &precise, sizeof(bits));
    for (size_t i = 0; i < arrayCount; ++i)
        writeLittle(arrayStart + i * 8, bits, 8);
    const size_t third = second + propertySize;
    bytes[third + 1] = 1;
    writeLittle(third + 4, 4, 4);
    writeLittle(third + 8, byteAddress, 8);
    bytes[byteStart] = 0;
    bytes[byteStart + 1] = 255;
    bytes[byteStart + 2] = 1;
    bytes[byteStart + 3] = 128;
    const size_t fourth = third + propertySize;
    bytes[fourth] = 9;
    writeLittle(fourth + 4, 2, 4);
    writeLittle(fourth + 8, childAddress, 8);
    bytes[childStart] = 1;
    writeLittle(childStart + 16, 42, 4);
    bytes[childStart + propertySize] = 8;
    writeLittle(childStart + propertySize + 16, bits, 8);

    FileDatabase db;
    db.i64bit = true;
    db.little = true;
    db.reader = std::make_shared<StreamReaderAny>(new MemoryIOStream(bytes.data(), bytes.size()), true);
    auto addStructure = [&db](const char *name, size_t size) -> Structure & {
        db.dna.indices[name] = db.dna.structures.size();
        db.dna.structures.emplace_back();
        Structure &structure = db.dna.structures.back();
        structure.name = name;
        structure.size = size;
        return structure;
    };
    auto addField = [](Structure &s, const char *name, const char *type, size_t offset, size_t size, unsigned flags) {
        Field f;
        f.dna_name = name;
        f.type = type;
        f.size = size;
        f.offset = offset;
        f.array_sizes[0] = f.array_sizes[1] = 1;
        f.pointer_depth = 0;
        for (char c : f.dna_name) {
            if (c == '*') {
                ++f.pointer_depth;
            }
        }
        f.flags = flags;
        size_t i = 0;
        while (i < f.dna_name.size() && f.dna_name[i] == '*') {
            ++i;
        }
        f.name = f.dna_name.substr(i);
        s.indices[f.name] = s.fields.size();
        s.fields.push_back(f);
    };
    Structure &settings = addStructure("NodesModifierSettings", 8);
    addField(settings, "*properties", "IDProperty", 0, 8, FieldFlag_Pointer);
    Structure &property = addStructure("IDProperty", propertySize);
    addField(property, "type", "char", 0, 1, 0);
    addField(property, "subtype", "char", 1, 1, 0);
    addField(property, "len", "int", 4, 4, 0);
    addField(property, "data", "IDPropertyData", 8, 16, 0);
    Structure &data = addStructure("IDPropertyData", 16);
    addField(data, "*pointer", "void", 0, 8, FieldFlag_Pointer);
    addField(data, "val", "int", 8, 4, 0);
    addField(data, "val2", "int", 12, 4, 0);
    addStructure("char", 1);
    addStructure("int", 4);
    auto addBlock = [&db](uint64_t address, size_t start, size_t size, unsigned dna, size_t count) {
        FileBlockHead block{};
        block.id = "DATA";
        block.address.val = address;
        block.start = start;
        block.size = size;
        block.dna_index = dna;
        block.num = count;
        db.entries.push_back(block);
    };
    addBlock(property1, propertyStart, propertySize, 1, 1);
    addBlock(property2, second, propertySize, 1, 1);
    addBlock(property3, third, propertySize, 1, 1);
    addBlock(property4, fourth, propertySize, 1, 1);
    addBlock(stringAddress, stringStart, stringLength, 3, stringLength);
    addBlock(arrayAddress, arrayStart, arrayCount * 8, 4, arrayCount);
    addBlock(byteAddress, byteStart, 4, 3, 4);
    addBlock(childAddress, childStart, 2 * propertySize, 1, 2);

    rapidjson::Document doc;
    doc.SetObject();
    BlendDnaDumper dumper(db);
    rapidjson::Value stringResult = dumper.DumpStructAtPos("NodesModifierSettings", 0, 0, doc.GetAllocator());
    ASSERT_TRUE(stringResult.HasMember("properties"));
    ASSERT_TRUE(stringResult["properties"].HasMember("value"));
    const auto &text = stringResult["properties"]["value"];
    ASSERT_TRUE(text.IsString());
    ASSERT_EQ(stringLength - 1, text.GetStringLength());
    EXPECT_EQ('\0', text.GetString()[123]);
    EXPECT_EQ('x', text.GetString()[stringLength - 2]);

    rapidjson::Value arrayResult = dumper.DumpStructAtPos("NodesModifierSettings", 8, 0, doc.GetAllocator());
    ASSERT_TRUE(arrayResult.HasMember("properties"));
    ASSERT_TRUE(arrayResult["properties"].HasMember("value"));
    const auto &array = arrayResult["properties"]["value"];
    ASSERT_TRUE(array.IsArray());
    ASSERT_EQ(arrayCount, array.Size());
    EXPECT_DOUBLE_EQ(precise, array[arrayCount - 1].GetDouble());
    EXPECT_FALSE(arrayResult.HasMember("_truncated"));

    rapidjson::Value byteResult = dumper.DumpStructAtPos("NodesModifierSettings", 16, 0, doc.GetAllocator());
    const auto &rawBytes = byteResult["properties"]["value"];
    ASSERT_TRUE(rawBytes.IsArray());
    ASSERT_EQ(4u, rawBytes.Size());
    EXPECT_EQ(0u, rawBytes[0].GetUint());
    EXPECT_EQ(255u, rawBytes[1].GetUint());
    EXPECT_EQ(128u, rawBytes[3].GetUint());

    rapidjson::Value childResult = dumper.DumpStructAtPos("NodesModifierSettings", 24, 0, doc.GetAllocator());
    const auto &children = childResult["properties"]["value"];
    ASSERT_TRUE(children.IsArray());
    ASSERT_EQ(2u, children.Size());
    EXPECT_EQ(42, children[0]["value"].GetInt());
    EXPECT_DOUBLE_EQ(precise, children[1]["value"].GetDouble());

}
