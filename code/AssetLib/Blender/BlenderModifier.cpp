/*
Open Asset Import Library (assimp)
----------------------------------------------------------------------

Copyright (c) 2006-2026, assimp team

All rights reserved.

Redistribution and use of this software in source and binary forms,
with or without modification, are permitted provided that the
following conditions are met:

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

----------------------------------------------------------------------
*/

/** @file  BlenderModifier.cpp
 *  @brief Implementation of some blender modifiers (i.e subdivision, mirror).
 */

#ifndef ASSIMP_BUILD_NO_BLEND_IMPORTER

#include "BlenderModifier.h"
#include "BlenderIntermediate.h"
#include "BlenderMeshAttributes.h"
#include <assimp/SceneCombiner.h>
#include <assimp/Subdivision.h>
#include <assimp/scene.h>
#include <assimp/sidecar.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <functional>
#include <memory>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

using namespace Assimp;
using namespace Assimp::Blender;

template <typename T>
BlenderModifier *god() {
    return new T();
}

// add all available modifiers here
typedef BlenderModifier *(*fpCreateModifier)();
static const fpCreateModifier creators[] = {
    &god<BlenderModifier_Mirror>,
    &god<BlenderModifier_Subdivision>,
    &god<BlenderModifier_ParticleSystem>,

    nullptr // sentinel
};

namespace {

void BlendRecordWeightTransfer(ConversionData &conv, unsigned int meshIndex, const Object &object,
        const ModifierData &modifier, const char *status) {
    if (meshIndex >= conv.meshSidecarJson.size()) {
        return;
    }
    rapidjson::Document &doc = conv.meshSidecarJson[meshIndex];
    if (!doc.IsObject() || !doc.HasMember("BLEND_skinningBinding") ||
            !doc["BLEND_skinningBinding"].IsObject()) {
        return;
    }
    auto &allocator = doc.GetAllocator();
    rapidjson::Value &binding = doc["BLEND_skinningBinding"];
    if (!binding.HasMember("weightTransfers")) {
        binding.AddMember("weightTransfers", rapidjson::Value(rapidjson::kArrayType), allocator);
    }
    int index = 0;
    const SharedModifierData *cur = static_cast<const SharedModifierData *>(object.modifiers.first.get());
    for (; cur != nullptr && &cur->modifier != &modifier;
            cur = static_cast<const SharedModifierData *>(cur->modifier.next.get()), ++index) {
    }
    rapidjson::Value entry(rapidjson::kObjectType);
    if (cur != nullptr) {
        entry.AddMember("modifierIndex", index, allocator);
    }
    entry.AddMember("modifierName", rapidjson::Value(modifier.name, allocator), allocator);
    entry.AddMember("modifierType", modifier.type, allocator);
    entry.AddMember("status", rapidjson::Value(status, allocator), allocator);
    if (cur != nullptr && binding.HasMember("modifierIndex") && binding["modifierIndex"].IsInt() &&
            index > binding["modifierIndex"].GetInt()) {
        // Modifier evaluated after the Armature modifier: state whether it is part of the emitted mesh.
        const bool unsupported = std::strcmp(status, "not_evaluated") == 0;
        const bool unresolved = std::strcmp(status, "unresolved") == 0;
        rapidjson::Value post(rapidjson::kObjectType);
        post.AddMember("modifierIndex", index, allocator);
        post.AddMember("modifierName", rapidjson::Value(modifier.name, allocator), allocator);
        post.AddMember("modifierType", modifier.type, allocator);
        post.AddMember("status", rapidjson::Value(unsupported ? "unsupported" : unresolved ? "unresolved" :
                                                                                             "evaluated",
                                         allocator),
                allocator);
        if (unsupported) {
            post.AddMember("reason", "modifier is not evaluated by Assimp; emitted positions do not include it", allocator);
        } else if (unresolved) {
            post.AddMember("reason", "skin weights could not be carried through this modifier", allocator);
        }
        if (!binding.HasMember("postArmature")) {
            binding.AddMember("postArmature", rapidjson::Value(rapidjson::kObjectType), allocator);
        }
        rapidjson::Value &pa = binding["postArmature"];
        if (!pa.HasMember("modifiers")) {
            pa.AddMember("modifiers", rapidjson::Value(rapidjson::kArrayType), allocator);
        }
        pa["modifiers"].PushBack(post, allocator);
    }
    binding["weightTransfers"].PushBack(entry, allocator);
    if (binding.HasMember("finalWeightsStatus") && binding["finalWeightsStatus"].IsString()) {
        rapidjson::Value &finalStatus = binding["finalWeightsStatus"];
        const char *previous = finalStatus.GetString();
        if (std::strcmp(previous, "not_emitted") != 0) {
            if (std::strcmp(status, "unresolved") == 0 || std::strcmp(status, "not_evaluated") == 0) {
                finalStatus.SetString(status, allocator);
            } else if (std::strcmp(status, "preserved") == 0 &&
                       (std::strcmp(previous, "source_weights") == 0 || std::strcmp(previous, "preserved") == 0)) {
                finalStatus.SetString("preserved", allocator);
            }
        }
    }
}

} // namespace

