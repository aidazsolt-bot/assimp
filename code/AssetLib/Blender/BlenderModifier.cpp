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
    const ElemBase *cur = nullptr;
    BlendPtrVisit mods;
    for (std::shared_ptr<ElemBase> node = object.modifiers.first;
            node && mods.enter(node.get());
            node = BlendDnaListNext(*node), ++index) {
        const ModifierData *header = BlendModifierHeader(*node);
        if (header == &modifier) {
            cur = node.get();
            break;
        }
    }
    rapidjson::Value entry(rapidjson::kObjectType);
    if (cur != nullptr) {
        entry.AddMember("modifierIndex", index, allocator);
    }
    entry.AddMember("modifierName", rapidjson::Value(modifier.name, allocator), allocator);
    entry.AddMember("modifierType", modifier.type, allocator);
    entry.AddMember("status", rapidjson::Value(status, allocator), allocator);
    const bool hostDeferred = std::strcmp(status, "deferred_host") == 0 ||
                              std::strcmp(status, "not_evaluated") == 0;
    const bool unresolved = std::strcmp(status, "unresolved") == 0;
    const int armIdx = (binding.HasMember("modifierIndex") && binding["modifierIndex"].IsInt()) ?
                               binding["modifierIndex"].GetInt() :
                               -1;
    if (cur != nullptr && armIdx >= 0) {
        rapidjson::Value role(rapidjson::kObjectType);
        role.AddMember("modifierIndex", index, allocator);
        role.AddMember("modifierName", rapidjson::Value(modifier.name, allocator), allocator);
        role.AddMember("modifierType", modifier.type, allocator);
        role.AddMember("evaluatedByAssimp", false, allocator);
        if (hostDeferred) {
            role.AddMember("status", rapidjson::Value("deferred_host", allocator), allocator);
            role.AddMember("reason",
                    rapidjson::Value("Assimp does not evaluate this modifier; Host applies it in stack order", allocator),
                    allocator);
        } else if (unresolved) {
            role.AddMember("status", rapidjson::Value("unresolved", allocator), allocator);
            role.AddMember("reason",
                    rapidjson::Value("skin weights could not be carried through this modifier", allocator), allocator);
        } else {
            role.AddMember("status", rapidjson::Value(status, allocator), allocator);
        }
        if (BlendElemConvertedHullIs(*cur, "SubsurfModifierData")) {
            const auto *ss = static_cast<const SubsurfModifierData *>(cur);
            rapidjson::Value subdiv(rapidjson::kObjectType);
            if (ss->present.count("subdivType") != 0) {
                subdiv.AddMember("subdivType", ss->subdivType, allocator);
            }
            if (ss->present.count("levels") != 0) {
                subdiv.AddMember("levels", ss->levels, allocator);
            }
            if (ss->present.count("renderLevels") != 0) {
                subdiv.AddMember("renderLevels", ss->renderLevels, allocator);
            }
            if (ss->present.count("flags") != 0) {
                subdiv.AddMember("flags", ss->flags, allocator);
                subdiv.AddMember("useCreases", (ss->flags & SubsurfModifierData::FLAGS_UseCrease) != 0, allocator);
                subdiv.AddMember("useCustomNormals",
                        (ss->flags & SubsurfModifierData::FLAGS_UseCustomNormals) != 0, allocator);
            }
            if (ss->present.count("uv_smooth") != 0) {
                subdiv.AddMember("uvSmooth", ss->uv_smooth, allocator);
            }
            if (ss->present.count("quality") != 0) {
                subdiv.AddMember("quality", ss->quality, allocator);
            }
            if (ss->present.count("boundary_smooth") != 0) {
                subdiv.AddMember("boundarySmooth", ss->boundary_smooth, allocator);
            }
            subdiv.AddMember("evaluatedByAssimp", false, allocator);
            role.AddMember("subdivision", subdiv, allocator);
        }
        if (BlendElemConvertedHullIs(*cur, "MirrorModifierData")) {
            const auto *mir = static_cast<const MirrorModifierData *>(cur);
            rapidjson::Value mirror(rapidjson::kObjectType);
            if (mir->present.count("axis") != 0) {
                mirror.AddMember("axis", mir->axis, allocator);
            }
            if (mir->present.count("flag") != 0) {
                mirror.AddMember("flag", mir->flag, allocator);
                mirror.AddMember("clipping", (mir->flag & MirrorModifierData::Flags_CLIPPING) != 0, allocator);
                mirror.AddMember("mirrorU", (mir->flag & MirrorModifierData::Flags_MIRROR_U) != 0, allocator);
                mirror.AddMember("mirrorV", (mir->flag & MirrorModifierData::Flags_MIRROR_V) != 0, allocator);
                mirror.AddMember("axisX", (mir->flag & MirrorModifierData::Flags_AXIS_X) != 0, allocator);
                mirror.AddMember("axisY", (mir->flag & MirrorModifierData::Flags_AXIS_Y) != 0, allocator);
                mirror.AddMember("axisZ", (mir->flag & MirrorModifierData::Flags_AXIS_Z) != 0, allocator);
                mirror.AddMember("vgroup", (mir->flag & MirrorModifierData::Flags_VGROUP) != 0, allocator);
            }
            if (mir->present.count("tolerance") != 0) {
                mirror.AddMember("tolerance", mir->tolerance, allocator);
            }
            if (mir->present.count("bisect_threshold") != 0) {
                mirror.AddMember("bisectThreshold", mir->bisect_threshold, allocator);
            }
            if (mir->present.count("use_correct_order_on_merge") != 0) {
                mirror.AddMember("useCorrectOrderOnMerge", mir->use_correct_order_on_merge, allocator);
            }
            if (mir->present.count("uv_offset") != 0) {
                rapidjson::Value uvo(rapidjson::kArrayType);
                uvo.PushBack(mir->uv_offset[0], allocator);
                uvo.PushBack(mir->uv_offset[1], allocator);
                mirror.AddMember("uvOffset", uvo, allocator);
            }
            if (mir->present.count("uv_offset_copy") != 0) {
                rapidjson::Value uvc(rapidjson::kArrayType);
                uvc.PushBack(mir->uv_offset_copy[0], allocator);
                uvc.PushBack(mir->uv_offset_copy[1], allocator);
                mirror.AddMember("uvOffsetCopy", uvc, allocator);
            }
            if (mir->present.count("mirror_ob") != 0) {
                if (mir->mirror_ob != nullptr) {
                    const char *nm = mir->mirror_ob->id.name[0] ? mir->mirror_ob->id.name + 2 : "";
                    if (nm[0] != '\0') {
                        mirror.AddMember("mirrorOb", rapidjson::Value(nm, allocator), allocator);
                    }
                }
            }
            mirror.AddMember("evaluatedByAssimp", false, allocator);
            role.AddMember("mirror", mirror, allocator);
        }
        const char *bagName = index < armIdx ? "preArmature" : (index > armIdx ? "postArmature" : nullptr);
        if (bagName != nullptr) {
            if (!binding.HasMember(bagName)) {
                binding.AddMember(rapidjson::Value(bagName, allocator),
                        rapidjson::Value(rapidjson::kObjectType), allocator);
            }
            rapidjson::Value &bag = binding[bagName];
            if (!bag.HasMember("modifiers")) {
                bag.AddMember("modifiers", rapidjson::Value(rapidjson::kArrayType), allocator);
            }
            if (index > armIdx && BlendElemConvertedHullIs(*cur, "SubsurfModifierData") &&
                    !bag.HasMember("subdivision") && role.HasMember("subdivision")) {
                rapidjson::Value subdivCopy(role["subdivision"], allocator);
                bag.AddMember("subdivision", subdivCopy, allocator);
            }
            if (index < armIdx && BlendElemConvertedHullIs(*cur, "MirrorModifierData") &&
                    !bag.HasMember("mirror") && role.HasMember("mirror")) {
                rapidjson::Value mirrorCopy(role["mirror"], allocator);
                bag.AddMember("mirror", mirrorCopy, allocator);
            }
            bag["modifiers"].PushBack(role, allocator);
        }
    }
    binding["weightTransfers"].PushBack(entry, allocator);
    if (binding.HasMember("finalWeightsStatus") && binding["finalWeightsStatus"].IsString()) {
        rapidjson::Value &finalStatus = binding["finalWeightsStatus"];
        const char *previous = finalStatus.GetString();
        if (std::strcmp(previous, "not_emitted") != 0) {
            if (unresolved) {
                finalStatus.SetString("unresolved", allocator);
            } else if (std::strcmp(status, "preserved") == 0 &&
                       (std::strcmp(previous, "source_weights") == 0 || std::strcmp(previous, "preserved") == 0)) {
                finalStatus.SetString("preserved", allocator);
            }
            // deferred_host / not_evaluated must not clobber source_weights: Host applies those mods.
        }
    }
}

} // namespace

