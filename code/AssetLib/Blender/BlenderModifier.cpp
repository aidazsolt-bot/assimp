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
    // Presence only: the mesh stays as authored, the Host evaluates Mirror from the emitted
    // modifier data (full DNA payload in the scene dump) and the authored per-mesh buffers.
    const MirrorModifierData &mir = static_cast<const MirrorModifierData &>(orig_modifier);
    ai_assert(mir.modifier.type == ModifierData::eModifierType_Mirror);
    for (unsigned int i = 0; i < out.mNumMeshes; ++i) {
        BlendRecordWeightTransfer(conv_data, out.mMeshes[i], orig_object, mir.modifier, "not_evaluated");
    }
    ASSIMP_LOG_DEBUG("BlendModifier: `Mirror` on `", orig_object.id.name, "` emitted as presence, mesh not evaluated");
}

// ------------------------------------------------------------------------------------------------
bool BlenderModifier_Subdivision::IsActive(const ModifierData &modin) {
    return modin.type == ModifierData::eModifierType_Subsurf;
}


// ------------------------------------------------------------------------------------------------
void BlenderModifier_Subdivision::DoIt(aiNode &out, ConversionData &conv_data, const ElemBase &orig_modifier,
        const Scene & /*in*/,
        const Object &orig_object) {
    // Presence only: the mesh stays as authored (base topology), the Host evaluates Subsurf from the
    // emitted modifier data (full DNA payload in the scene dump) and the authored per-mesh buffers.
    const SubsurfModifierData &mir = static_cast<const SubsurfModifierData &>(orig_modifier);
    ai_assert(mir.modifier.type == ModifierData::eModifierType_Subsurf);
    for (unsigned int i = 0; i < out.mNumMeshes; ++i) {
        BlendRecordWeightTransfer(conv_data, out.mMeshes[i], orig_object, mir.modifier, "not_evaluated");
    }
    ASSIMP_LOG_DEBUG("BlendModifier: `Subsurf` on `", orig_object.id.name, "` emitted as presence, mesh not evaluated");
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