// ------------------------------------------------------------------------------------------------
void BlenderModifierShowcase::ApplyModifiers(aiNode &out, ConversionData &conv_data, const Scene &in, const Object &orig_object) {
    size_t cnt = 0u, ful = 0u;

    // NOTE: this cast is potentially unsafe by design, so we need to perform type checks before
    // we're allowed to dereference the pointers without risking to crash. We might still be
    // invoking UB btw - we're assuming that the ModifierData member of the respective modifier
    // structures is at offset sizeof(vftable) with no padding.
    const SharedModifierData *cur = static_cast<const SharedModifierData *>(orig_object.modifiers.first.get());
    for (; cur; cur = static_cast<const SharedModifierData *>(cur->modifier.next.get()), ++ful) {
        ai_assert(cur->dna_type);

        const Structure *s = conv_data.db.dna.Get(cur->dna_type);
        if (!s) {
            ASSIMP_LOG_WARN("BlendModifier: could not resolve DNA name: ", cur->dna_type);
            continue;
        }

        // this is a common trait of all XXXMirrorData structures in BlenderDNA
        const Field *f = s->Get("modifier");
        if (!f || f->offset != 0) {
            ASSIMP_LOG_WARN("BlendModifier: expected a `modifier` member at offset 0");
            continue;
        }

        s = conv_data.db.dna.Get(f->type);
        if (!s || s->name != "ModifierData") {
            ASSIMP_LOG_WARN("BlendModifier: expected a ModifierData structure as first member");
            continue;
        }

        // now, we can be sure that we should be fine to dereference *cur* as
        // ModifierData (with the above note).
        const ModifierData &dat = cur->modifier;

        const fpCreateModifier *curgod = creators;
        std::vector<BlenderModifier *>::iterator curmod = cached_modifiers->begin(), endmod = cached_modifiers->end();

        for (; *curgod; ++curgod, ++curmod) { // allocate modifiers on the fly
            if (curmod == endmod) {
                cached_modifiers->push_back((*curgod)());

                endmod = cached_modifiers->end();
                curmod = endmod - 1;
            }

            BlenderModifier *const modifier = *curmod;
            if (modifier->IsActive(dat)) {
                // Header ModifierData.type alone is not enough. A Generic converted hull
                // can still carry eModifierType_Mirror while allocating only the header;
                // DoIt must not static_cast unless converted_hull matches RequiredDnaType.
                const char *need = modifier->RequiredDnaType();
                if (need != nullptr && !BlendElemConvertedHullIs(*cur, need)) {
                    const char *have = cur->converted_hull ? cur->converted_hull : cur->dna_type;
                    ASSIMP_LOG_DEBUG("BlendModifier: skip `", dat.name, "` handler - converted hull `",
                            have ? have : "?", "`, need `", need, "`");
                    continue;
                }
                modifier->DoIt(out, conv_data, *static_cast<const ElemBase *>(cur), in, orig_object);
                cnt++;

                curgod = nullptr;
                break;
            }
        }
        if (curgod) {
            // Untyped / sidecar-deferred modifiers are expected; avoid Warn spam.
            ASSIMP_LOG_DEBUG("Couldn't find a handler for modifier: ", dat.name);
            if (dat.type != ModifierData::eModifierType_Armature &&
                    dat.type != ModifierData::eModifierType_ParticleSystem) {
                for (unsigned int i = 0; i < out.mNumMeshes; ++i) {
                    BlendRecordWeightTransfer(conv_data, out.mMeshes[i], orig_object, dat, "not_evaluated");
                }
            }
        }
    }

    // Even though we managed to resolve some or all of the modifiers on this
    // object, we still can't say whether our modifier implementations were
    // able to fully do their job.
    if (ful) {
        ASSIMP_LOG_DEBUG("BlendModifier: found handlers for ", cnt, " of ", ful, " modifiers on `", orig_object.id.name,
                "`, check log messages above for errors");
    }
}

// ------------------------------------------------------------------------------------------------
bool BlenderModifier_Mirror::IsActive(const ModifierData &modin) {
    return modin.type == ModifierData::eModifierType_Mirror;
}