// ------------------------------------------------------------------------------------------------
void BlenderModifierShowcase::ApplyModifiers(aiNode &out, ConversionData &conv_data, const Scene &in, const Object &orig_object) {
    size_t cnt = 0u, ful = 0u;

    // Walk by converted hull. Plain ModifierData stores `next` on the object;
    // XXXModifierData wrappers store it on the nested ModifierData header.
    BlendPtrVisit mods;
    for (std::shared_ptr<ElemBase> node = orig_object.modifiers.first;
            node && mods.enter(node.get());
            node = BlendDnaListNext(*node), ++ful) {
        const ModifierData *header = BlendModifierHeader(*node);
        if (header == nullptr) {
            ASSIMP_LOG_WARN("BlendModifier: list node is not a ModifierData hull");
            continue;
        }
        ai_assert(node->dna_type);

        const Structure *s = conv_data.db.dna.Get(node->dna_type);
        if (!s) {
            ASSIMP_LOG_WARN("BlendModifier: could not resolve DNA name: ", node->dna_type);
            continue;
        }

        const char *hull = node->converted_hull != nullptr ? node->converted_hull : node->dna_type;
        if (hull == nullptr || std::strcmp(hull, "ModifierData") != 0) {
            // this is a common trait of all XXXModifierData structures in BlenderDNA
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
        }

        const ModifierData &dat = *header;
        const ElemBase *cur = node.get();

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
                    BlendRecordWeightTransfer(conv_data, out.mMeshes[i], orig_object, dat, "deferred_host");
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
        BlendRecordWeightTransfer(conv_data, out.mMeshes[i], orig_object, mir.modifier, "deferred_host");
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
        BlendRecordWeightTransfer(conv_data, out.mMeshes[i], orig_object, mir.modifier, "deferred_host");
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
    const ModifierData *header = BlendModifierHeader(orig_modifier);
    ASSIMP_LOG_DEBUG("BlendModifier: ParticleSystem `", header != nullptr ? header->name : "?",
            "` is emitted via the particle sidecar, no node change");
}
