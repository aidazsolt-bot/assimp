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
#include <assimp/SceneCombiner.h>
#include <assimp/Subdivision.h>
#include <assimp/scene.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <functional>
#include <memory>
#include <string>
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
    }
    unsigned int *nind = new unsigned int[out.mNumMeshes * 2];

    std::copy(out.mMeshes, out.mMeshes + out.mNumMeshes, nind);
    std::transform(out.mMeshes, out.mMeshes + out.mNumMeshes, nind + out.mNumMeshes,
            [&out](unsigned int n) { return out.mNumMeshes + n; });

    delete[] out.mMeshes;
    out.mMeshes = nind;
    out.mNumMeshes *= 2;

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
        ASSIMP_LOG_WARN("BlendModifier: The `SIMPLE` subdivision algorithm is not currently implemented, using Catmull-Clarke");
        algo = Subdivider::CATMULL_CLARKE;
        break;

    default:
        ASSIMP_LOG_WARN("BlendModifier: Unrecognized subdivision algorithm: ", mir.subdivType);
        return;
    };

    std::unique_ptr<Subdivider> subd(Subdivider::Create(algo));
    ai_assert(subd);
    if (conv_data.meshes->empty()) {
        return;
    }
    const size_t meshIndex = conv_data.meshes->size() - out.mNumMeshes;
    if (meshIndex >= conv_data.meshes->size()) {
        ASSIMP_LOG_ERROR("Invalid index detected.");
        return;
    }
    aiMesh **const meshes = &conv_data.meshes[conv_data.meshes->size() - out.mNumMeshes];
    std::unique_ptr<aiMesh *[]> tempmeshes(new aiMesh *[out.mNumMeshes]());

    const unsigned int levels = std::max(mir.renderLevels, mir.levels);
    const bool hasSkinning = std::any_of(meshes, meshes + out.mNumMeshes,
            [](const aiMesh *mesh) { return mesh != nullptr && mesh->mNumBones > 0; });
    std::vector<BlendSubdivisionBone> skinBones;
    std::vector<std::vector<std::vector<aiVertexWeight>>> skinWeights;
    const bool transferredSkinning = hasSkinning && levels > 0 &&
                                     BlendSubdivideSkinWeights(*subd, meshes, out.mNumMeshes, levels, skinBones, skinWeights);

    subd->Subdivide(meshes, out.mNumMeshes, tempmeshes.get(), levels, true);
    if (hasSkinning && transferredSkinning) {
        for (unsigned int i = 0; i < out.mNumMeshes; ++i) {
            if (tempmeshes[i] == nullptr ||
                    tempmeshes[i]->mNumVertices == 0) {
                conv_data.skippedCategories.push_back(
                        std::string("BLEND_skinning_subdivision_unresolved:") + orig_object.id.name + ":" +
                        std::to_string(i));
                continue;
            }
            if (!BlendAttachSubdivisionSkinWeights(tempmeshes[i], skinBones, skinWeights[i])) {
                conv_data.skippedCategories.push_back(
                        std::string("BLEND_skinning_subdivision_unresolved:") + orig_object.id.name + ":" +
                        std::to_string(i));
            }
        }
    } else if (hasSkinning && levels > 0) {
        conv_data.skippedCategories.push_back(
                std::string("BLEND_skinning_subdivision_unresolved:") + orig_object.id.name);
    }
    std::copy(tempmeshes.get(), tempmeshes.get() + out.mNumMeshes, meshes);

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