// ------------------------------------------------------------------------------------------------
void BlenderModifier_Mirror::DoIt(aiNode &out, ConversionData &conv_data, const ElemBase &orig_modifier,
        const Scene & /*in*/,
        const Object &orig_object) {
    // hijacking the ABI, see the big note in BlenderModifierShowcase::ApplyModifiers()
    const MirrorModifierData &mir = static_cast<const MirrorModifierData &>(orig_modifier);
    ai_assert(mir.modifier.type == ModifierData::eModifierType_Mirror);
    std::shared_ptr<Object> mirror_ob = mir.mirror_ob.lock();

    conv_data.meshes->reserve(conv_data.meshes->size() + out.mNumMeshes);

    // XXX not entirely correct, mirroring on two axes results in 4 distinct objects in blender ...

    const size_t mirrorBase = conv_data.meshes->size();
    if (conv_data.meshSidecarJson.size() < mirrorBase) {
        conv_data.meshSidecarJson.resize(mirrorBase);
    }
    if (conv_data.meshSrcVertDna.size() < mirrorBase) {
        conv_data.meshSrcVertDna.resize(mirrorBase);
    }

    // take all input meshes and clone them
    for (unsigned int i = 0; i < out.mNumMeshes; ++i) {
        aiMesh *mesh;
        SceneCombiner::Copy(&mesh, conv_data.meshes[out.mMeshes[i]]);

        const float xs = mir.flag & MirrorModifierData::Flags_AXIS_X ? -1.f : 1.f;
        const float ys = mir.flag & MirrorModifierData::Flags_AXIS_Y ? -1.f : 1.f;
        const float zs = mir.flag & MirrorModifierData::Flags_AXIS_Z ? -1.f : 1.f;

        if (mirror_ob) {
            const aiVector3D center(mirror_ob->obmat[3][0], mirror_ob->obmat[3][1], mirror_ob->obmat[3][2]);
            for (unsigned int j = 0; j < mesh->mNumVertices; ++j) {
                aiVector3D &v = mesh->mVertices[j];

                v.x = center.x + xs * (center.x - v.x);
                v.y = center.y + ys * (center.y - v.y);
                v.z = center.z + zs * (center.z - v.z);
            }
        } else {
            for (unsigned int j = 0; j < mesh->mNumVertices; ++j) {
                aiVector3D &v = mesh->mVertices[j];
                v.x *= xs;
                v.y *= ys;
                v.z *= zs;
            }
        }

        if (mesh->mNormals) {
            for (unsigned int j = 0; j < mesh->mNumVertices; ++j) {
                aiVector3D &v = mesh->mNormals[j];
                v.x *= xs;
                v.y *= ys;
                v.z *= zs;
            }
        }

        if (mesh->mTangents) {
            for (unsigned int j = 0; j < mesh->mNumVertices; ++j) {
                aiVector3D &v = mesh->mTangents[j];
                v.x *= xs;
                v.y *= ys;
                v.z *= zs;
            }
        }

        if (mesh->mBitangents) {
            for (unsigned int j = 0; j < mesh->mNumVertices; ++j) {
                aiVector3D &v = mesh->mBitangents[j];
                v.x *= xs;
                v.y *= ys;
                v.z *= zs;
            }
        }

        const float us = mir.flag & MirrorModifierData::Flags_MIRROR_U ? -1.f : 1.f;
        const float vs = mir.flag & MirrorModifierData::Flags_MIRROR_V ? -1.f : 1.f;

        for (unsigned int n = 0; mesh->HasTextureCoords(n); ++n) {
            for (unsigned int j = 0; j < mesh->mNumVertices; ++j) {
                aiVector3D &v = mesh->mTextureCoords[n][j];
                v.x *= us;
                v.y *= vs;
            }
        }

        // Only reverse the winding order if an odd number of axes were mirrored.
        if (xs * ys * zs < 0) {
            for (unsigned int j = 0; j < mesh->mNumFaces; ++j) {
                aiFace &face = mesh->mFaces[j];
                for (unsigned int fi = 0; fi < face.mNumIndices / 2; ++fi)
                    std::swap(face.mIndices[fi], face.mIndices[face.mNumIndices - 1 - fi]);
            }
        }

        conv_data.meshes->push_back(mesh);
        rapidjson::Document sidecar;
        sidecar.CopyFrom(conv_data.meshSidecarJson[out.mMeshes[i]], sidecar.GetAllocator());
        conv_data.meshSidecarJson.push_back(std::move(sidecar));
        conv_data.meshSrcVertDna.push_back(conv_data.meshSrcVertDna[out.mMeshes[i]]);
    }
    unsigned int *nind = new unsigned int[out.mNumMeshes * 2];

    std::copy(out.mMeshes, out.mMeshes + out.mNumMeshes, nind);
    for (unsigned int i = 0; i < out.mNumMeshes; ++i) {
        nind[out.mNumMeshes + i] = static_cast<unsigned int>(mirrorBase + i);
    }

    delete[] out.mMeshes;
    out.mMeshes = nind;
    out.mNumMeshes *= 2;
    for (unsigned int i = 0; i < out.mNumMeshes; ++i) {
        const aiMesh *mesh = conv_data.meshes[out.mMeshes[i]];
        BlendRecordWeightTransfer(conv_data, out.mMeshes[i], orig_object, mir.modifier,
                mesh != nullptr && mesh->mNumBones > 0 ? "preserved" : "not_applicable");
    }

    ASSIMP_LOG_INFO("BlendModifier: Applied the `Mirror` modifier to `",
            orig_object.id.name, "`");
}

// ------------------------------------------------------------------------------------------------
bool BlenderModifier_Subdivision::IsActive(const ModifierData &modin) {
    return modin.type == ModifierData::eModifierType_Subsurf;
}

namespace {

struct BlendSubdivisionBone {
    aiString name;
    aiMatrix4x4 offset;
};

constexpr unsigned int kSubdivisionAuxColorComponents = AI_MAX_NUMBER_OF_COLOR_SETS * 4;
constexpr unsigned int kSubdivisionAuxUvComponents = AI_MAX_NUMBER_OF_TEXTURECOORDS * 3;
constexpr unsigned int kSubdivisionAuxComponents =
        kSubdivisionAuxColorComponents + kSubdivisionAuxUvComponents;

void BlendSetSubdivisionAux(aiMesh &mesh, unsigned int vertex, unsigned int component, float value) {
    if (component < kSubdivisionAuxColorComponents) {
        aiColor4D &color = mesh.mColors[component / 4][vertex];
        switch (component % 4) {
        case 0:
            color.r = value;
            break;
        case 1:
            color.g = value;
            break;
        case 2:
            color.b = value;
            break;
        default:
            color.a = value;
            break;
        }
        return;
    }

    aiVector3D &uv = mesh.mTextureCoords[(component - kSubdivisionAuxColorComponents) / 3][vertex];
    switch ((component - kSubdivisionAuxColorComponents) % 3) {
    case 0:
        uv.x = value;
        break;
    case 1:
        uv.y = value;
        break;
    default:
        uv.z = value;
        break;
    }
}

float BlendGetSubdivisionAux(const aiMesh &mesh, unsigned int vertex, unsigned int component) {
    if (component < kSubdivisionAuxColorComponents) {
        const aiColor4D &color = mesh.mColors[component / 4][vertex];
        switch (component % 4) {
        case 0:
            return color.r;
        case 1:
            return color.g;
        case 2:
            return color.b;
        default:
            return color.a;
        }
    }

    const aiVector3D &uv = mesh.mTextureCoords[(component - kSubdivisionAuxColorComponents) / 3][vertex];
    switch ((component - kSubdivisionAuxColorComponents) % 3) {
    case 0:
        return uv.x;
    case 1:
        return uv.y;
    default:
        return uv.z;
    }
}

void BlendResetSubdivisionAuxChannels(aiMesh &mesh) {
    for (unsigned int i = 0; i < AI_MAX_NUMBER_OF_COLOR_SETS; ++i) {
        delete[] mesh.mColors[i];
        mesh.mColors[i] = new aiColor4D[mesh.mNumVertices]();
    }
    for (unsigned int i = 0; i < AI_MAX_NUMBER_OF_TEXTURECOORDS; ++i) {
        delete[] mesh.mTextureCoords[i];
        mesh.mTextureCoords[i] = new aiVector3D[mesh.mNumVertices]();
        mesh.mNumUVComponents[i] = 3;
    }
}

bool BlendSubdivideSkinWeights(Subdivider &subdivider, aiMesh **meshes, size_t meshCount,
        unsigned int levels, std::vector<BlendSubdivisionBone> &bones,
        std::vector<std::vector<std::vector<aiVertexWeight>>> &weights) {
    std::unordered_map<std::string, size_t> boneIndices;
    std::vector<std::vector<size_t>> meshBoneIndices(meshCount);
    for (size_t mi = 0; mi < meshCount; ++mi) {
        const aiMesh *mesh = meshes[mi];
        if (mesh == nullptr) {
            return false;
        }
        meshBoneIndices[mi].resize(mesh->mNumBones);
        for (unsigned int bi = 0; bi < mesh->mNumBones; ++bi) {
            const aiBone *bone = mesh->mBones[bi];
            if (bone == nullptr || bone->mName.length == 0) {
                return false;
            }
            const std::string name = bone->mName.C_Str();
            auto found = boneIndices.find(name);
            if (found == boneIndices.end()) {
                const size_t idx = bones.size();
                boneIndices.emplace(name, idx);
                bones.push_back({ bone->mName, bone->mOffsetMatrix });
                found = boneIndices.find(name);
            }
            meshBoneIndices[mi][bi] = found->second;
        }
    }
    if (bones.empty()) {
        return false;
    }

    weights.resize(meshCount);
    for (size_t mi = 0; mi < meshCount; ++mi) {
        weights[mi].resize(bones.size());
    }

    for (size_t batch = 0; batch < bones.size(); batch += kSubdivisionAuxComponents) {
        const size_t batchEnd = std::min(bones.size(), batch + kSubdivisionAuxComponents);
        std::vector<aiMesh *> auxInput(meshCount, nullptr);
        std::vector<aiMesh *> auxOutput(meshCount, nullptr);
        for (size_t mi = 0; mi < meshCount; ++mi) {
            SceneCombiner::Copy(auxInput.data() + mi, meshes[mi]);
            BlendResetSubdivisionAuxChannels(*auxInput[mi]);

            for (unsigned int bi = 0; bi < auxInput[mi]->mNumBones; ++bi) {
                const size_t globalBone = meshBoneIndices[mi][bi];
                if (globalBone < batch || globalBone >= batchEnd) {
                    continue;
                }
                const aiBone *bone = meshes[mi]->mBones[bi];
                const unsigned int component = static_cast<unsigned int>(globalBone - batch);
                for (unsigned int wi = 0; wi < bone->mNumWeights; ++wi) {
                    const aiVertexWeight &weight = bone->mWeights[wi];
                    if (weight.mVertexId < auxInput[mi]->mNumVertices &&
                            std::isfinite(weight.mWeight) && weight.mWeight > 0.f) {
                        BlendSetSubdivisionAux(*auxInput[mi], weight.mVertexId, component, weight.mWeight);
                    }
                }
            }
        }

        subdivider.Subdivide(auxInput.data(), meshCount, auxOutput.data(), levels, true);
        for (size_t mi = 0; mi < meshCount; ++mi) {
            const aiMesh *subdivided = auxOutput[mi];
            if (subdivided == nullptr) {
                for (aiMesh *m : auxOutput) {
                    delete m;
                }
                return false;
            }
            for (unsigned int component = 0; component < batchEnd - batch; ++component) {
                const size_t boneIndex = batch + component;
                std::vector<aiVertexWeight> &boneWeights = weights[mi][boneIndex];
                for (unsigned int vi = 0; vi < subdivided->mNumVertices; ++vi) {
                    const float weight = BlendGetSubdivisionAux(*subdivided, vi, component);
                    if (std::isfinite(weight) && weight > 0.f) {
                        boneWeights.emplace_back(vi, weight);
                    }
                }
            }
            delete subdivided;
            auxOutput[mi] = nullptr;
        }
    }
    return true;
}

bool BlendAttachSubdivisionSkinWeights(aiMesh *mesh, const std::vector<BlendSubdivisionBone> &bones,
        const std::vector<std::vector<aiVertexWeight>> &weights) {
    if (mesh == nullptr || bones.size() != weights.size()) {
        return false;
    }
    unsigned int count = 0;
    for (const auto &boneWeights : weights) {
        if (!boneWeights.empty()) {
            ++count;
        }
    }
    if (count == 0) {
        return false;
    }

    for (unsigned int i = 0; i < mesh->mNumBones; ++i) {
        delete mesh->mBones[i];
    }
    delete[] mesh->mBones;
    mesh->mBones = nullptr;
    mesh->mNumBones = 0;

    std::unique_ptr<aiBone *[]> outBones(new aiBone *[count]());
    unsigned int outIndex = 0;
    for (size_t bi = 0; bi < bones.size(); ++bi) {
        if (weights[bi].empty()) {
            continue;
        }
        std::unique_ptr<aiBone> bone(new aiBone());
        bone->mName = bones[bi].name;
        bone->mOffsetMatrix = bones[bi].offset;
        bone->mNumWeights = static_cast<unsigned int>(weights[bi].size());
        bone->mWeights = new aiVertexWeight[bone->mNumWeights];
        std::copy(weights[bi].begin(), weights[bi].end(), bone->mWeights);
        outBones[outIndex++] = bone.release();
    }
    mesh->mBones = outBones.release();
    mesh->mNumBones = count;
    return true;
}

struct BlendArmatureInputBone {
    std::string name;
    aiMatrix4x4 offset;
    std::vector<aiVertexWeight> weights;
};

struct BlendArmatureInput {
    std::vector<aiVector3D> positions;
    std::vector<BlendArmatureInputBone> bones;
    std::vector<uint32_t> loopStart;
    std::vector<uint32_t> loopTotal;
    std::vector<uint32_t> loopVertex;
    unsigned int materialIndex = 0;
    BlendMeshSubdivAttrs subdiv;
    std::vector<uint8_t> faceSmooth;
    std::vector<float> loopEdgeCrease;
    std::vector<float> vertexCrease;
    bool hasFaceSmooth = false;
    bool hasLoopEdgeCrease = false;
    bool hasVertexCrease = false;
};

/** Polygon smooth flag, edge and vertex creases of @p base, read from the source DNA mesh (not derived). */
void BlendResolveBaseSubdivAttrs(const ConversionData &conv, const aiMesh *base, BlendArmatureInput &input) {
    const auto it = conv.meshPolySources.find(base);
    if (it == conv.meshPolySources.end() || it->second.mesh == nullptr ||
            it->second.polys.size() != base->mNumFaces) {
        return;
    }
    const Mesh &mesh = *it->second.mesh;
    BlendMeshSubdivAttrs attrs;
    if (!ReadMeshSubdivAttrs(mesh, conv.db, attrs)) {
        return;
    }
    const std::vector<int32_t> &polys = it->second.polys;
    auto polyOk = [&](int32_t p) { return p >= 0 && static_cast<size_t>(p) < mesh.mpoly.size(); };
    if (attrs.faceSmoothKnown) {
        input.hasFaceSmooth = true;
        for (int32_t p : polys) {
            input.faceSmooth.push_back(static_cast<size_t>(p) < attrs.faceSmooth.size() ? attrs.faceSmooth[static_cast<size_t>(p)] : 0);
        }
    }
    const bool edgeCreases = attrs.edgeCreaseKnown && attrs.cornerEdgeKnown;
    if (!edgeCreases && !attrs.vertCreaseKnown) {
        return;
    }
    for (int32_t p : polys) {
        if (!polyOk(p)) {
            continue;
        }
        const MPoly &mp = mesh.mpoly[static_cast<size_t>(p)];
        for (int j = 0; j < mp.totloop; ++j) {
            const size_t loop = static_cast<size_t>(mp.loopstart + j);
            if (edgeCreases) {
                const int e = loop < attrs.cornerEdge.size() ? attrs.cornerEdge[loop] : -1;
                input.loopEdgeCrease.push_back(e >= 0 && static_cast<size_t>(e) < attrs.edgeCrease.size() ? attrs.edgeCrease[static_cast<size_t>(e)] : 0.f);
            }
            if (attrs.vertCreaseKnown) {
                const int v = loop < mesh.mloop.size() ? mesh.mloop[loop].v : -1;
                input.vertexCrease.push_back(v >= 0 && static_cast<size_t>(v) < attrs.vertCrease.size() ? attrs.vertCrease[static_cast<size_t>(v)] : 0.f);
            }
        }
    }
    input.hasLoopEdgeCrease = edgeCreases;
    input.hasVertexCrease = attrs.vertCreaseKnown;
}

/** Index of @p modifier in @p object's stack, or -1. */
int BlendModifierStackIndex(const Object &object, const ModifierData &modifier) {
    int index = 0;
    for (const SharedModifierData *cur = static_cast<const SharedModifierData *>(object.modifiers.first.get());
            cur != nullptr; cur = static_cast<const SharedModifierData *>(cur->modifier.next.get()), ++index) {
        if (&cur->modifier == &modifier) {
            return index;
        }
    }
    return -1;
}

rapidjson::Value *BlendMeshSkinningBinding(ConversionData &conv, unsigned int meshIndex, rapidjson::Document **doc) {
    if (meshIndex >= conv.meshSidecarJson.size()) {
        return nullptr;
    }
    rapidjson::Document &d = conv.meshSidecarJson[meshIndex];
    if (!d.IsObject() || !d.HasMember("BLEND_skinningBinding") || !d["BLEND_skinningBinding"].IsObject()) {
        return nullptr;
    }
    *doc = &d;
    return &d["BLEND_skinningBinding"];
}

template <typename T>
void BlendPushExtraBuffer(ConversionData &conv, const aiMesh *mesh, const char *name,
        unsigned int components, unsigned int componentType, const std::vector<T> &data) {
    ConversionData::MeshExtraBuffer buf;
    buf.name = name;
    buf.numComponents = components;
    buf.componentType = componentType;
    buf.numElements = static_cast<unsigned int>(data.size() / components);
    buf.bytes.resize(data.size() * sizeof(T));
    if (!data.empty()) {
        std::memcpy(buf.bytes.data(), data.data(), buf.bytes.size());
    }
    conv.meshExtraBuffers[mesh].push_back(std::move(buf));
}

} // namespace

// ------------------------------------------------------------------------------------------------
void BlenderModifier_Subdivision::DoIt(aiNode &out, ConversionData &conv_data, const ElemBase &orig_modifier,
        const Scene & /*in*/,
        const Object &orig_object) {
    // hijacking the ABI, see the big note in BlenderModifierShowcase::ApplyModifiers()
    const SubsurfModifierData &mir = static_cast<const SubsurfModifierData &>(orig_modifier);
    ai_assert(mir.modifier.type == ModifierData::eModifierType_Subsurf);

    Subdivider::Algorithm algo;
    switch (mir.subdivType) {
    case SubsurfModifierData::TYPE_CatmullClarke:
        algo = Subdivider::CATMULL_CLARKE;
        break;

    case SubsurfModifierData::TYPE_Simple:
        // Not implemented by Assimp: leave the mesh as authored instead of substituting Catmull-Clarke.
        ASSIMP_LOG_WARN("BlendModifier: The `SIMPLE` subdivision algorithm is not implemented, mesh left unsubdivided");
        for (unsigned int i = 0; i < out.mNumMeshes; ++i) {
            BlendRecordWeightTransfer(conv_data, out.mMeshes[i], orig_object, mir.modifier, "not_evaluated");
        }
        return;

    default:
        ASSIMP_LOG_WARN("BlendModifier: Unrecognized subdivision algorithm: ", mir.subdivType);
        for (unsigned int i = 0; i < out.mNumMeshes; ++i) {
            BlendRecordWeightTransfer(conv_data, out.mMeshes[i], orig_object, mir.modifier, "not_evaluated");
        }
        return;
    };

    std::unique_ptr<Subdivider> subd(Subdivider::Create(algo));
    ai_assert(subd);
    if (out.mNumMeshes == 0 || out.mMeshes == nullptr) {
        return;
    }
    std::vector<aiMesh *> meshes;
    std::vector<bool> hadBones;
    meshes.reserve(out.mNumMeshes);
    for (unsigned int i = 0; i < out.mNumMeshes; ++i) {
        if (out.mMeshes[i] >= conv_data.meshes->size() || conv_data.meshes[out.mMeshes[i]] == nullptr) {
            ASSIMP_LOG_ERROR("Invalid mesh index in subdivision modifier.");
            return;
        }
        meshes.push_back(conv_data.meshes[out.mMeshes[i]]);
        hadBones.push_back(conv_data.meshes[out.mMeshes[i]]->mNumBones > 0);
    }
    std::unique_ptr<aiMesh *[]> tempmeshes(new aiMesh *[out.mNumMeshes]());

    const unsigned int levels = std::max(mir.renderLevels, mir.levels);
    const bool hasSkinning = std::any_of(meshes.begin(), meshes.end(),
            [](const aiMesh *mesh) { return mesh != nullptr && mesh->mNumBones > 0; });
    std::vector<BlendSubdivisionBone> skinBones;
    std::vector<std::vector<std::vector<aiVertexWeight>>> skinWeights;
    const bool transferredSkinning = hasSkinning && levels > 0 &&
                                     BlendSubdivideSkinWeights(*subd, meshes.data(), out.mNumMeshes, levels, skinBones, skinWeights);

    // A1: base geometry and influences as they enter the Armature modifier.
    const int stackIndex = BlendModifierStackIndex(orig_object, mir.modifier);
    std::vector<std::vector<aiVector3D>> basePositions(out.mNumMeshes);
    std::vector<BlendArmatureInput> armatureInputs(out.mNumMeshes);
    std::vector<bool> postArmature(out.mNumMeshes, false);
    for (unsigned int i = 0; i < out.mNumMeshes; ++i) {
        const aiMesh *base = meshes[i];
        basePositions[i].assign(base->mVertices, base->mVertices + base->mNumVertices);
        rapidjson::Document *bdoc = nullptr;
        rapidjson::Value *binding = BlendMeshSkinningBinding(conv_data, out.mMeshes[i], &bdoc);
        if (binding == nullptr || !hadBones[i] || !binding->HasMember("modifierIndex") ||
                !(*binding)["modifierIndex"].IsInt() || (*binding)["modifierIndex"].GetInt() >= stackIndex) {
            continue;
        }
        postArmature[i] = true;
        armatureInputs[i].positions = basePositions[i];
        armatureInputs[i].materialIndex = base->mMaterialIndex;
        BlendResolveBaseSubdivAttrs(conv_data, base, armatureInputs[i]);
        for (unsigned int f = 0; f < base->mNumFaces; ++f) {
            const aiFace &face = base->mFaces[f];
            armatureInputs[i].loopStart.push_back(static_cast<uint32_t>(armatureInputs[i].loopVertex.size()));
            armatureInputs[i].loopTotal.push_back(face.mNumIndices);
            armatureInputs[i].loopVertex.insert(armatureInputs[i].loopVertex.end(), face.mIndices, face.mIndices + face.mNumIndices);
        }
        for (unsigned int b = 0; b < base->mNumBones; ++b) {
            const aiBone *bone = base->mBones[b];
            armatureInputs[i].bones.push_back({ bone->mName.C_Str(), bone->mOffsetMatrix,
                    std::vector<aiVertexWeight>(bone->mWeights, bone->mWeights + bone->mNumWeights) });
        }
    }
    subd->Subdivide(meshes.data(), out.mNumMeshes, tempmeshes.get(), levels, true);
    std::vector<bool> weightsPreserved(out.mNumMeshes, levels == 0);
    if (hasSkinning && transferredSkinning) {
        for (unsigned int i = 0; i < out.mNumMeshes; ++i) {
            if (tempmeshes[i] == nullptr ||
                    tempmeshes[i]->mNumVertices == 0) {
                conv_data.skippedCategories.push_back(
                        std::string("BLEND_skinning_subdivision_unresolved:") + orig_object.id.name + ":" +
                        std::to_string(i));
                continue;
            }
            weightsPreserved[i] = BlendAttachSubdivisionSkinWeights(tempmeshes[i], skinBones, skinWeights[i]);
            if (!weightsPreserved[i] && hadBones[i]) {
                conv_data.skippedCategories.push_back(
                        std::string("BLEND_skinning_subdivision_unresolved:") + orig_object.id.name + ":" +
                        std::to_string(i));
            }
        }
    } else if (hasSkinning && levels > 0) {
        conv_data.skippedCategories.push_back(
                std::string("BLEND_skinning_subdivision_unresolved:") + orig_object.id.name);
    }
    for (unsigned int i = 0; i < out.mNumMeshes; ++i) {
        if (!postArmature[i] || tempmeshes[i] == nullptr) {
            continue;
        }
        rapidjson::Document *bdoc = nullptr;
        rapidjson::Value *binding = BlendMeshSkinningBinding(conv_data, out.mMeshes[i], &bdoc);
        if (binding == nullptr) {
            continue;
        }
        auto &al = bdoc->GetAllocator();
        const aiMesh *finalMesh = tempmeshes[i];
        const BlendArmatureInput &input = armatureInputs[i];
        const int armatureIndex = (*binding)["modifierIndex"].GetInt();

        // A1: pre-Armature base geometry in mesh-local space, influences indexed by base vertex.
        std::vector<float> posData;
        posData.reserve(input.positions.size() * 3);
        for (const aiVector3D &p : input.positions) {
            posData.push_back(p.x);
            posData.push_back(p.y);
            posData.push_back(p.z);
        }
        std::vector<uint32_t> weightVertex;
        std::vector<float> weightValue;
        rapidjson::Value boneArray(rapidjson::kArrayType);
        for (const BlendArmatureInputBone &bone : input.bones) {
            rapidjson::Value b(rapidjson::kObjectType);
            b.AddMember("name", rapidjson::Value(bone.name.c_str(), al), al);
            rapidjson::Value inv(rapidjson::kArrayType);
            const ai_real *m = &bone.offset.a1;
            for (int k = 0; k < 16; ++k) {
                inv.PushBack(static_cast<double>(m[k]), al);
            }
            b.AddMember("inverseBind", inv, al);
            b.AddMember("weightOffset", static_cast<unsigned>(weightVertex.size()), al);
            b.AddMember("weightCount", static_cast<unsigned>(bone.weights.size()), al);
            for (const aiVertexWeight &w : bone.weights) {
                weightVertex.push_back(w.mVertexId);
                weightValue.push_back(static_cast<float>(w.mWeight));
            }
            boneArray.PushBack(b, al);
        }
        rapidjson::Value preceding(rapidjson::kArrayType);
        for (int k = 0; k < armatureIndex; ++k) {
            preceding.PushBack(k, al);
        }
        rapidjson::Value armIn(rapidjson::kObjectType);
        armIn.AddMember("status", "complete", al);
        armIn.AddMember("kind", "pre_subdivision_base", al);
        armIn.AddMember("space", "mesh_local", al);
        armIn.AddMember("baseVertexCount", static_cast<unsigned>(input.positions.size()), al);
        armIn.AddMember("armatureModifierIndex", armatureIndex, al);
        armIn.AddMember("precedingModifiers", preceding, al);
        armIn.AddMember("positionsBuffer", "basePositions", al);
        armIn.AddMember("weightVertexBuffer", "baseBoneVertexIds", al);
        armIn.AddMember("weightValueBuffer", "baseBoneWeightValues", al);
        armIn.AddMember("baseFaceCount", static_cast<unsigned>(input.loopStart.size()), al);
        armIn.AddMember("baseLoopCount", static_cast<unsigned>(input.loopVertex.size()), al);
        armIn.AddMember("baseLoopStartBuffer", "baseLoopStart", al);
        armIn.AddMember("baseLoopTotalBuffer", "baseLoopTotal", al);
        armIn.AddMember("baseLoopVertexBuffer", "baseLoopVertex", al);
        armIn.AddMember("baseMaterialIndex", input.materialIndex, al);
        rapidjson::Value topoUnread(rapidjson::kArrayType);
        const std::pair<const char *, bool> topoFields[] = {
            { "polygonSmoothFlag", input.hasFaceSmooth },
            { "edgeCrease", input.hasLoopEdgeCrease },
            { "vertexCrease", input.hasVertexCrease },
        };
        for (const auto &field : topoFields) {
            if (field.second) {
                continue;
            }
            rapidjson::Value u(rapidjson::kObjectType);
            u.AddMember("field", rapidjson::Value(field.first, al), al);
            u.AddMember("reason", "not_authored_or_unreadable_in_file", al);
            topoUnread.PushBack(u, al);
        }
        armIn.AddMember("topologyUnread", topoUnread, al);
        if (input.hasFaceSmooth) {
            armIn.AddMember("baseFaceSmoothBuffer", "baseFaceSmooth", al);
        }
        if (input.hasLoopEdgeCrease) {
            armIn.AddMember("baseLoopEdgeCreaseBuffer", "baseLoopEdgeCrease", al);
        }
        if (input.hasVertexCrease) {
            armIn.AddMember("baseLoopVertexCreaseBuffer", "baseLoopVertexCrease", al);
        }
        armIn.AddMember("bones", boneArray, al);
        if (binding->HasMember("armatureInput")) {
            binding->RemoveMember("armatureInput");
        }
        binding->AddMember("armatureInput", armIn, al);
        BlendPushExtraBuffer(conv_data, finalMesh, "basePositions", 3,
                static_cast<unsigned>(aiSidecarComponentType_Float), posData);
        BlendPushExtraBuffer(conv_data, finalMesh, "baseBoneVertexIds", 1,
                static_cast<unsigned>(aiSidecarComponentType_UnsignedInt), weightVertex);
        BlendPushExtraBuffer(conv_data, finalMesh, "baseBoneWeightValues", 1,
                static_cast<unsigned>(aiSidecarComponentType_Float), weightValue);
        BlendPushExtraBuffer(conv_data, finalMesh, "baseLoopStart", 1,
                static_cast<unsigned>(aiSidecarComponentType_UnsignedInt), input.loopStart);
        BlendPushExtraBuffer(conv_data, finalMesh, "baseLoopTotal", 1,
                static_cast<unsigned>(aiSidecarComponentType_UnsignedInt), input.loopTotal);
        BlendPushExtraBuffer(conv_data, finalMesh, "baseLoopVertex", 1,
                static_cast<unsigned>(aiSidecarComponentType_UnsignedInt), input.loopVertex);
        if (input.hasFaceSmooth) {
            std::vector<uint32_t> smooth(input.faceSmooth.begin(), input.faceSmooth.end());
            BlendPushExtraBuffer(conv_data, finalMesh, "baseFaceSmooth", 1,
                    static_cast<unsigned>(aiSidecarComponentType_UnsignedInt), smooth);
        }
        if (input.hasLoopEdgeCrease) {
            BlendPushExtraBuffer(conv_data, finalMesh, "baseLoopEdgeCrease", 1,
                    static_cast<unsigned>(aiSidecarComponentType_Float), input.loopEdgeCrease);
        }
        if (input.hasVertexCrease) {
            BlendPushExtraBuffer(conv_data, finalMesh, "baseLoopVertexCrease", 1,
                    static_cast<unsigned>(aiSidecarComponentType_Float), input.vertexCrease);
        }

        // Subdivision settings as authored (DNA); the emitted mesh is Assimp's own subdivision.
        rapidjson::Value sub(rapidjson::kObjectType);
        sub.AddMember("modifierIndex", stackIndex, al);
        sub.AddMember("modifierName", rapidjson::Value(mir.modifier.name, al), al);
        sub.AddMember("subdivType", static_cast<int>(mir.subdivType), al);
        sub.AddMember("levels", static_cast<int>(mir.levels), al);
        sub.AddMember("renderLevels", static_cast<int>(mir.renderLevels), al);
        sub.AddMember("levelsUsedByAssimp", static_cast<unsigned>(levels), al);
        sub.AddMember("finalVertexCount", finalMesh->mNumVertices, al);
        sub.AddMember("flags", static_cast<int>(mir.flags), al);
        sub.AddMember("useCreases", (mir.flags & SubsurfModifierData::FLAGS_UseCrease) != 0, al);
        sub.AddMember("useCustomNormals", (mir.flags & SubsurfModifierData::FLAGS_UseCustomNormals) != 0, al);
        if (mir.uv_smooth >= 0) {
            sub.AddMember("uvSmooth", static_cast<int>(mir.uv_smooth), al);
        }
        if (mir.quality >= 0) {
            sub.AddMember("quality", static_cast<int>(mir.quality), al);
        }
        if (mir.boundary_smooth >= 0) {
            sub.AddMember("boundarySmooth", static_cast<int>(mir.boundary_smooth), al);
        }
        if (mir.present.count("adaptive_space") != 0) {
            sub.AddMember("adaptiveSpace", static_cast<int>(mir.adaptive_space), al);
        }
        if (mir.present.count("adaptive_pixel_size") != 0) {
            sub.AddMember("adaptivePixelSize", static_cast<double>(mir.adaptive_pixel_size), al);
        }
        if (mir.present.count("adaptive_object_edge_length") != 0) {
            sub.AddMember("adaptiveObjectEdgeLength", static_cast<double>(mir.adaptive_object_edge_length), al);
        }
        // The emitted vertices come from Assimp's own Catmull-Clark Subdivider, not Blender's CCG/OpenSubdiv.
        sub.AddMember("vertexOrderSource", "assimp_subdivider", al);
        sub.AddMember("vertexOrderMatchesBlender", false, al);
        sub.AddMember("vertexCountChangedByImporterPostProcess", false, al);
        if (!binding->HasMember("postArmature")) {
            binding->AddMember("postArmature", rapidjson::Value(rapidjson::kObjectType), al);
        }
        rapidjson::Value &pa = (*binding)["postArmature"];
        if (pa.HasMember("subdivision")) {
            pa.RemoveMember("subdivision");
        }
        pa.AddMember("subdivision", sub, al);
    }
    for (unsigned int i = 0; i < out.mNumMeshes; ++i) {
        conv_data.meshes[out.mMeshes[i]] = tempmeshes[i];
        const char *status = !hadBones[i] && !weightsPreserved[i] ? "not_applicable" :
                             weightsPreserved[i]                  ? "preserved" :
                                                                    "unresolved";
        BlendRecordWeightTransfer(conv_data, out.mMeshes[i], orig_object, mir.modifier, status);
    }

    ASSIMP_LOG_INFO("BlendModifier: Applied the `Subdivision` modifier to `",
            orig_object.id.name, "`");
}

#endif // ASSIMP_BUILD_NO_BLEND_IMPORTER

// ------------------------------------------------------------------------------------------------
bool BlenderModifier_ParticleSystem::IsActive(const ModifierData &modin) {
    return modin.type == ModifierData::eModifierType_ParticleSystem;
}

// ------------------------------------------------------------------------------------------------
void BlenderModifier_ParticleSystem::DoIt(aiNode & /*out*/, ConversionData & /*conv_data*/,
        const ElemBase &orig_modifier, const Scene & /*in*/, const Object & /*orig_object*/) {
    ASSIMP_LOG_DEBUG("BlendModifier: ParticleSystem `", static_cast<const SharedModifierData &>(orig_modifier).modifier.name,
            "` is emitted via the particle sidecar, no node change");
}
