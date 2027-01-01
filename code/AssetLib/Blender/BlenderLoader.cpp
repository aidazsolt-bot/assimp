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

/** @file  BlenderLoader.cpp
 *  @brief Implementation of the Blender3D importer class.
 */

// #define ASSIMP_BUILD_NO_COMPRESSED_BLEND
//  Uncomment this to disable support for (gzip/zstd)compressed .BLEND files

#ifndef ASSIMP_BUILD_NO_BLEND_IMPORTER

#include "BlendShaderNodeSidecar.h"
#include "BlenderAnimEmit.h"
#include "BlenderBMesh.h"
#include "BlenderCustomData.h"
#include "BlenderDnaDump.h"
#include "BlenderIntermediate.h"
#include "BlenderJsonEmit.h"
#include "BlenderMeshAttributes.h"
#include "BlenderModifier.h"
#include "BlenderPath.h"
#include <assimp/GltfMaterial.h>
#include <assimp/StringUtils.h>
#include <assimp/commonMetaData.h>
#include <assimp/importerdesc.h>
#include <assimp/metadata.h>
#include <assimp/scene.h>
#include <assimp/sidecar.h>

#include <assimp/DefaultIOSystem.h>
#include <assimp/Exceptional.h>
#include <assimp/MemoryIOWrapper.h>
#include <assimp/StreamReader.h>
#include <assimp/StringComparison.h>
#include <assimp/anim.h>
#include <assimp/camera.h>
#include <assimp/commonMetaData.h>
#include <assimp/metadata.h>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <deque>
#include <functional>
#include <initializer_list>
#include <map>
#include <memory>
#include <set>
#include <sstream>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#if !defined(ASSIMP_BUILD_NO_COMPRESSED_BLEND) && defined(ASSIMP_BLEND_SUPPORT_ZSTD)
#include <zstd.h>
#endif

namespace {
using namespace Assimp::Blender;

char *BlendDupJson(const std::string &s, size_t &outLen) {
    outLen = s.size();
    char *p = new char[outLen + 1];
    std::memcpy(p, s.c_str(), outLen + 1);
    return p;
}

char *BlendDupJson(const rapidjson::Value &v, size_t &outLen) {
    return BlendDupJson(Assimp::Blender::BlendJsonSerialize(v), outLen);
}

// Legacy DNA node type ints (BKE_node_legacy_types.hh) - used when idname is absent.
enum BlendShaderNodeType : short {
    kSH_NODE_OUTPUT_MATERIAL = 124,
    kSH_NODE_OUTPUT_WORLD = 125,
    kSH_NODE_OUTPUT_LIGHT = 126,
    kSH_NODE_OUTPUT_LINESTYLE = 190,
    kSH_NODE_OUTPUT_AOV = 707,
    kSH_NODE_MIX_SHADER = 128,
    kSH_NODE_BACKGROUND = 130,
    kSH_NODE_BSDF_GLOSSY = 131,
    kSH_NODE_BSDF_DIFFUSE = 132,
    kSH_NODE_BSDF_GLOSSY_LEGACY = 133,
    kSH_NODE_BSDF_GLASS = 134,
    kSH_NODE_EMISSION = 140,
    kSH_NODE_TEX_IMAGE = 143,
    kSH_NODE_ADD_SHADER = 156,
    kSH_NODE_TEX_ENVIRONMENT = 157,
    kSH_NODE_TEX_BRICK = 169,
    kSH_NODE_VALTORGB = 104,
    kSH_NODE_BSDF_PRINCIPLED = 193,
    kSH_NODE_BSDF_HAIR = 185, // BKE_node_legacy_types.hh SH_NODE_BSDF_HAIR
    kSH_NODE_TEX_IES = 194, // BKE_node_legacy_types.hh SH_NODE_TEX_IES
    kSH_NODE_VOLUME_PRINCIPLED = 200,
    kSH_NODE_NORMAL_MAP = 175,
    kSH_NODE_BUMP = 170,
    kSH_NODE_INVERT = 119,
    kSH_NODE_REROUTE = 6,
    kSH_NODE_RGB = 101,
    kSH_NODE_VALUE = 102
};

/** Image map slot + optional UV layer name from ShaderNodeUVMap / MTex.uvname. */
struct BlendTexMap {
    const Assimp::Blender::Image *img{ nullptr };
    char uvname[64]{};
    /** Presence: UV scale/offset/rotate from ShaderNodeMapping or MTex ofs/size/rot. */
    bool hasUvTrafo{ false };
    float uvOfs[2]{ 0.f, 0.f };
    float uvScale[2]{ 1.f, 1.f };
    float uvRot{ 0.f };

    explicit operator bool() const {
        return img != nullptr;
    }
};

struct BlendShaderFlat {
    bool ok{ false };
    bool mixedGraph{ false };
    bool addShader{ false };
    const char *output{ nullptr };
    // Presence: only emit typed keys that were resolved from DNA default_value
    // or a linked constant / node-type-fixed factor (never invent ns zeros).
    bool hasBaseColor{ false };
    bool hasMetallic{ false };
    bool hasRoughness{ false };
    bool hasIor{ false };
    bool hasTransmission{ false };
    bool hasAlpha{ false };
    bool hasEmissionColor{ false };
    bool hasEmissionStrength{ false };
    bool hasCoatWeight{ false };
    bool hasCoatRoughness{ false };
    bool hasSpecular{ false };
    bool hasVolumeColor{ false };
    bool hasVolumeDensity{ false };
    bool hasVolumeDensityDefault{ false };
    bool hasVolumeDensityLinked{ false };
    bool hasVolumeDensityAttribute{ false };
    bool hasVolumeAnisotropy{ false };
    bool hasVolumeAbsorptionColor{ false };
    bool hasVolumeEmissionColor{ false };
    bool hasVolumeEmissionStrength{ false };
    float baseColor[4]{};
    float metallic{ 0.f };
    float roughness{ 0.f };
    float ior{ 0.f };
    float transmission{ 0.f };
    float alpha{ 0.f };
    float emissionColor[3]{};
    float emissionStrength{ 0.f };
    float coatWeight{ 0.f };
    float coatRoughness{ 0.f };
    float specular{ 0.f };
    float volumeColor[4]{};
    float volumeDensity{ 0.f };
    float volumeDensityDefault{ 0.f };
    float volumeAnisotropy{ 0.f };
    float volumeAbsorptionColor[4]{};
    float volumeEmissionColor[4]{};
    float volumeEmissionStrength{ 0.f };
    std::string volumeDensityAttribute;
    BlendTexMap mapBaseColor;
    BlendTexMap mapRoughness;
    BlendTexMap mapNormal;
    BlendTexMap mapEmission;
    BlendTexMap mapMetallic;

    bool HasAnyFactor() const {
        return hasBaseColor || hasMetallic || hasRoughness || hasIor || hasTransmission ||
               hasAlpha || hasEmissionColor || hasEmissionStrength || hasCoatWeight ||
               hasCoatRoughness || hasSpecular || mapBaseColor || mapRoughness || mapNormal ||
               mapEmission || mapMetallic;
    }
};

bool BlendSockNameIs(const Assimp::Blender::bNodeSocket &sock, const char *want) {
    if (want == nullptr) {
        return false;
    }
    if (sock.identifier[0] != '\0' && BlendDnaCStrEq(sock.identifier, want)) {
        return true;
    }
    return BlendDnaCStrEq(sock.name, want);
}

bool BlendSockNameIsAny(const Assimp::Blender::bNodeSocket &sock, std::initializer_list<const char *> names) {
    for (const char *n : names) {
        if (BlendSockNameIs(sock, n)) {
            return true;
        }
    }
    return false;
}

bool BlendReadSocketFloat(const Assimp::Blender::bNodeSocket &sock, float &out) {
    using namespace Assimp::Blender;
    // Only bNodeSocket.default_value (blender DNA). Deprecated ns is often zeroed and
    // must not be treated as an authored factor.
    if (!sock.default_value || sock.default_value->dna_type == nullptr) {
        return false;
    }
    if (BlendElemConvertedHullIs(*(sock.default_value), "bNodeSocketValueFloat")) {
        out = static_cast<const bNodeSocketValueFloat *>(sock.default_value.get())->value;
        return true;
    }
    return false;
}

/** Presence: Int socket default_value (SOCK_INT / bNodeSocketValueInt). Omit when unread. */
bool BlendReadSocketInt(const Assimp::Blender::bNodeSocket &sock, int &out) {
    using namespace Assimp::Blender;
    if (!sock.default_value || sock.default_value->dna_type == nullptr) {
        return false;
    }
    if (BlendElemConvertedHullIs(*(sock.default_value), "bNodeSocketValueInt")) {
        out = static_cast<const bNodeSocketValueInt *>(sock.default_value.get())->value;
        return true;
    }
    return false;
}

bool BlendReadSocketColor(const Assimp::Blender::bNodeSocket &sock, float out[4]) {
    using namespace Assimp::Blender;
    if (!sock.default_value || sock.default_value->dna_type == nullptr) {
        return false;
    }
    if (BlendElemConvertedHullIs(*(sock.default_value), "bNodeSocketValueRGBA")) {
        const auto *rgba = static_cast<const bNodeSocketValueRGBA *>(sock.default_value.get());
        out[0] = rgba->value[0];
        out[1] = rgba->value[1];
        out[2] = rgba->value[2];
        out[3] = rgba->value[3];
        return true;
    }
    return false;
}

/** Presence: Vector socket default_value (SOCK_VECTOR / bNodeSocketValueVector). */
bool BlendReadSocketVector(const Assimp::Blender::bNodeSocket &sock, float out[3]) {
    using namespace Assimp::Blender;
    if (!sock.default_value || sock.default_value->dna_type == nullptr) {
        return false;
    }
    if (BlendElemConvertedHullIs(*(sock.default_value), "bNodeSocketValueVector")) {
        const auto *vec = static_cast<const bNodeSocketValueVector *>(sock.default_value.get());
        out[0] = vec->value[0];
        out[1] = vec->value[1];
        out[2] = vec->value[2];
        return true;
    }
    return false;
}

bool BlendReadSocketBool(const Assimp::Blender::bNodeSocket &sock, bool &out) {
    using namespace Assimp::Blender;
    if (!sock.default_value || sock.default_value->dna_type == nullptr) {
        return false;
    }
    if (BlendElemConvertedHullIs(*(sock.default_value), "bNodeSocketValueBoolean")) {
        const auto *b = static_cast<const bNodeSocketValueBoolean *>(sock.default_value.get());
        if (!b->hasValue) {
            return false;
        }
        out = b->value != 0;
        return true;
    }
    return false;
}

bool BlendReadSocketRotation(const Assimp::Blender::bNodeSocket &sock, float out[3]) {
    using namespace Assimp::Blender;
    if (!sock.default_value || sock.default_value->dna_type == nullptr) {
        return false;
    }
    if (BlendElemConvertedHullIs(*(sock.default_value), "bNodeSocketValueRotation")) {
        const auto *r = static_cast<const bNodeSocketValueRotation *>(sock.default_value.get());
        if (!r->hasValueEuler) {
            return false;
        }
        out[0] = r->value_euler[0];
        out[1] = r->value_euler[1];
        out[2] = r->value_euler[2];
        return true;
    }
    return false;
}

bool BlendReadSocketString(const Assimp::Blender::bNodeSocket &sock, const char *&out) {
    using namespace Assimp::Blender;
    if (!sock.default_value || sock.default_value->dna_type == nullptr) {
        return false;
    }
    if (BlendElemConvertedHullIs(*(sock.default_value), "bNodeSocketValueString")) {
        const auto *s = static_cast<const bNodeSocketValueString *>(sock.default_value.get());
        out = s->value;
        return true;
    }
    return false;
}

bool BlendReadSocketMenu(const Assimp::Blender::bNodeSocket &sock, int &out) {
    using namespace Assimp::Blender;
    if (!sock.default_value || sock.default_value->dna_type == nullptr) {
        return false;
    }
    if (BlendElemConvertedHullIs(*(sock.default_value), "bNodeSocketValueMenu")) {
        const auto *m = static_cast<const bNodeSocketValueMenu *>(sock.default_value.get());
        if (!m->hasValue) {
            return false;
        }
        out = m->value;
        return true;
    }
    return false;
}

bool BlendNodeIsMapping(const Assimp::Blender::bNode &n) {
    if (n.idname[0] != '\0' && BlendDnaCStrEq(n.idname, "ShaderNodeMapping")) {
        return true;
    }
    // SH_NODE_MAPPING legacy type id (BKE_node_legacy_types.hh).
    return n.type == 109;
}

const Assimp::Blender::bNode *BlendCastNode(const Assimp::Blender::ElemBase *e) {
    using namespace Assimp::Blender;
    if (e == nullptr) {
        return nullptr;
    }
    if (e->dna_type != nullptr && !BlendElemConvertedHullIs(*(e), "bNode")) {
        return nullptr;
    }
    return static_cast<const bNode *>(e);
}

const Assimp::Blender::bNodeSocket *BlendCastSocket(const Assimp::Blender::ElemBase *e) {
    using namespace Assimp::Blender;
    if (e == nullptr) {
        return nullptr;
    }
    if (e->dna_type != nullptr && !BlendElemConvertedHullIs(*(e), "bNodeSocket")) {
        return nullptr;
    }
    return static_cast<const bNodeSocket *>(e);
}

bool BlendNodeIsPrincipled(const Assimp::Blender::bNode &n) {
    if (n.idname[0] != '\0' && BlendDnaCStrEq(n.idname, "ShaderNodeBsdfPrincipled")) {
        return true;
    }
    return n.type == kSH_NODE_BSDF_PRINCIPLED;
}

bool BlendNodeIsVolumePrincipled(const Assimp::Blender::bNode &n) {
    if (n.idname[0] != '\0' && BlendDnaCStrEq(n.idname, "ShaderNodeVolumePrincipled")) {
        return true;
    }
    return n.type == kSH_NODE_VOLUME_PRINCIPLED;
}

bool BlendNodeIsGlass(const Assimp::Blender::bNode &n) {
    if (n.idname[0] != '\0' && BlendDnaCStrEq(n.idname, "ShaderNodeBsdfGlass")) {
        return true;
    }
    return n.type == kSH_NODE_BSDF_GLASS;
}

bool BlendNodeIsGlossy(const Assimp::Blender::bNode &n) {
    if (n.idname[0] != '\0' &&
            (BlendDnaCStrEq(n.idname, "ShaderNodeBsdfGlossy") ||
                    BlendDnaCStrEq(n.idname, "ShaderNodeBsdfAnisotropic"))) {
        return true;
    }
    return n.type == kSH_NODE_BSDF_GLOSSY || n.type == kSH_NODE_BSDF_GLOSSY_LEGACY;
}

/** Blender versioning_280 square_roughness_node_insert gate (DNA → RNA perceptual). */
bool BlendFileNeedsSquaredRoughnessSqrt(const Assimp::Blender::FileDatabase &db) {
    const int ver = db.blender_file_version;
    const int sub = db.has_blender_file_subversion ? db.blender_file_subversion : 0;
    // Matches: !ATLEAST(279,4) || (ATLEAST(280,0) && !ATLEAST(280,5)).
    if (ver < 279) {
        return true;
    }
    if (ver == 279 && sub < 4) {
        return true;
    }
    if (ver == 280 && sub < 5) {
        return true;
    }
    return false;
}

bool BlendNodeNeedsSquaredRoughnessSqrt(const Assimp::Blender::bNode &n) {
    // versioning_280: Glass / Glossy(+legacy) / Refraction. Anisotropic is modern Glossy idname.
    if (BlendNodeIsGlass(n) || BlendNodeIsGlossy(n)) {
        return true;
    }
    if (n.idname[0] != '\0' && BlendDnaCStrEq(n.idname, "ShaderNodeBsdfRefraction")) {
        return true;
    }
    return false;
}

float BlendRoughnessDnaToRna(float dna, const Assimp::Blender::bNode &n,
        const Assimp::Blender::FileDatabase *db) {
    if (db == nullptr || !BlendFileNeedsSquaredRoughnessSqrt(*db) || !BlendNodeNeedsSquaredRoughnessSqrt(n)) {
        return dna;
    }
    return dna > 0.f ? std::sqrt(dna) : 0.f;
}

/** Blender versioning_400 version_principled_bsdf_coat gate: !ATLEAST(400, 24). */
bool BlendFileNeedsPrincipledClearcoatScale(const Assimp::Blender::FileDatabase &db) {
    const int ver = db.blender_file_version;
    const int sub = db.has_blender_file_subversion ? db.blender_file_subversion : 0;
    if (ver < 400) {
        return true;
    }
    if (ver == 400 && sub < 24) {
        return true;
    }
    return false;
}

bool BlendNodeHasCoatIorInput(const Assimp::Blender::bNode &n) {
    using namespace Assimp::Blender;
    BlendPtrVisit blendVisit1;
    for (std::shared_ptr<ElemBase> cur = n.inputs.first; cur && blendVisit1.enter(cur.get());) {
        const bNodeSocket *sock = BlendCastSocket(cur.get());
        if (sock == nullptr) {
            break;
        }
        if (BlendSockNameIs(*sock, "Coat IOR")) {
            return true;
        }
        cur = sock->next;
    }
    return false;
}

/**
 * DNA Clearcoat -> RNA Coat Weight (blender.git versioning_400.cc
 * version_principled_bsdf_coat): unlinked Clearcoat default_value *= 0.25 when
 * file < 400.24 and Coat IOR is absent. Modern "Coat" / "Coat Weight" already
 * store the post-versioning scale - leave unchanged.
 */
float BlendPrincipledCoatDnaToRna(float dna, const Assimp::Blender::bNodeSocket &sock,
        const Assimp::Blender::bNode &n, const Assimp::Blender::FileDatabase *db) {
    if (!BlendSockNameIs(sock, "Clearcoat")) {
        return dna;
    }
    if (db == nullptr || !BlendFileNeedsPrincipledClearcoatScale(*db)) {
        return dna;
    }
    if (BlendNodeHasCoatIorInput(n)) {
        return dna;
    }
    return dna * 0.25f;
}

/** blender.git versioning_280 light_emission_unify: !ATLEAST(280, 64). */
bool BlendFileNeedsLightEnergyTimes100(const Assimp::Blender::FileDatabase &db) {
    const int ver = db.blender_file_version;
    const int sub = db.has_blender_file_subversion ? db.blender_file_subversion : 0;
    if (ver < 280) {
        return true;
    }
    if (ver == 280 && sub < 64) {
        return true;
    }
    return false;
}

/** blender.git versioning_400 do_versions_after_linking_400: !ATLEAST(400, 9). */
bool BlendFileNeedsLightEnergyAreaPi4(const Assimp::Blender::FileDatabase &db) {
    const int ver = db.blender_file_version;
    const int sub = db.has_blender_file_subversion ? db.blender_file_subversion : 0;
    if (ver < 400) {
        return true;
    }
    if (ver == 400 && sub < 9) {
        return true;
    }
    return false;
}

/**
 * DNA Light energy -> RNA Light.energy after Blender load versioning
 * (versioning_280 *=100 non-Sun; versioning_400 energy=deprecated, Area *= pi/4).
 * Presence only when energy and/or energy_deprecated resolve from DNA.
 */
bool BlendLampEnergyDnaToRna(const Assimp::Blender::Lamp &lamp,
        const Assimp::Blender::FileDatabase &db, float &out) {
    using Assimp::Blender::Lamp;
    // File already past 400.9: DNA `energy` is post-versioning RNA.
    if (!BlendFileNeedsLightEnergyAreaPi4(db)) {
        if (lamp.hasEnergy) {
            out = lamp.energy;
            return true;
        }
        if (lamp.hasEnergyDeprecated) {
            out = lamp.energy_deprecated;
            return true;
        }
        return false;
    }

    // Pre-400.9: prefer energy_deprecated when Present (modern SDNA rename source).
    float e = 0.f;
    bool have = false;
    if (lamp.hasEnergyDeprecated) {
        e = lamp.energy_deprecated;
        have = true;
    } else if (lamp.hasEnergy) {
        e = lamp.energy;
        have = true;
    }
    if (!have) {
        return false;
    }

    // versioning_280: non-Sun *= 100 when file < 280.64.
    if (BlendFileNeedsLightEnergyTimes100(db) && lamp.type != Lamp::Type_Sun) {
        e *= 100.f;
    }
    // versioning_400: Area *= M_PI_4.
    if (lamp.type == Lamp::Type_Area) {
        e *= static_cast<float>(AI_MATH_PI * 0.25);
    }
    out = e;
    return true;
}

/** blender.git versioning_300: !ATLEAST(305, 7) copies area_size -> radius. */
bool BlendFileNeedsLightRadiusFromAreaSize(const Assimp::Blender::FileDatabase &db) {
    const int ver = db.blender_file_version;
    const int sub = db.has_blender_file_subversion ? db.blender_file_subversion : 0;
    if (ver < 305) {
        return true;
    }
    if (ver == 305 && sub < 7) {
        return true;
    }
    return false;
}

/**
 * DNA soft size -> RNA Light.shadow_soft_size (DNA radius).
 * Modern SDNA: radius when Present. Pre-305.7: Blender copies area_size -> radius
 * (versioning_300.cc) - emit that RNA value. Never map legacy Lamp.soft.
 */
bool BlendLampRadiusDnaToRna(const Assimp::Blender::Lamp &lamp,
        const Assimp::Blender::FileDatabase &db, float &out) {
    if (lamp.hasRadius) {
        out = lamp.radius;
        return true;
    }
    if (BlendFileNeedsLightRadiusFromAreaSize(db) && lamp.hasAreaSize) {
        out = lamp.area_size;
        return true;
    }
    return false;
}

bool BlendNodeIsDiffuse(const Assimp::Blender::bNode &n) {
    if (n.idname[0] != '\0' && BlendDnaCStrEq(n.idname, "ShaderNodeBsdfDiffuse")) {
        return true;
    }
    return n.type == kSH_NODE_BSDF_DIFFUSE;
}

bool BlendNodeIsHair(const Assimp::Blender::bNode &n) {
    if (n.idname[0] != '\0') {
        return BlendDnaCStrEq(n.idname, "ShaderNodeBsdfHair");
    }
    return n.type == kSH_NODE_BSDF_HAIR;
}

bool BlendNodeIsOutput(const Assimp::Blender::bNode &n) {
    if (n.idname[0] != '\0' && BlendDnaCStrEq(n.idname, "ShaderNodeOutputMaterial")) {
        return true;
    }
    return n.type == kSH_NODE_OUTPUT_MATERIAL;
}

bool BlendNodeIsOutputWorld(const Assimp::Blender::bNode &n) {
    if (n.idname[0] != '\0' && BlendDnaCStrEq(n.idname, "ShaderNodeOutputWorld")) {
        return true;
    }
    return n.type == kSH_NODE_OUTPUT_WORLD;
}

bool BlendNodeIsOutputLight(const Assimp::Blender::bNode &n) {
    if (n.idname[0] != '\0' && BlendDnaCStrEq(n.idname, "ShaderNodeOutputLight")) {
        return true;
    }
    return n.type == kSH_NODE_OUTPUT_LIGHT;
}

bool BlendNodeIsOutputLineStyle(const Assimp::Blender::bNode &n) {
    if (n.idname[0] != '\0' && BlendDnaCStrEq(n.idname, "ShaderNodeOutputLineStyle")) {
        return true;
    }
    return n.type == kSH_NODE_OUTPUT_LINESTYLE;
}

bool BlendNodeIsOutputAov(const Assimp::Blender::bNode &n) {
    if (n.idname[0] != '\0' && BlendDnaCStrEq(n.idname, "ShaderNodeOutputAOV")) {
        return true;
    }
    return n.type == kSH_NODE_OUTPUT_AOV;
}

bool BlendNodeIsAnyShaderOutput(const Assimp::Blender::bNode &n) {
    return BlendNodeIsOutput(n) || BlendNodeIsOutputWorld(n) || BlendNodeIsOutputLight(n) ||
           BlendNodeIsOutputLineStyle(n) || BlendNodeIsOutputAov(n);
}

bool BlendNodeIsBackground(const Assimp::Blender::bNode &n) {
    if (n.idname[0] != '\0' && BlendDnaCStrEq(n.idname, "ShaderNodeBackground")) {
        return true;
    }
    return n.type == kSH_NODE_BACKGROUND;
}

bool BlendNodeIsTexEnvironment(const Assimp::Blender::bNode &n) {
    if (n.idname[0] != '\0' && BlendDnaCStrEq(n.idname, "ShaderNodeTexEnvironment")) {
        return true;
    }
    return n.type == kSH_NODE_TEX_ENVIRONMENT;
}

bool BlendNodeIsAddShader(const Assimp::Blender::bNode &n) {
    if (n.idname[0] != '\0' && BlendDnaCStrEq(n.idname, "ShaderNodeAddShader")) {
        return true;
    }
    return n.type == kSH_NODE_ADD_SHADER;
}

bool BlendNodeIsEmission(const Assimp::Blender::bNode &n) {
    if (n.idname[0] != '\0' && BlendDnaCStrEq(n.idname, "ShaderNodeEmission")) {
        return true;
    }
    return n.type == kSH_NODE_EMISSION;
}

bool BlendNodeIsTexImage(const Assimp::Blender::bNode &n) {
    if (n.idname[0] != '\0' && BlendDnaCStrEq(n.idname, "ShaderNodeTexImage")) {
        return true;
    }
    return n.type == kSH_NODE_TEX_IMAGE;
}

bool BlendNodeIsTexBrick(const Assimp::Blender::bNode &n) {
    if (n.idname[0] != '\0' && BlendDnaCStrEq(n.idname, "ShaderNodeTexBrick")) {
        return true;
    }
    return n.type == kSH_NODE_TEX_BRICK;
}

bool BlendNodeIsTexNoise(const Assimp::Blender::bNode &n) {
    return n.idname[0] != '\0' && BlendDnaCStrEq(n.idname, "ShaderNodeTexNoise");
}

bool BlendNodeIsTexMusgrave(const Assimp::Blender::bNode &n) {
    return n.idname[0] != '\0' && BlendDnaCStrEq(n.idname, "ShaderNodeTexMusgrave");
}

/** Blender MAIN_VERSION_FILE_ATLEAST(ver, sub). Missing subversion compares as 0. */
bool BlendFileAtLeast(const Assimp::Blender::FileDatabase &db, int ver, int sub) {
    const int fv = db.blender_file_version;
    const int fs = db.has_blender_file_subversion ? db.blender_file_subversion : 0;
    return fv > ver || (fv == ver && fs >= sub);
}

/** SHD_MUSGRAVE_* / SHD_NOISE_* alias; nullptr if unknown (do not invent). */
const char *BlendMusgraveTypeAlias(int type) {
    switch (type) {
    case 0:
        return "MULTIFRACTAL";
    case 1:
        return "FBM";
    case 2:
        return "HYBRID_MULTIFRACTAL";
    case 3:
        return "RIDGED_MULTIFRACTAL";
    case 4:
        return "HETERO_TERRAIN";
    default:
        return nullptr;
    }
}

bool BlendNodeIsRGBCurve(const Assimp::Blender::bNode &n) {
    if (n.idname[0] != '\0' &&
            (BlendDnaCStrEq(n.idname, "ShaderNodeRGBCurve") ||
                    BlendDnaCStrEq(n.idname, "ShaderNodeRGBCurves"))) {
        return true;
    }
    return n.idname[0] == '\0' && n.type == 111; // legacy SH_NODE_CURVE_RGB
}

/** Shader nodes whose bNode.storage is a DNA CurveMapping (RGB / Vector / Float curves). */
bool BlendNodeIsCurveMapping(const Assimp::Blender::bNode &n) {
    if (n.idname[0] != '\0') {
        return BlendDnaCStrEq(n.idname, "ShaderNodeRGBCurve") || BlendDnaCStrEq(n.idname, "ShaderNodeRGBCurves") ||
               BlendDnaCStrEq(n.idname, "ShaderNodeVectorCurve") || BlendDnaCStrEq(n.idname, "ShaderNodeFloatCurve");
    }
    return n.type == 110 || n.type == 111 || n.type == 709;
}

bool BlendNodeIsColorRamp(const Assimp::Blender::bNode &n) {
    // RGB Curves are NOT ColorRamp (Host pass-through / curve LUT). Never tag them
    // procedural:ColorRamp — that made HostEval take ValToRGB without stops.
    if (BlendNodeIsRGBCurve(n)) {
        return false;
    }
    if (n.idname[0] != '\0' && BlendDnaCStrEq(n.idname, "ShaderNodeValToRGB")) {
        return true;
    }
    return n.type == kSH_NODE_VALTORGB;
}

bool BlendNodeIsUVMap(const Assimp::Blender::bNode &n) {
    if (n.idname[0] != '\0' && BlendDnaCStrEq(n.idname, "ShaderNodeUVMap")) {
        return true;
    }
    // SH_NODE_UVMAP historically 311 in DNA_node_types.h
    return n.type == 311;
}

bool BlendNodeIsTexCoord(const Assimp::Blender::bNode &n) {
    if (n.idname[0] != '\0' && BlendDnaCStrEq(n.idname, "ShaderNodeTexCoord")) {
        return true;
    }
    // SH_NODE_TEX_COORD historically 311+; idname is authoritative on 2.8+.
    return false;
}

bool BlendNodeIsMixShader(const Assimp::Blender::bNode &n) {
    if (n.idname[0] != '\0' && BlendDnaCStrEq(n.idname, "ShaderNodeMixShader")) {
        return true;
    }
    // Unified ShaderNodeMix with data_type SOCK_SHADER (eNodeSocketDatatype=3).
    // custom1 is data_type only for ShaderNodeMix - not for MixRGB (blend mode).
    if (n.idname[0] != '\0' && BlendDnaCStrEq(n.idname, "ShaderNodeMix") && n.custom1 == 3) {
        return true;
    }
    return n.type == kSH_NODE_MIX_SHADER;
}

bool BlendNodeIsFresnel(const Assimp::Blender::bNode &n) {
    if (n.idname[0] != '\0' && BlendDnaCStrEq(n.idname, "ShaderNodeFresnel")) {
        return true;
    }
    // SH_NODE_FRESNEL historically 302 in DNA_node_types.h; idname authoritative on 2.8+.
    return n.type == 302;
}

bool BlendNodeIsRGB(const Assimp::Blender::bNode &n) {
    if (n.idname[0] != '\0' && (BlendDnaCStrEq(n.idname, "ShaderNodeRGB") ||
                                       BlendDnaCStrEq(n.idname, "ShaderNodeCombineRGB") ||
                                       BlendDnaCStrEq(n.idname, "ShaderNodeCombineColor"))) {
        return true;
    }
    return n.type == kSH_NODE_RGB;
}

bool BlendNodeIsValue(const Assimp::Blender::bNode &n) {
    if (n.idname[0] != '\0' && BlendDnaCStrEq(n.idname, "ShaderNodeValue")) {
        return true;
    }
    return n.type == kSH_NODE_VALUE;
}

bool BlendNodeIsNormalMap(const Assimp::Blender::bNode &n) {
    if (n.idname[0] != '\0' && BlendDnaCStrEq(n.idname, "ShaderNodeNormalMap")) {
        return true;
    }
    return n.type == kSH_NODE_NORMAL_MAP;
}

bool BlendNodeIsBump(const Assimp::Blender::bNode &n) {
    if (n.idname[0] != '\0' && BlendDnaCStrEq(n.idname, "ShaderNodeBump")) {
        return true;
    }
    return n.type == kSH_NODE_BUMP;
}

bool BlendNodeIsDisplacement(const Assimp::Blender::bNode &n) {
    if (n.idname[0] != '\0') {
        return BlendDnaCStrEq(n.idname, "ShaderNodeDisplacement") ||
               BlendDnaCStrEq(n.idname, "ShaderNodeVectorDisplacement");
    }
    return false;
}

bool BlendNodeIsGroup(const Assimp::Blender::bNode &n) {
    if (n.idname[0] != '\0') {
        return BlendDnaCStrEq(n.idname, "ShaderNodeGroup") ||
               BlendDnaCStrEq(n.idname, "NodeGroup");
    }
    // Legacy NODE_GROUP
    return n.type == 2;
}

bool BlendNodeIsMixColor(const Assimp::Blender::bNode &n) {
    if (n.idname[0] != '\0') {
        if (BlendDnaCStrEq(n.idname, "ShaderNodeMixRGB")) {
            return true;
        }
        // ShaderNodeMix: custom1 = eNodeSocketDatatype; SOCK_SHADER=3 is Mix Shader, not color.
        if (BlendDnaCStrEq(n.idname, "ShaderNodeMix")) {
            return n.custom1 != 3;
        }
        return false;
    }
    return n.type == 75; // SH_NODE_MIX_RGB_LEGACY
}

/** MixRGB / ShaderNodeMixRGB: custom1 is MA_RAMP_* blend type. ShaderNodeMix uses custom1 as data_type. */
bool BlendNodeIsMixRgbBlendType(const Assimp::Blender::bNode &n) {
    if (n.idname[0] != '\0') {
        return BlendDnaCStrEq(n.idname, "ShaderNodeMixRGB");
    }
    return n.type == 75; // SH_NODE_MIX_RGB_LEGACY
}

bool BlendNodeIsGroupOutput(const Assimp::Blender::bNode &n) {
    if (n.idname[0] != '\0') {
        return BlendDnaCStrEq(n.idname, "NodeGroupOutput");
    }
    // NODE_GROUP_OUTPUT
    return n.type == 3;
}

bool BlendNodeIsGroupInput(const Assimp::Blender::bNode &n) {
    if (n.idname[0] != '\0') {
        return BlendDnaCStrEq(n.idname, "NodeGroupInput");
    }
    // NODE_GROUP_INPUT
    return n.type == 7;
}

const Assimp::Blender::bNodeTree *BlendNodeGroupTree(const Assimp::Blender::bNode &n) {
    using namespace Assimp::Blender;
    if (!BlendNodeIsGroup(n) || !n.id) {
        return nullptr;
    }
    if (n.id->dna_type != nullptr && !BlendElemConvertedHullIs(*(n.id), "bNodeTree")) {
        return nullptr;
    }
    return static_cast<const bNodeTree *>(n.id.get());
}

bool BlendNodeIsFlattenable(const Assimp::Blender::bNode &n) {
    return BlendNodeIsPrincipled(n) || BlendNodeIsGlass(n) || BlendNodeIsGlossy(n) ||
           BlendNodeIsDiffuse(n) || BlendNodeIsEmission(n);
}

/** Nodes that end a Tex-Image upstream walk (shader roots / mix), not image filters. */
bool BlendNodeIsTexWalkBarrier(const Assimp::Blender::bNode &n) {
    return BlendNodeIsFlattenable(n) || BlendNodeIsAnyShaderOutput(n) || BlendNodeIsMixShader(n) ||
           BlendNodeIsAddShader(n) || BlendNodeIsBackground(n);
}

/** Higher = try first when several inputs are linked (Fac/Scale last). */
int BlendSockTexWalkPriority(const Assimp::Blender::bNodeSocket &sock) {
    if (BlendSockNameIsAny(sock, { "Fac", "Factor", "Scale", "Strength", "Distance",
                                         "Epsilon", "Weight", "Roughness", "Detail", "Dimension", "Lacunarity",
                                         "Offset", "Gain", "Gamma", "From Max", "From Min", "To Max", "To Min",
                                         "Steps", "Interpolation Type" })) {
        return 0;
    }
    if (BlendSockNameIsAny(sock, { "Color", "Image", "Height", "Normal" })) {
        return 100;
    }
    if (BlendSockNameIsAny(sock, { "B", "Color2", "ColorB" })) {
        return 90;
    }
    if (BlendSockNameIsAny(sock, { "A", "Color1", "ColorA" })) {
        return 80;
    }
    if (BlendSockNameIsAny(sock, { "Value", "Vector" })) {
        return 70;
    }
    // Unknown socket name: still follow if linked (Blender versions rename sockets).
    return 40;
}

const Assimp::Blender::bNodeLink *BlendCastLink(const Assimp::Blender::ElemBase *e) {
    using namespace Assimp::Blender;
    if (e == nullptr) {
        return nullptr;
    }
    if (e->dna_type != nullptr && !BlendElemConvertedHullIs(*(e), "bNodeLink")) {
        return nullptr;
    }
    return static_cast<const bNodeLink *>(e);
}

const Assimp::Blender::Image *BlendNodeImage(const Assimp::Blender::bNode &n) {
    using namespace Assimp::Blender;
    if (!n.id) {
        return nullptr;
    }
    if (n.id->dna_type != nullptr && !BlendElemConvertedHullIs(*(n.id), "Image")) {
        return nullptr;
    }
    return static_cast<const Image *>(n.id.get());
}

void BlendCopyUvName(char out[64], const char *src) {
    if (out == nullptr) {
        return;
    }
    out[0] = '\0';
    if (src == nullptr || src[0] == '\0') {
        return;
    }
    BlendCopyCStr(out, 64, src, 64);
}

/** Match UV layer to aiMesh texcoord index (Blender: name, or default/render when empty).
 *  CollectMeshUVLayers promotes CustomData active_rnd (render/default UV) to Assimp set 0.
 *  Returns -1 when unresolved - callers must not invent UVWSRC 0. */
int BlendFindUvIndex(const Assimp::Blender::ConversionData &conv_data, unsigned matIndex, const char *uvname) {
    const bool wantDefault = (uvname == nullptr || uvname[0] == '\0');

    auto matchNamed = [&](const aiMesh *mesh) -> int {
        if (mesh == nullptr) {
            return -1;
        }
        for (unsigned u = 0; u < AI_MAX_NUMBER_OF_TEXTURECOORDS; ++u) {
            if (!mesh->HasTextureCoords(u)) {
                break;
            }
            const aiString *n = mesh->GetTextureCoordsName(u);
            if (n != nullptr && n->length > 0 && std::strcmp(n->C_Str(), uvname) == 0) {
                return static_cast<int>(u);
            }
        }
        return -1;
    };
    auto matchDefault = [&](const aiMesh *mesh) -> int {
        // After active_rnd promote, Assimp set 0 is Blender default/render UV.
        if (mesh != nullptr && mesh->HasTextureCoords(0)) {
            return 0;
        }
        return -1;
    };

    auto scan = [&](bool requireMat) -> int {
        for (const aiMesh *mesh : conv_data.meshes.get()) {
            if (mesh == nullptr) {
                continue;
            }
            if (requireMat && mesh->mMaterialIndex != matIndex) {
                continue;
            }
            const int hit = wantDefault ? matchDefault(mesh) : matchNamed(mesh);
            if (hit >= 0) {
                return hit;
            }
        }
        return -1;
    };

    const int onMat = scan(true);
    if (onMat >= 0) {
        return onMat;
    }
    return scan(false);
}

unsigned BlendMaterialRawIndex(const Assimp::Blender::ConversionData &conv_data, const Assimp::Blender::Material *mat) {
    if (mat == nullptr) {
        return 0;
    }
    for (size_t i = 0; i < conv_data.materials_raw.size(); ++i) {
        if (conv_data.materials_raw[i].get() == mat) {
            return static_cast<unsigned>(i);
        }
    }
    return 0;
}

void BlendEmitUvWsrc(aiMaterial *mout, aiTextureType type, unsigned slot, int uvIndex) {
    if (mout == nullptr || uvIndex < 0) {
        return;
    }
    mout->AddProperty(&uvIndex, 1, AI_MATKEY_UVWSRC(type, slot));
}

/** Assimp-usual $tex.uvtrafo when DNA/node scale-offset-rotate was resolved (Presence). */
void BlendEmitUvTransform(aiMaterial *mout, aiTextureType type, unsigned slot,
        float ofsU, float ofsV, float scaleU, float scaleV, float rotRad) {
    if (mout == nullptr) {
        return;
    }
    aiUVTransform trafo;
    trafo.mTranslation.x = ofsU;
    trafo.mTranslation.y = ofsV;
    trafo.mScaling.x = scaleU;
    trafo.mScaling.y = scaleV;
    trafo.mRotation = rotRad;
    mout->AddProperty(&trafo, 1, AI_MATKEY_UVTRANSFORM(type, slot));
}

void BlendEmitUvTransformFromMap(aiMaterial *mout, aiTextureType type, unsigned slot, const BlendTexMap &map) {
    if (!map.hasUvTrafo) {
        return;
    }
    BlendEmitUvTransform(mout, type, slot, map.uvOfs[0], map.uvOfs[1], map.uvScale[0], map.uvScale[1], map.uvRot);
}

void BlendEmitUvTransformFromMTex(aiMaterial *mout, aiTextureType type, unsigned slot,
        const Assimp::Blender::MTex &tex) {
    // DNA MTex.ofs / size / rot always present on BI slots that ResolveImage sees.
    BlendEmitUvTransform(mout, type, slot, tex.ofs[0], tex.ofs[1], tex.size[0], tex.size[1], tex.rot);
    // Extra meta for hosts that do not read aiUVTransform (Z scale / full ofs).
    mout->AddProperty(&tex.ofs[0], 3, "$tex.blend.ofs", type, slot);
    mout->AddProperty(&tex.size[0], 3, "$tex.blend.size", type, slot);
    mout->AddProperty(&tex.rot, 1, "$tex.blend.rot", type, slot);
}

/** usage + mapto (+ optional uv name) so UNKNOWN (and typed) slots stay Host-parseable. */
void BlendEmitTexUsageMeta(aiMaterial *mout, aiTextureType type, unsigned slot, const char *usage,
        int maptoBits = 0, bool haveMapto = false, const char *uvname = nullptr) {
    if (mout == nullptr) {
        return;
    }
    if (usage != nullptr && usage[0] != '\0') {
        aiString u(usage);
        mout->AddProperty(&u, "$tex.blend.usage", type, slot);
    }
    if (haveMapto) {
        mout->AddProperty(&maptoBits, 1, "$tex.blend.mapto", type, slot);
    }
    if (uvname != nullptr && uvname[0] != '\0') {
        aiString uv(uvname);
        mout->AddProperty(&uv, "$tex.blend.uvName", type, slot);
    }
}

const Assimp::Blender::FCurve *BlendCastFCurve(const Assimp::Blender::ElemBase *e) {
    using namespace Assimp::Blender;
    if (e == nullptr) {
        return nullptr;
    }
    if (e->dna_type != nullptr && !BlendElemConvertedHullIs(*(e), "FCurve")) {
        return nullptr;
    }
    return static_cast<const FCurve *>(e);
}

const Assimp::Blender::DriverVar *BlendCastDriverVar(const Assimp::Blender::ElemBase *e) {
    using namespace Assimp::Blender;
    if (e == nullptr) {
        return nullptr;
    }
    if (e->dna_type != nullptr && !BlendElemConvertedHullIs(*(e), "DriverVar")) {
        return nullptr;
    }
    return static_cast<const DriverVar *>(e);
}

/** Map DNA eDriver_Types -> stable name (label only; always also emit numeric type). */
const char *BlendDriverTypeName(int type) {
    switch (type) {
    case 0:
        return "AVERAGE";
    case 1:
        return "PYTHON";
    case 2:
        return "SUM";
    case 3:
        return "MIN";
    case 4:
        return "MAX";
    default:
        return nullptr;
    }
}

/** Map DNA eDriverVar_Types. */
const char *BlendDriverVarTypeName(short type) {
    switch (type) {
    case 0:
        return "SINGLE_PROP";
    case 1:
        return "ROT_DIFF";
    case 2:
        return "LOC_DIFF";
    case 3:
        return "TRANSFORM_CHAN";
    case 4:
        return "CONTEXT_PROP";
    default:
        return nullptr;
    }
}

/** Map DNA eDriverTarget_TransformChannels. */
const char *BlendDriverTransChanName(short ch) {
    switch (ch) {
    case 0:
        return "LOC_X";
    case 1:
        return "LOC_Y";
    case 2:
        return "LOC_Z";
    case 3:
        return "ROT_X";
    case 4:
        return "ROT_Y";
    case 5:
        return "ROT_Z";
    case 6:
        return "SCALE_X";
    case 7:
        return "SCALE_Y";
    case 8:
        return "SCALE_Z";
    case 9:
        return "SCALE_AVG";
    case 10:
        return "ROT_W";
    default:
        return nullptr;
    }
}

void BlendCollectObjectDrivers(const Assimp::Blender::Object *obj, Assimp::Blender::ConversionData &conv) {
    using namespace Assimp::Blender;
    if (obj == nullptr || !obj->adt) {
        return;
    }
    const char *objName = (obj->id.name[0] != '\0') ? (obj->id.name + 2) : "";
    BlendPtrVisit blendVisit2;
    for (std::shared_ptr<ElemBase> cur = obj->adt->drivers.first; cur && blendVisit2.enter(cur.get());) {
        const FCurve *fc = BlendCastFCurve(cur.get());
        if (fc == nullptr) {
            break;
        }
        cur = fc->next;
        if (!fc->driver) {
            continue;
        }
        const ChannelDriver &drv = *fc->driver;
        ConversionData::DriverChannelEmit ch;
        ch.ownerName = objName ? objName : "";
        ch.ownerIdCode = "OB";
        ch.rnaPath = fc->rna_path;
        ch.arrayIndex = fc->array_index;
        ch.type = drv.type;
        ch.flag = drv.flag;
        // influence defaults to 0 in DNA zero-init; Blender treats unset as 1.0 at runtime,
        // but we only emit when the field is non-zero (Presence - no invent of 1.0).
        if (drv.influence != 0.f) {
            ch.influence = drv.influence;
            ch.hasInfluence = true;
        }
        if (drv.expression[0] != '\0') {
            ch.expression.assign(drv.expression);
        }
        BlendPtrVisit blendVisit3;
        for (std::shared_ptr<ElemBase> vcur = drv.variables.first; vcur && blendVisit3.enter(vcur.get());) {
            const DriverVar *dv = BlendCastDriverVar(vcur.get());
            if (dv == nullptr) {
                break;
            }
            vcur = dv->next;
            ConversionData::DriverVarEmit ve;
            if (dv->name[0] != '\0') {
                ve.name.assign(dv->name);
            }
            ve.type = dv->type;
            ve.flag = dv->flag;
            const int nTargets = (dv->num_targets > 0) ?
                                         std::min(static_cast<int>(dv->num_targets), 8) :
                                         0;
            for (int ti = 0; ti < nTargets; ++ti) {
                const DriverTarget &dt = dv->targets[ti];
                ConversionData::DriverTargetEmit te;
                te.idCode = dt.id_code;
                te.idName = dt.id_name;
                te.rnaPath = dt.rna_path;
                if (dt.pchan_name[0] != '\0') {
                    te.bone.assign(dt.pchan_name);
                }
                te.transChan = dt.transChan;
                te.flag = dt.flag;
                te.idtype = dt.idtype;
                if (dt.options != 0) {
                    te.options = dt.options;
                    te.hasOptions = true;
                }
                if (dt.context_property != 0) {
                    te.contextProperty = dt.context_property;
                    te.hasContextProperty = true;
                }
                // DTAR_OPTION_USE_FALLBACK = 1 << 0
                if ((dt.options & 1) != 0) {
                    te.fallbackValue = dt.fallback_value;
                    te.hasFallback = true;
                }
                if (dt.rotation_mode != 0) {
                    te.rotationMode = dt.rotation_mode;
                    te.hasRotationMode = true;
                }
                ve.targets.push_back(std::move(te));
            }
            ch.variables.push_back(std::move(ve));
        }
        if (!fc->bezt.empty()) {
            ch.keyTimes.reserve(fc->bezt.size());
            ch.keyValues.reserve(fc->bezt.size());
            for (const BezTriple &bz : fc->bezt) {
                ch.keyTimes.push_back(bz.vec[1][0]);
                ch.keyValues.push_back(bz.vec[1][1]);
            }
        }
        // Emit only when there is resolvable driver payload (expression and/or vars and/or keys).
        if (ch.expression.empty() && ch.variables.empty() && ch.keyTimes.empty()) {
            continue;
        }
        // 0al7: PYTHON/driver eval_frame with authored BezTriple keys -> also AnimSC
        // pointer channel so Host samples frame curves without evaluating expression.
        if (!ch.keyTimes.empty() &&
                ch.rnaPath.find("eval_frame") != std::string::npos) {
            ConversionData::AnimPointerChannel ap;
            ap.actionName = std::string(objName ? objName : "") + "_eval_frame";
            ap.nodeName = objName ? objName : "";
            ap.object = obj;
            ap.rnaPath = ch.rnaPath;
            ap.arrayIndex = ch.arrayIndex;
            ap.times = ch.keyTimes;
            ap.values = ch.keyValues;
            conv.animPointerChannels.push_back(std::move(ap));
        }
        conv.driverChannels.push_back(std::move(ch));
    }
}

// Matrix helpers are defined later in this TU (same anonymous namespace).
void BlendIdentityM4(float m[4][4]);
void BlendMulM3(float r[3][3], const float a[3][3], const float b[3][3]);
void BlendMulM4(float r[4][4], const float a[4][4], const float b[4][4]);
void BlendSizeToMat3(float m[3][3], const float size[3]);
void BlendQuatToMat3(float m[3][3], const float q[4]);
void BlendEulXYZToMat3(float m[3][3], const float eul[3]);
void BlendCopyMat4ToAi(aiMatrix4x4 &out, const float m[4][4]);

const Assimp::Blender::Bone *BlendCastBone(const Assimp::Blender::ElemBase *e) {
    using namespace Assimp::Blender;
    if (e == nullptr) {
        return nullptr;
    }
    if (e->dna_type != nullptr && !BlendElemConvertedHullIs(*(e), "Bone")) {
        return nullptr;
    }
    return static_cast<const Bone *>(e);
}

const Assimp::Blender::Object *BlendCastObject(const Assimp::Blender::ElemBase *e) {
    using namespace Assimp::Blender;
    if (e == nullptr) {
        return nullptr;
    }
    if (e->dna_type != nullptr && !BlendElemConvertedHullIs(*(e), "Object")) {
        return nullptr;
    }
    return static_cast<const Object *>(e);
}

std::shared_ptr<Assimp::Blender::Base> BlendCastBasePtr(const std::shared_ptr<Assimp::Blender::ElemBase> &e) {
    using namespace Assimp::Blender;
    std::shared_ptr<Base> cur = std::dynamic_pointer_cast<Base>(e);
    if (!cur) {
        return nullptr;
    }
    if (cur->dna_type != nullptr && !BlendElemConvertedHullIs(*cur, "Base")) {
        return nullptr;
    }
    return cur;
}

/** Parent-relative rest matrix from Bone.arm_mat (armature space). */
void BlendBoneRestLocalM4(const Assimp::Blender::Bone *bone, const Assimp::Blender::Bone *parent,
        float out[4][4]) {
    if (bone == nullptr) {
        BlendIdentityM4(out);
        return;
    }
    if (parent == nullptr) {
        for (unsigned i = 0; i < 4; ++i) {
            for (unsigned j = 0; j < 4; ++j) {
                out[i][j] = bone->arm_mat[i][j];
            }
        }
        return;
    }
    // local = inv(parent.arm_mat) * bone.arm_mat
    aiMatrix4x4 parentAi, boneAi;
    BlendCopyMat4ToAi(parentAi, parent->arm_mat);
    BlendCopyMat4ToAi(boneAi, bone->arm_mat);
    const aiMatrix4x4 localAi = parentAi.Inverse() * boneAi;
    for (unsigned x = 0; x < 4; ++x) {
        for (unsigned y = 0; y < 4; ++y) {
            out[x][y] = localAi[y][x];
        }
    }
}

/** Recursively emit bone aiNodes under an Armature object node. */
void BlendEmitBoneNodeTree(aiNode *parentNode, const Assimp::Blender::Bone *bone,
        const Assimp::Blender::Bone *parentBone, const Assimp::Blender::Object &armObj,
        Assimp::Blender::ConversionData &conv_data, std::vector<aiNode *> &outChildren,
        BlendPtrVisit &bonesSeen) {
    using namespace Assimp::Blender;
    if (bone == nullptr || parentNode == nullptr || !bonesSeen.enter(bone)) {
        return;
    }
    const std::string armName = BlendBoundedString(armObj.id.name + 2, MaxNameLen - 2);
    const std::string boneName = BlendBoundedString(bone->name);
    // Unique Assimp node name: ArmatureObject|BoneName (pose channels target this).
    const std::string nodeName = BlendArmatureBoneNodeName(armName, boneName);
    conv_data.armatureBoneNodeNames[armName][boneName] = nodeName;

    std::unique_ptr<aiNode> node(new aiNode(nodeName));
    float restLocal[4][4];
    BlendBoneRestLocalM4(bone, parentBone, restLocal);
    BlendCopyMat4ToAi(node->mTransformation, restLocal);

    std::vector<aiNode *> childNodes;
    BlendPtrVisit blendVisit4;
    for (std::shared_ptr<ElemBase> cur = bone->childbase.first; cur && blendVisit4.enter(cur.get());) {
        const Bone *child = BlendCastBone(cur.get());
        if (child == nullptr) {
            break;
        }
        BlendEmitBoneNodeTree(node.get(), child, bone, armObj, conv_data, childNodes, bonesSeen);
        cur = child->next;
    }
    if (!childNodes.empty()) {
        node->mNumChildren = static_cast<unsigned int>(childNodes.size());
        node->mChildren = new aiNode *[node->mNumChildren];
        for (unsigned int i = 0; i < node->mNumChildren; ++i) {
            node->mChildren[i] = childNodes[i];
            node->mChildren[i]->mParent = node.get();
        }
    }
    outChildren.push_back(node.release());
}

void BlendAttachArmatureBones(aiNode *armNode, const Assimp::Blender::Object &obj,
        Assimp::Blender::ConversionData &conv_data, std::vector<aiNode *> &boneRoots) {
    using namespace Assimp::Blender;
    if (armNode == nullptr || !obj.data) {
        return;
    }
    if (obj.data->dna_type != nullptr && !BlendElemConvertedHullIs(*(obj.data), "bArmature")) {
        return;
    }
    const bArmature *arm = static_cast<const bArmature *>(obj.data.get());
    BlendPtrVisit bones;
    for (std::shared_ptr<ElemBase> cur = arm->bonebase.first; cur && bones.enter(cur.get());) {
        const Bone *bone = BlendCastBone(cur.get());
        if (bone == nullptr) {
            break;
        }
        BlendEmitBoneNodeTree(armNode, bone, nullptr, obj, conv_data, boneRoots, bones);
        cur = bone->next;
    }
}

/** Prefer legacy Image.packedfile; else first ImagePackedFile in packedfiles. */
const Assimp::Blender::PackedFile *BlendImageGetPacked(const Assimp::Blender::Image *img) {
    using namespace Assimp::Blender;
    if (img == nullptr) {
        return nullptr;
    }
    if (img->packedfile) {
        return img->packedfile.get();
    }
    BlendPtrVisit blendVisit6;
    for (std::shared_ptr<ElemBase> cur = img->packedfiles.first; cur && blendVisit6.enter(cur.get());) {
        const ImagePackedFile *ipf = nullptr;
        if (cur->dna_type == nullptr || BlendElemConvertedHullIs(*(cur), "ImagePackedFile")) {
            ipf = static_cast<const ImagePackedFile *>(cur.get());
        }
        if (ipf == nullptr) {
            break;
        }
        if (ipf->packedfile) {
            return ipf->packedfile.get();
        }
        cur = ipf->next;
    }
    return nullptr;
}

/** Blender relative file paths start with "//". Drop that prefix; unify separators to '/'. */
std::string BlendNormalizeRelativePath(const char *path) {
    if (path == nullptr) {
        return {};
    }
    std::string out(path);
    if (out.size() >= 2 && out[0] == '/' && out[1] == '/') {
        out.erase(0, 2);
    }
    Assimp::Blender::BlendPathUnifySeparators(out);
    return out;
}

/**
 * External Image filepath for Host: resolve DNA // against the owning .blend dir,
 * then rematerialize relative to the host/main .blend directory.
 */
std::string BlendEmitExternalImagePath(const Assimp::Blender::ConversionData &conv, const char *dnaPath) {
    const std::string &host = !conv.hostBlendDirectory.empty() ? conv.hostBlendDirectory : conv.blendDirectory;
    return Assimp::Blender::BlendEmitHostRelativeExternalPath(host, conv.blendDirectory, dnaPath);
}

/** Path for format hint / logging: Image.filepath|name, else ImagePackedFile.filepath, else ID name. */
const char *BlendImageDisplayPath(const Assimp::Blender::Image *img) {
    using namespace Assimp::Blender;
    if (img == nullptr) {
        return "";
    }
    if (img->name[0] != '\0') {
        return img->name;
    }
    BlendPtrVisit blendVisit7;
    for (std::shared_ptr<ElemBase> cur = img->packedfiles.first; cur && blendVisit7.enter(cur.get());) {
        const ImagePackedFile *ipf = nullptr;
        if (cur->dna_type == nullptr || BlendElemConvertedHullIs(*(cur), "ImagePackedFile")) {
            ipf = static_cast<const ImagePackedFile *>(cur.get());
        }
        if (ipf == nullptr) {
            break;
        }
        if (ipf->filepath[0] != '\0') {
            return ipf->filepath;
        }
        cur = ipf->next;
    }
    // Presence: DNA ID name (skip "IM" prefix) when filepath was empty (e.g. generated "gradient").
    if (img->id.name[2] != '\0') {
        return img->id.name + 2;
    }
    return img->name;
}

/**
 * Ensure packed Image bytes are in conv_data.textures (dedupe by Image*).
 * Returns true and writes *outIndex when packed payload was resolved.
 */
bool BlendEnsureEmbeddedPackedTexture(const Assimp::Blender::Image *img,
        Assimp::Blender::ConversionData &conv_data, unsigned int *outIndex) {
    using namespace Assimp::Blender;
    if (img == nullptr) {
        return false;
    }
    const PackedFile *packed = BlendImageGetPacked(img);
    if (packed == nullptr || !packed->data || packed->size <= 0) {
        return false;
    }
    const auto found = conv_data.embeddedImageTexIndex.find(img);
    if (found != conv_data.embeddedImageTexIndex.end()) {
        if (outIndex) {
            *outIndex = found->second;
        }
        return true;
    }
    const unsigned int texIndex = static_cast<unsigned int>(conv_data.textures->size());
    conv_data.embeddedImageTexIndex.emplace(img, texIndex);
    conv_data.textures->push_back(new aiTexture());
    aiTexture *curTex = conv_data.textures->back();
    const char *dispPath = BlendImageDisplayPath(img);
    const size_t pathBound = (img != nullptr && dispPath == img->id.name + 2) ? (MaxNameLen - 2) : MaxNameLen;
    const size_t nlen = BlendStrnlen(dispPath, pathBound);
    const char *s = dispPath + nlen, *e = s;
    while (s >= dispPath && *s != '.') {
        --s;
    }
    curTex->achFormatHint[0] = s + 1 > e ? '\0' : static_cast<char>(::tolower(static_cast<unsigned char>(s[1])));
    curTex->achFormatHint[1] = s + 2 > e ? '\0' : static_cast<char>(::tolower(static_cast<unsigned char>(s[2])));
    curTex->achFormatHint[2] = s + 3 > e ? '\0' : static_cast<char>(::tolower(static_cast<unsigned char>(s[3])));
    curTex->achFormatHint[3] = '\0';
    curTex->mWidth = static_cast<unsigned int>(packed->size);
    uint8_t *ch = new uint8_t[curTex->mWidth];
    conv_data.db.reader->SetCurrentPos(static_cast<size_t>(packed->data->val));
    conv_data.db.reader->CopyAndAdvance(ch, curTex->mWidth);
    curTex->pcData = reinterpret_cast<aiTexel *>(ch);
    if (dispPath[0] != '\0') {
        const std::string filePath = BlendEmitExternalImagePath(conv_data, dispPath);
        if (!filePath.empty()) {
            curTex->mFilename = aiString(filePath);
        }
    }
    ASSIMP_LOG_INFO("Reading embedded texture, original file was ", curTex->mFilename.C_Str());
    if (outIndex) {
        *outIndex = texIndex;
    }
    return true;
}

/** Emit every DNA Image ID block that has authored packed bytes (Presence). */
void BlendEmitAllPackedImages(Assimp::Blender::ConversionData &conv_data,
        std::vector<std::shared_ptr<Assimp::Blender::Image>> &owned) {
    using namespace Assimp::Blender;
    const auto it = conv_data.db.dna.indices.find("Image");
    if (it == conv_data.db.dna.indices.end()) {
        return;
    }
    const Structure &ss = conv_data.db.dna.structures[it->second];
    DNA::FactoryPair builders = conv_data.db.dna.GetBlobToStructureConverter(ss, conv_data.db);
    if (!builders.first || !builders.second) {
        return;
    }
    for (const FileBlockHead &bl : conv_data.db.entries) {
        if (bl.id != "IM" || bl.dna_index != it->second) {
            continue;
        }
        // Reuse ObjectCache when this Image was already converted via materials.
        std::shared_ptr<Image> img;
        conv_data.db.cache(img).get(ss, img, bl.address, 0);
        if (!img) {
            const auto pold = conv_data.db.reader->GetCurrentPos();
            const Pointer prevScope = conv_data.db.active_id_scope;
            conv_data.db.reader->SetCurrentPos(bl.start);
            conv_data.db.active_id_scope = bl.address;
            std::shared_ptr<ElemBase> base = (ss.*builders.first)();
            img = std::static_pointer_cast<Image>(base);
            // Cache before Convert to match ResolvePointer cyclic-safe order.
            conv_data.db.cache(img).set(ss, img, bl.address, 0);
            (ss.*builders.second)(base, conv_data.db);
            BlendElemBindConvertedHull(*base, ss.name.c_str(), ss.name.c_str());
            conv_data.db.active_id_scope = prevScope;
            conv_data.db.reader->SetCurrentPos(pold);
        }
        if (!img) {
            continue;
        }
        owned.push_back(img);
        BlendEnsureEmbeddedPackedTexture(img.get(), conv_data, nullptr);
    }
}

struct BlendNodeGraph;
BlendNodeGraph BlendBuildGraph(const Assimp::Blender::bNodeTree &tree);
enum class BlendShaderNetRoot {
    Material = 0,
    World,
    Light,
    LineStyle
};
rapidjson::Document BlendBuildShaderNetworkJson(const BlendNodeGraph &g, BlendShaderNetRoot rootKind,
        const Assimp::Blender::FileDatabase *db = nullptr, const Assimp::Blender::ConversionData *conv = nullptr);

struct BlendNodeGraph {
    std::vector<const Assimp::Blender::bNode *> nodes;
    std::vector<const Assimp::Blender::bNodeLink *> links;
    std::unordered_map<const void *, const Assimp::Blender::bNodeLink *> linksByTo;
    Assimp::Blender::BlendNodeGraphCache *cache = nullptr;

    void BuildLinkIndex() {
        linksByTo.clear();
        linksByTo.reserve(links.size() * 2);
        for (const Assimp::Blender::bNodeLink *l : links) {
            if (l == nullptr) {
                continue;
            }
            auto remember = [&](const void *key) {
                if (key == nullptr) {
                    return;
                }
                if (linksByTo.find(key) == linksByTo.end()) {
                    linksByTo[key] = l;
                }
            };
            remember(static_cast<const void *>(l->tosock.get()));
            remember(static_cast<const void *>(BlendCastSocket(l->tosock.get())));
        }
    }

    const BlendNodeGraph &Nested(const Assimp::Blender::bNodeTree &gt) const;

    const Assimp::Blender::bNodeLink *FindLinkToSocket(const Assimp::Blender::bNodeSocket &sock) const {
        const auto it = linksByTo.find(static_cast<const void *>(&sock));
        if (it != linksByTo.end()) {
            return it->second;
        }
        return nullptr;
    }

    /** Stack frame while inside a ShaderNodeGroup: host graph owns the instance node. */
    struct GroupWalkFrame {
        const BlendNodeGraph *host = nullptr;
        const Assimp::Blender::bNode *instance = nullptr;
    };

    /** Walk bNodeLink upstream until ShaderNodeTexImage. No filename name-score.
     *  Barriers: BSDF / Material Output / Mix Shader. Group: enter nodetree via
     *  NodeGroupOutput matching fromsock; NodeGroupInput continues on the outer
     *  group instance inputs (host graph).
     *  Mix Color/RGB (Blender ramp_blend): result starts as Color1; Color2 blended by Fac.
     *  Fac~0 -> Color1 only; Fac~1 -> Color2 only; else Color1 first (accumulator base).
     *  Mix never treats Fac as the color/normal source (Fac is a mask only). */
    const Assimp::Blender::bNode *FollowToTexImage(const Assimp::Blender::bNode *n, int depth = 0,
            const Assimp::Blender::bNodeSocket *fromOutputSock = nullptr,
            std::vector<GroupWalkFrame> *groupStack = nullptr) const {
        using namespace Assimp::Blender;
        if (n == nullptr || depth > 24) {
            return nullptr;
        }
        if (BlendNodeIsTexImage(*n)) {
            return n;
        }
        if (BlendNodeIsTexWalkBarrier(*n)) {
            return nullptr;
        }

        auto followLink = [&](const bNodeLink *l) -> const bNode * {
            if (!l) {
                return nullptr;
            }
            const bNodeSocket *outSock = BlendCastSocket(l->fromsock.get());
            return FollowToTexImage(BlendCastNode(l->fromnode.get()), depth + 1, outSock, groupStack);
        };
        auto tryFromSock = [&](const bNodeSocket &sock) -> const bNode * {
            return followLink(FindLinkToSocket(sock));
        };
        auto sockNameHit = [](const bNodeSocket &a, const bNodeSocket &b) -> bool {
            if (BlendSockNameIs(a, b.name) || BlendSockNameIs(b, a.name)) {
                return true;
            }
            if (a.identifier[0] != '\0' && b.identifier[0] != '\0' &&
                    BlendDnaCStrEq(a.identifier, b.identifier)) {
                return true;
            }
            if (a.identifier[0] != '\0' &&
                    (BlendSockNameIs(b, a.identifier) || BlendDnaCStrEq(b.name, a.identifier))) {
                return true;
            }
            if (b.identifier[0] != '\0' &&
                    (BlendSockNameIs(a, b.identifier) || BlendDnaCStrEq(a.name, b.identifier))) {
                return true;
            }
            return false;
        };

        // NodeGroupInput: continue on the enclosing ShaderNodeGroup's matching input.
        if (BlendNodeIsGroupInput(*n)) {
            if (groupStack == nullptr || groupStack->empty() || fromOutputSock == nullptr) {
                return nullptr;
            }
            const GroupWalkFrame frame = groupStack->back();
            if (frame.host == nullptr || frame.instance == nullptr) {
                return nullptr;
            }
            BlendPtrVisit blendVisit8;
            for (std::shared_ptr<ElemBase> cur = frame.instance->inputs.first; cur && blendVisit8.enter(cur.get());) {
                const bNodeSocket *is = BlendCastSocket(cur.get());
                if (is == nullptr) {
                    break;
                }
                if (!sockNameHit(*is, *fromOutputSock)) {
                    cur = is->next;
                    continue;
                }
                const bNodeLink *il = frame.host->FindLinkToSocket(*is);
                if (!il) {
                    return nullptr;
                }
                groupStack->pop_back();
                const bNode *hit = frame.host->FollowToTexImage(BlendCastNode(il->fromnode.get()),
                        depth + 1, BlendCastSocket(il->fromsock.get()), groupStack);
                groupStack->push_back(frame);
                return hit;
            }
            return nullptr;
        }

        // ShaderNodeGroup: resolve inside the group tree from the matching Group Output input.
        if (BlendNodeIsGroup(*n)) {
            const bNodeTree *gt = BlendNodeGroupTree(*n);
            if (gt == nullptr || fromOutputSock == nullptr) {
                return nullptr;
            }
            const BlendNodeGraph &gg = Nested(*gt);
            std::vector<GroupWalkFrame> localStack;
            std::vector<GroupWalkFrame> *st = groupStack ? groupStack : &localStack;
            st->push_back({ this, n });
            auto followInGroup = [&](const bNodeLink *il) -> const bNode * {
                if (!il) {
                    return nullptr;
                }
                return gg.FollowToTexImage(BlendCastNode(il->fromnode.get()), depth + 1,
                        BlendCastSocket(il->fromsock.get()), st);
            };
            for (const bNode *gn : gg.nodes) {
                if (gn == nullptr || !BlendNodeIsGroupOutput(*gn)) {
                    continue;
                }
                BlendPtrVisit blendVisit9;
                for (std::shared_ptr<ElemBase> cur = gn->inputs.first; cur && blendVisit9.enter(cur.get());) {
                    const bNodeSocket *is = BlendCastSocket(cur.get());
                    if (is == nullptr) {
                        break;
                    }
                    if (!sockNameHit(*is, *fromOutputSock)) {
                        cur = is->next;
                        continue;
                    }
                    if (const bNode *hit = followInGroup(gg.FindLinkToSocket(*is))) {
                        st->pop_back();
                        return hit;
                    }
                    cur = is->next;
                }
            }
            // Fallback: linked Group Output inputs, Color/Image before Fac (socket rename safe).
            struct GCand {
                int prio;
                const bNodeLink *link;
            };
            std::vector<GCand> gcands;
            for (const bNode *gn : gg.nodes) {
                if (gn == nullptr || !BlendNodeIsGroupOutput(*gn)) {
                    continue;
                }
                BlendPtrVisit blendVisit10;
                for (std::shared_ptr<ElemBase> cur = gn->inputs.first; cur && blendVisit10.enter(cur.get());) {
                    const bNodeSocket *is = BlendCastSocket(cur.get());
                    if (is == nullptr) {
                        break;
                    }
                    if (const bNodeLink *il = gg.FindLinkToSocket(*is)) {
                        gcands.push_back({ BlendSockTexWalkPriority(*is), il });
                    }
                    cur = is->next;
                }
            }
            std::stable_sort(gcands.begin(), gcands.end(),
                    [](const GCand &a, const GCand &b) { return a.prio > b.prio; });
            for (const GCand &c : gcands) {
                if (const bNode *hit = followInGroup(c.link)) {
                    st->pop_back();
                    return hit;
                }
            }
            st->pop_back();
            return nullptr;
        }

        // MixRGB / ShaderNodeMix: Color1 is ramp_blend accumulator; Color2 is blend-in (Fac).
        // ShaderNodeMix (type 713) exposes parallel A/B/Factor sockets per datatype
        // (Float/Vector/Color/Rotation). Prefer Color (and non-Vector Factor); never keep
        // the last homonym (A_Rotation) or Fac walks miss Image Texture links.
        if (BlendNodeIsMixColor(*n)) {
            const bNodeSocket *sockA = nullptr;
            const bNodeSocket *sockB = nullptr;
            const bNodeSocket *sockFac = nullptr;
            auto mixIdentOk = [](const bNodeSocket &sock, const char *colorTag) -> bool {
                if (sock.identifier[0] == '\0') {
                    return true; // legacy MixRGB: identifier often empty
                }
                if (BlendDnaCStrEq(sock.identifier, sock.name)) {
                    return true;
                }
                return BlendDnaCStrContains(sock.identifier, colorTag);
            };
            BlendPtrVisit blendVisit11;
            for (std::shared_ptr<ElemBase> cur = n->inputs.first; cur && blendVisit11.enter(cur.get());) {
                const bNodeSocket *sock = BlendCastSocket(cur.get());
                if (sock == nullptr) {
                    break;
                }
                if (BlendSockNameIsAny(*sock, { "Color1", "ColorA" }) ||
                        (BlendSockNameIs(*sock, "A") && mixIdentOk(*sock, "Color"))) {
                    sockA = sock;
                } else if (BlendSockNameIsAny(*sock, { "Color2", "ColorB" }) ||
                           (BlendSockNameIs(*sock, "B") && mixIdentOk(*sock, "Color"))) {
                    sockB = sock;
                } else if (BlendSockNameIsAny(*sock, { "Fac", "Factor" }) &&
                           (sock->identifier[0] == '\0' || !BlendDnaCStrContains(sock->identifier, "Vector"))) {
                    sockFac = sock;
                }
                cur = sock->next;
            }
            // Fac from DNA only - never invent 0.5 when default_value is unread.
            // Linked non-constant Fac is a mask: do not use socket default for extremes.
            bool haveFac = false;
            float fac = 0.f;
            bool facLinkedNonConst = false;
            if (sockFac) {
                const bNodeLink *fl = FindLinkToSocket(*sockFac);
                if (fl) {
                    float linked = 0.f;
                    if (ReadConstantFloat(BlendCastNode(fl->fromnode.get()), linked)) {
                        fac = linked;
                        haveFac = true;
                    } else {
                        facLinkedNonConst = true;
                    }
                } else if (BlendReadSocketFloat(*sockFac, fac)) {
                    haveFac = true;
                }
            }
            if (facLinkedNonConst) {
                haveFac = false; // mid path: Color1 accumulator first
            }
            // MixRGB MA_RAMP_BLEND extremes only (custom1 = blend type). ShaderNodeMix
            // custom1 is data_type - never treat as blend; Color1 accumulator first.
            const bool blendMode = BlendNodeIsMixRgbBlendType(*n) && (n->custom1 == 0);
            if (haveFac && blendMode && fac <= 1e-4f) {
                if (sockA) {
                    if (const bNode *hit = tryFromSock(*sockA)) {
                        return hit;
                    }
                }
            } else if (haveFac && blendMode && fac >= 1.f - 1e-4f) {
                if (sockB) {
                    if (const bNode *hit = tryFromSock(*sockB)) {
                        return hit;
                    }
                }
            } else {
                // Mid Fac, unknown Fac, or Multiply/Overlay/...: Color1 first, then Color2.
                if (sockA) {
                    if (const bNode *hit = tryFromSock(*sockA)) {
                        return hit;
                    }
                }
                if (sockB) {
                    if (const bNode *hit = tryFromSock(*sockB)) {
                        return hit;
                    }
                }
            }
            // Do not fall through to Fac / other sockets: Fac is a mask, not the map.
            return nullptr;
        }

        struct Cand {
            int prio;
            const bNodeLink *link;
        };
        std::vector<Cand> cands;
        BlendPtrVisit blendVisit12;
        for (std::shared_ptr<ElemBase> cur = n->inputs.first; cur && blendVisit12.enter(cur.get());) {
            const bNodeSocket *sock = BlendCastSocket(cur.get());
            if (sock == nullptr) {
                break;
            }
            if (const bNodeLink *l = FindLinkToSocket(*sock)) {
                cands.push_back({ BlendSockTexWalkPriority(*sock), l });
            }
            cur = sock->next;
        }
        std::stable_sort(cands.begin(), cands.end(),
                [](const Cand &a, const Cand &b) { return a.prio > b.prio; });

        for (const Cand &c : cands) {
            if (const bNode *hit = followLink(c.link)) {
                return hit;
            }
        }
        return nullptr;
    }

    bool ReadConstantColor(const Assimp::Blender::bNode *n, float out[4], int depth = 0) const {
        using namespace Assimp::Blender;
        if (n == nullptr || depth > 6) {
            return false;
        }
        // Presence: only RGB sockets/nodes are colors. ShaderNodeValue is a float
        // factor - never promote v -> (v,v,v) into an albedo/emission constant
        // (tiger_body Value=-20 became baseColor [-20,-20,-20]).
        if (BlendNodeIsRGB(*n)) {
            // RGB / Combine*: first (and only) output socket carries the color default.
            const bNodeSocket *sock = BlendCastSocket(n->outputs.first.get());
            if (sock != nullptr) {
                return BlendReadSocketColor(*sock, out);
            }
        }
        // Follow linked inputs (same priority as Tex walk) until an RGB node.
        if (!BlendNodeIsTexWalkBarrier(*n) && !BlendNodeIsNormalMap(*n) && !BlendNodeIsBump(*n) &&
                !BlendNodeIsTexImage(*n) && !BlendNodeIsValue(*n)) {
            struct Cand {
                int prio;
                const bNodeLink *link;
            };
            std::vector<Cand> cands;
            BlendPtrVisit blendVisit13;
            for (std::shared_ptr<ElemBase> cur = n->inputs.first; cur && blendVisit13.enter(cur.get());) {
                const bNodeSocket *sock = BlendCastSocket(cur.get());
                if (sock == nullptr) {
                    break;
                }
                if (const bNodeLink *l = FindLinkToSocket(*sock)) {
                    cands.push_back({ BlendSockTexWalkPriority(*sock), l });
                }
                cur = sock->next;
            }
            std::stable_sort(cands.begin(), cands.end(),
                    [](const Cand &a, const Cand &b) { return a.prio > b.prio; });
            for (const Cand &c : cands) {
                if (ReadConstantColor(BlendCastNode(c.link->fromnode.get()), out, depth + 1)) {
                    return true;
                }
            }
        }
        return false;
    }

    bool ReadConstantFloat(const Assimp::Blender::bNode *n, float &out, int depth = 0) const {
        using namespace Assimp::Blender;
        if (n == nullptr || depth > 6) {
            return false;
        }
        if (BlendNodeIsValue(*n)) {
            BlendPtrVisit blendVisit14;
            for (std::shared_ptr<ElemBase> cur = n->outputs.first; cur && blendVisit14.enter(cur.get());) {
                const bNodeSocket *sock = BlendCastSocket(cur.get());
                if (sock == nullptr) {
                    break;
                }
                if (BlendReadSocketFloat(*sock, out)) {
                    return true;
                }
                cur = sock->next;
            }
            return false;
        }
        if (BlendNodeIsRGB(*n)) {
            float tmp[4]{};
            BlendPtrVisit blendVisit15;
            for (std::shared_ptr<ElemBase> cur = n->outputs.first; cur && blendVisit15.enter(cur.get());) {
                const bNodeSocket *sock = BlendCastSocket(cur.get());
                if (sock == nullptr) {
                    break;
                }
                if (BlendReadSocketColor(*sock, tmp)) {
                    out = tmp[0];
                    return true;
                }
                cur = sock->next;
            }
            return false;
        }
        if (!BlendNodeIsTexWalkBarrier(*n) && !BlendNodeIsNormalMap(*n) && !BlendNodeIsBump(*n) &&
                !BlendNodeIsTexImage(*n)) {
            struct Cand {
                int prio;
                const bNodeLink *link;
            };
            std::vector<Cand> cands;
            BlendPtrVisit blendVisit16;
            for (std::shared_ptr<ElemBase> cur = n->inputs.first; cur && blendVisit16.enter(cur.get());) {
                const bNodeSocket *sock = BlendCastSocket(cur.get());
                if (sock == nullptr) {
                    break;
                }
                if (const bNodeLink *l = FindLinkToSocket(*sock)) {
                    cands.push_back({ BlendSockTexWalkPriority(*sock), l });
                }
                cur = sock->next;
            }
            std::stable_sort(cands.begin(), cands.end(),
                    [](const Cand &a, const Cand &b) { return a.prio > b.prio; });
            for (const Cand &c : cands) {
                if (ReadConstantFloat(BlendCastNode(c.link->fromnode.get()), out, depth + 1)) {
                    return true;
                }
            }
        }
        return false;
    }

    int Rank(const Assimp::Blender::bNode &n) const {
        if (BlendNodeIsPrincipled(n)) return 5;
        if (BlendNodeIsGlass(n)) return 4;
        if (BlendNodeIsGlossy(n)) return 3;
        if (BlendNodeIsDiffuse(n)) return 2;
        if (BlendNodeIsEmission(n)) return 1;
        return 0;
    }

    int DetailScore(const Assimp::Blender::bNode &n) const {
        // Prefer the Principled that actually carries authored defaults / maps.
        int score = 0;
        if (!BlendNodeIsPrincipled(n) && !BlendNodeIsGlass(n) && !BlendNodeIsGlossy(n) && !BlendNodeIsDiffuse(n)) {
            return score;
        }
        BlendPtrVisit blendVisit17;
        for (std::shared_ptr<Assimp::Blender::ElemBase> cur = n.inputs.first; cur && blendVisit17.enter(cur.get());) {
            const Assimp::Blender::bNodeSocket *sock = BlendCastSocket(cur.get());
            if (sock == nullptr) {
                break;
            }
            if (FindLinkToSocket(*sock)) {
                score += 3;
            }
            if (BlendSockNameIsAny(*sock, { "Base Color", "BaseColor", "Color" })) {
                float c[4]{};
                if (BlendReadSocketColor(*sock, c)) {
                    score += 5;
                }
            }
            if (BlendSockNameIs(*sock, "Roughness")) {
                float r = 0.f;
                if (BlendReadSocketFloat(*sock, r)) {
                    score += 4;
                }
            }
            cur = sock->next;
        }
        return score;
    }

    const Assimp::Blender::bNode *PickBest(const Assimp::Blender::bNode *a, const Assimp::Blender::bNode *b) const {
        if (a == nullptr) return b;
        if (b == nullptr) return a;
        const int ra = Rank(*a), rb = Rank(*b);
        if (ra != rb) {
            return ra > rb ? a : b;
        }
        const int sa = DetailScore(*a), sb = DetailScore(*b);
        return sa >= sb ? a : b;
    }

    const Assimp::Blender::bNode *ResolveSurface(const Assimp::Blender::bNode *n, bool &sawMix,
            bool *sawAdd = nullptr, int depth = 0) const {
        using namespace Assimp::Blender;
        if (n == nullptr || depth > 10) {
            return nullptr;
        }
        if (BlendNodeIsFlattenable(*n) && !BlendNodeIsEmission(*n)) {
            return n;
        }
        if (BlendNodeIsEmission(*n)) {
            return n;
        }
        if (BlendNodeIsMixShader(*n) || BlendNodeIsAddShader(*n)) {
            if (BlendNodeIsMixShader(*n)) {
                sawMix = true;
            }
            if (BlendNodeIsAddShader(*n) && sawAdd != nullptr) {
                *sawAdd = true;
            }
            const bNode *best = nullptr;
            BlendPtrVisit blendVisit18;
            for (std::shared_ptr<ElemBase> cur = n->inputs.first; cur && blendVisit18.enter(cur.get());) {
                const bNodeSocket *sock = BlendCastSocket(cur.get());
                if (sock == nullptr) {
                    break;
                }
                if (BlendSockNameIsAny(*sock, { "Shader", "Shader_001", "Closure" }) ||
                        BlendSockNameIs(*sock, "Shader")) {
                    const bNodeLink *l = FindLinkToSocket(*sock);
                    if (l) {
                        best = PickBest(best,
                                ResolveSurface(BlendCastNode(l->fromnode.get()), sawMix, sawAdd, depth + 1));
                    }
                }
                // Mix/Add Shader inputs are often just named "Shader" twice - take every linked input.
                const bNodeLink *l = FindLinkToSocket(*sock);
                if (l && !BlendSockNameIs(*sock, "Fac")) {
                    best = PickBest(best,
                            ResolveSurface(BlendCastNode(l->fromnode.get()), sawMix, sawAdd, depth + 1));
                }
                cur = sock->next;
            }
            return best;
        }
        return nullptr;
    }

    /** Walk Mix/Add chains and collect every Emission leaf (Presence merge later). */
    void CollectEmissionLeaves(const Assimp::Blender::bNode *n,
            std::vector<const Assimp::Blender::bNode *> &out, int depth = 0) const {
        using namespace Assimp::Blender;
        if (n == nullptr || depth > 10) {
            return;
        }
        if (BlendNodeIsEmission(*n)) {
            out.push_back(n);
            return;
        }
        if (!BlendNodeIsMixShader(*n) && !BlendNodeIsAddShader(*n)) {
            return;
        }
        BlendPtrVisit blendVisit19;
        for (std::shared_ptr<ElemBase> cur = n->inputs.first; cur && blendVisit19.enter(cur.get());) {
            const bNodeSocket *sock = BlendCastSocket(cur.get());
            if (sock == nullptr) {
                break;
            }
            const bNodeLink *l = FindLinkToSocket(*sock);
            if (l && !BlendSockNameIs(*sock, "Fac")) {
                CollectEmissionLeaves(BlendCastNode(l->fromnode.get()), out, depth + 1);
            }
            cur = sock->next;
        }
    }
};

BlendNodeGraph BlendBuildGraph(const Assimp::Blender::bNodeTree &tree) {
    using namespace Assimp::Blender;
    BlendNodeGraph g;
    BlendPtrVisit blendVisit20;
    for (std::shared_ptr<ElemBase> cur = tree.nodes.first; cur && blendVisit20.enter(cur.get());) {
        const bNode *n = BlendCastNode(cur.get());
        if (n == nullptr) {
            break;
        }
        g.nodes.push_back(n);
        cur = n->next;
    }
    BlendPtrVisit blendVisit21;
    for (std::shared_ptr<ElemBase> cur = tree.links.first; cur && blendVisit21.enter(cur.get());) {
        const bNodeLink *l = BlendCastLink(cur.get());
        if (l == nullptr) {
            break;
        }
        g.links.push_back(l);
        cur = l->next;
    }
    g.BuildLinkIndex();
    return g;
}

} // namespace

namespace Assimp {
namespace Blender {
struct BlendNodeGraphCache {
    std::vector<std::unique_ptr<BlendNodeGraph>> graphs;
    std::unordered_map<const bNodeTree *, size_t> byTree;
};
} // namespace Blender
} // namespace Assimp

namespace {

const BlendNodeGraph &BlendGraphCacheGet(Assimp::Blender::BlendNodeGraphCache &cache,
        const Assimp::Blender::bNodeTree &tree) {
    auto it = cache.byTree.find(&tree);
    if (it != cache.byTree.end()) {
        return *cache.graphs[it->second];
    }
    auto g = std::make_unique<BlendNodeGraph>(BlendBuildGraph(tree));
    g->cache = &cache;
    const size_t idx = cache.graphs.size();
    cache.byTree[&tree] = idx;
    cache.graphs.push_back(std::move(g));
    return *cache.graphs[idx];
}

const BlendNodeGraph &BlendGraphCacheGet(Assimp::Blender::ConversionData &conv,
        const Assimp::Blender::bNodeTree &tree) {
    if (!conv.nodeGraphs) {
        conv.nodeGraphs = std::make_shared<Assimp::Blender::BlendNodeGraphCache>();
    }
    return BlendGraphCacheGet(*conv.nodeGraphs, tree);
}

const BlendNodeGraph &BlendNodeGraph::Nested(const Assimp::Blender::bNodeTree &gt) const {
    if (cache == nullptr) {
        throw DeadlyImportError("BLEND node graph cache unbound");
    }
    return BlendGraphCacheGet(*cache, gt);
}

/** Follow Image Texture Vector input to ShaderNodeUVMap.uv_map (empty = active/TexCoord).
 *  TexImage often lives inside a ShaderNodeGroup - resolve against the graph that owns
 *  the node's Vector link (outer material graph alone misses inner links). */
void BlendResolveTexImageUvName(const BlendNodeGraph &g, const Assimp::Blender::bNode &texNode, char uvname[64]) {
    using namespace Assimp::Blender;
    BlendCopyUvName(uvname, nullptr);
    if (!BlendNodeIsTexImage(texNode)) {
        return;
    }

    auto graphHasNode = [](const BlendNodeGraph &gg, const bNode &node) -> bool {
        for (const bNode *n : gg.nodes) {
            if (n == &node) {
                return true;
            }
        }
        return false;
    };

    auto resolveInGraph = [&](const BlendNodeGraph &gg) -> bool {
        if (!graphHasNode(gg, texNode)) {
            return false;
        }
        BlendPtrVisit blendVisit22;
        for (std::shared_ptr<ElemBase> cur = texNode.inputs.first; cur && blendVisit22.enter(cur.get());) {
            const bNodeSocket *sock = BlendCastSocket(cur.get());
            if (sock == nullptr) {
                break;
            }
            if (!BlendSockNameIsAny(*sock, { "Vector", "Vector2" })) {
                cur = sock->next;
                continue;
            }
            const bNodeLink *l = gg.FindLinkToSocket(*sock);
            if (l == nullptr) {
                // Unlinked Vector = Blender active/render UV (empty name).
                return true;
            }
            const bNode *src = BlendCastNode(l->fromnode.get());
            for (int depth = 0; src != nullptr && depth < 12; ++depth) {
                if (BlendNodeIsUVMap(*src)) {
                    if (src->storage && src->storage->dna_type != nullptr &&
                            BlendElemConvertedHullIs(*(src->storage), "NodeShaderUVMap")) {
                        const auto *st = static_cast<const NodeShaderUVMap *>(src->storage.get());
                        BlendCopyUvName(uvname, st->uv_map);
                    }
                    return true;
                }
                if (BlendNodeIsTexCoord(*src)) {
                    return true; // empty name -> active/render
                }
                const bool passthroughVec =
                        (src->idname[0] != '\0' &&
                                (BlendDnaCStrEq(src->idname, "NodeReroute") ||
                                        BlendDnaCStrEq(src->idname, "ShaderNodeMapping") ||
                                        BlendDnaCStrEq(src->idname, "ShaderNodeVectorMath") ||
                                        BlendDnaCStrEq(src->idname, "ShaderNodeVectorTransform")));
                if (!passthroughVec) {
                    break;
                }
                const bNodeLink *rl = nullptr;
                BlendPtrVisit blendVisit23;
                for (std::shared_ptr<ElemBase> ic = src->inputs.first; ic && blendVisit23.enter(ic.get());) {
                    const bNodeSocket *is = BlendCastSocket(ic.get());
                    if (is == nullptr) {
                        break;
                    }
                    if (BlendDnaCStrEq(src->idname, "ShaderNodeMapping") &&
                            !BlendSockNameIsAny(*is, { "Vector", "Vector2" })) {
                        ic = is->next;
                        continue;
                    }
                    if (BlendDnaCStrEq(src->idname, "ShaderNodeVectorMath") &&
                            !BlendSockNameIsAny(*is, { "Vector", "Vector2", "A" })) {
                        ic = is->next;
                        continue;
                    }
                    rl = gg.FindLinkToSocket(*is);
                    if (rl) {
                        break;
                    }
                    ic = is->next;
                }
                src = rl ? BlendCastNode(rl->fromnode.get()) : nullptr;
            }
            return true;
        }
        return true; // tex in graph, no Vector socket
    };

    if (resolveInGraph(g)) {
        return;
    }

    // Nested ShaderNodeGroup trees (Image Tex inside group).
    std::function<bool(const BlendNodeGraph &, int)> walkGroups;
    walkGroups = [&](const BlendNodeGraph &gg, int depth) -> bool {
        if (depth > 8) {
            return false;
        }
        for (const bNode *n : gg.nodes) {
            if (n == nullptr || !BlendNodeIsGroup(*n)) {
                continue;
            }
            const bNodeTree *gt = BlendNodeGroupTree(*n);
            if (gt == nullptr) {
                continue;
            }
            const BlendNodeGraph &sub = gg.Nested(*gt);
            if (resolveInGraph(sub)) {
                return true;
            }
            if (walkGroups(sub, depth + 1)) {
                return true;
            }
        }
        return false;
    };
    walkGroups(g, 0);
}

/** Follow TexImage Vector through Mapping -> Presence ofs/scale/rot (no invent). */
void BlendResolveTexImageUvTrafo(const BlendNodeGraph &g, const Assimp::Blender::bNode &texNode, BlendTexMap &out) {
    using namespace Assimp::Blender;
    out.hasUvTrafo = false;
    if (!BlendNodeIsTexImage(texNode)) {
        return;
    }
    auto graphHasNode = [](const BlendNodeGraph &gg, const bNode &node) -> bool {
        for (const bNode *n : gg.nodes) {
            if (n == &node) {
                return true;
            }
        }
        return false;
    };
    auto readMapping = [&](const BlendNodeGraph &gg, const bNode &mapNode) -> bool {
        if (!BlendNodeIsMapping(mapNode)) {
            return false;
        }
        float loc[3] = { 0, 0, 0 };
        float rot[3] = { 0, 0, 0 };
        float scl[3] = { 1, 1, 1 };
        bool gotLoc = false, gotRot = false, gotScl = false;
        BlendPtrVisit blendVisit24;
        for (std::shared_ptr<ElemBase> cur = mapNode.inputs.first; cur && blendVisit24.enter(cur.get());) {
            const bNodeSocket *sock = BlendCastSocket(cur.get());
            if (sock == nullptr) {
                break;
            }
            if (gg.FindLinkToSocket(*sock) == nullptr) {
                float vec[3] = { 0, 0, 0 };
                if (BlendReadSocketVector(*sock, vec)) {
                    if (BlendSockNameIsAny(*sock, { "Location" })) {
                        loc[0] = vec[0];
                        loc[1] = vec[1];
                        loc[2] = vec[2];
                        gotLoc = true;
                    } else if (BlendSockNameIsAny(*sock, { "Rotation" })) {
                        rot[0] = vec[0];
                        rot[1] = vec[1];
                        rot[2] = vec[2];
                        gotRot = true;
                    } else if (BlendSockNameIsAny(*sock, { "Scale" })) {
                        scl[0] = vec[0];
                        scl[1] = vec[1];
                        scl[2] = vec[2];
                        gotScl = true;
                    }
                }
            }
            cur = sock->next;
        }
        // Pre-2.81 TexMapping storage when sockets had no readable defaults.
        if ((!gotLoc || !gotRot || !gotScl) && mapNode.storage && mapNode.storage->dna_type &&
                BlendElemConvertedHullIs(*(mapNode.storage), "TexMapping")) {
            const auto *tm = static_cast<const TexMapping *>(mapNode.storage.get());
            if (!gotLoc) {
                loc[0] = tm->loc[0];
                loc[1] = tm->loc[1];
                loc[2] = tm->loc[2];
                gotLoc = true;
            }
            if (!gotRot) {
                rot[0] = tm->rot[0];
                rot[1] = tm->rot[1];
                rot[2] = tm->rot[2];
                gotRot = true;
            }
            if (!gotScl) {
                scl[0] = tm->size[0];
                scl[1] = tm->size[1];
                scl[2] = tm->size[2];
                gotScl = true;
            }
        }
        if (!gotLoc && !gotRot && !gotScl) {
            return false;
        }
        out.uvOfs[0] = loc[0];
        out.uvOfs[1] = loc[1];
        out.uvScale[0] = scl[0];
        out.uvScale[1] = scl[1];
        // UV plane: Blender Mapping Rotation Z drives 2D UV rotate (radians).
        out.uvRot = rot[2];
        out.hasUvTrafo = true;
        return true;
    };
    auto resolveInGraph = [&](const BlendNodeGraph &gg) -> bool {
        if (!graphHasNode(gg, texNode)) {
            return false;
        }
        BlendPtrVisit blendVisit25;
        for (std::shared_ptr<ElemBase> cur = texNode.inputs.first; cur && blendVisit25.enter(cur.get());) {
            const bNodeSocket *sock = BlendCastSocket(cur.get());
            if (sock == nullptr) {
                break;
            }
            if (!BlendSockNameIsAny(*sock, { "Vector", "Vector2" })) {
                cur = sock->next;
                continue;
            }
            const bNodeLink *l = gg.FindLinkToSocket(*sock);
            if (l == nullptr) {
                return false;
            }
            const bNode *src = BlendCastNode(l->fromnode.get());
            for (int depth = 0; src != nullptr && depth < 12; ++depth) {
                if (BlendNodeIsMapping(*src)) {
                    return readMapping(gg, *src);
                }
                const bool passthrough =
                        (src->idname[0] != '\0' &&
                                (BlendDnaCStrEq(src->idname, "NodeReroute") ||
                                        BlendDnaCStrEq(src->idname, "ShaderNodeVectorMath") ||
                                        BlendDnaCStrEq(src->idname, "ShaderNodeVectorTransform")));
                if (!passthrough) {
                    break;
                }
                const bNodeLink *rl = nullptr;
                BlendPtrVisit blendVisit26;
                for (std::shared_ptr<ElemBase> ic = src->inputs.first; ic && blendVisit26.enter(ic.get());) {
                    const bNodeSocket *is = BlendCastSocket(ic.get());
                    if (is == nullptr) {
                        break;
                    }
                    rl = gg.FindLinkToSocket(*is);
                    if (rl) {
                        break;
                    }
                    ic = is->next;
                }
                src = rl ? BlendCastNode(rl->fromnode.get()) : nullptr;
            }
            return false;
        }
        return false;
    };
    if (resolveInGraph(g)) {
        return;
    }
    std::function<bool(const BlendNodeGraph &, int)> walkGroups;
    walkGroups = [&](const BlendNodeGraph &gg, int depth) -> bool {
        if (depth > 8) {
            return false;
        }
        for (const bNode *n : gg.nodes) {
            if (n == nullptr || !BlendNodeIsGroup(*n)) {
                continue;
            }
            const bNodeTree *gt = BlendNodeGroupTree(*n);
            if (gt == nullptr) {
                continue;
            }
            const BlendNodeGraph &sub = gg.Nested(*gt);
            if (resolveInGraph(sub)) {
                return true;
            }
            if (walkGroups(sub, depth + 1)) {
                return true;
            }
        }
        return false;
    };
    walkGroups(g, 0);
}

void BlendFillTexMap(const BlendNodeGraph &g, const Assimp::Blender::bNode *texNode, BlendTexMap &out) {
    out.img = nullptr;
    out.hasUvTrafo = false;
    BlendCopyUvName(out.uvname, nullptr);
    if (texNode == nullptr) {
        return;
    }
    out.img = BlendNodeImage(*texNode);
    if (out.img) {
        BlendResolveTexImageUvName(g, *texNode, out.uvname);
        BlendResolveTexImageUvTrafo(g, *texNode, out);
    }
}

// Returns true if a numeric/color factor was resolved (typed default_value or linked constant).
// Texture maps alone do not count as a factor (mapOut may still be set).
bool BlendReadLinkedOrDefaultFloat(const BlendNodeGraph &g, const Assimp::Blender::bNodeSocket &sock,
        float &out, BlendTexMap *mapOut) {
    using namespace Assimp::Blender;
    bool got = BlendReadSocketFloat(sock, out);
    const bNodeLink *l = g.FindLinkToSocket(sock);
    if (!l) {
        return got;
    }
    const bNode *src = BlendCastNode(l->fromnode.get());
    const bNode *tex = g.FollowToTexImage(src, 0, BlendCastSocket(l->fromsock.get()));
    if (tex && mapOut) {
        BlendFillTexMap(g, tex, *mapOut);
    }
    float linked = out;
    if (g.ReadConstantFloat(src, linked)) {
        out = linked;
        return true;
    }
    // Linked: unused socket default_value is not authored for this input.
    return false;
}

bool BlendReadLinkedOrDefaultColor(const BlendNodeGraph &g, const Assimp::Blender::bNodeSocket &sock,
        float out[4], BlendTexMap *mapOut) {
    using namespace Assimp::Blender;
    bool got = BlendReadSocketColor(sock, out);
    const bNodeLink *l = g.FindLinkToSocket(sock);
    if (!l) {
        return got;
    }
    const bNode *src = BlendCastNode(l->fromnode.get());
    const bNode *tex = g.FollowToTexImage(src, 0, BlendCastSocket(l->fromsock.get()));
    if (tex && mapOut) {
        BlendFillTexMap(g, tex, *mapOut);
    }
    float linked[4] = { out[0], out[1], out[2], out[3] };
    if (g.ReadConstantColor(src, linked)) {
        out[0] = linked[0];
        out[1] = linked[1];
        out[2] = linked[2];
        out[3] = linked[3];
        return true;
    }
    // Linked: do not treat the dormant Base Color default as albedo (map may
    // still be set). Never invent a constant; never promote ShaderNodeValue.
    return false;
}

BlendShaderFlat BlendFlattenFromNode(const BlendNodeGraph &g, const Assimp::Blender::bNode &node,
        const Assimp::Blender::FileDatabase *db = nullptr) {
    BlendShaderFlat flat;
    using namespace Assimp::Blender;

    auto foreachInput = [&](const auto &fn) {
        BlendPtrVisit blendVisit27;
        for (std::shared_ptr<ElemBase> cur = node.inputs.first; cur && blendVisit27.enter(cur.get());) {
            const bNodeSocket *sock = BlendCastSocket(cur.get());
            if (sock == nullptr) {
                break;
            }
            fn(*sock);
            cur = sock->next;
        }
    };

    auto finish = [&]() {
        // Node recognized only counts as flatten success if we resolved something real.
        flat.ok = flat.HasAnyFactor();
        return flat;
    };

    auto readRoughness = [&](const bNodeSocket &sock, float &out, BlendTexMap *mapOut) -> bool {
        if (!BlendReadLinkedOrDefaultFloat(g, sock, out, mapOut)) {
            return false;
        }
        out = BlendRoughnessDnaToRna(out, node, db);
        return true;
    };

    if (BlendNodeIsPrincipled(node)) {
        flat.output = "Principled BSDF";
        foreachInput([&](const bNodeSocket &sock) {
            if (BlendSockNameIsAny(sock, { "Base Color", "BaseColor" })) {
                if (BlendReadLinkedOrDefaultColor(g, sock, flat.baseColor, &flat.mapBaseColor)) {
                    flat.hasBaseColor = true;
                }
            } else if (BlendSockNameIs(sock, "Metallic")) {
                if (BlendReadLinkedOrDefaultFloat(g, sock, flat.metallic, &flat.mapMetallic)) {
                    flat.hasMetallic = true;
                }
            } else if (BlendSockNameIs(sock, "Roughness")) {
                // R1: DNA default_value Presence even when linked (Host inventory /
                // bakery). Linked non-constant still sets mapRoughness when a
                // TexImage resolves; HostEval owns procedural links.
                float dna = 0.f;
                const bool gotDna = BlendReadSocketFloat(sock, dna);
                if (BlendReadLinkedOrDefaultFloat(g, sock, flat.roughness, &flat.mapRoughness)) {
                    flat.hasRoughness = true;
                } else if (gotDna) {
                    flat.roughness = BlendRoughnessDnaToRna(dna, node, db);
                    flat.hasRoughness = true;
                }
            } else if (BlendSockNameIs(sock, "IOR")) {
                if (BlendReadSocketFloat(sock, flat.ior)) {
                    flat.hasIor = true;
                }
            } else if (BlendSockNameIs(sock, "Alpha")) {
                if (BlendReadSocketFloat(sock, flat.alpha)) {
                    flat.hasAlpha = true;
                }
            } else if (BlendSockNameIsAny(sock, { "Transmission", "Transmission Weight" })) {
                if (BlendReadSocketFloat(sock, flat.transmission)) {
                    flat.hasTransmission = true;
                }
            } else if (BlendSockNameIsAny(sock, { "Coat Weight", "Coat", "Clearcoat" })) {
                // Linked constants: Blender keeps link (IOR approx); only unlinked
                // Clearcoat default gets versioning_400 *= 0.25 (see BlendPrincipledCoatDnaToRna).
                if (BlendReadLinkedOrDefaultFloat(g, sock, flat.coatWeight, nullptr)) {
                    if (g.FindLinkToSocket(sock) == nullptr) {
                        flat.coatWeight = BlendPrincipledCoatDnaToRna(flat.coatWeight, sock, node, db);
                    }
                    flat.hasCoatWeight = true;
                }
            } else if (BlendSockNameIsAny(sock, { "Coat Roughness", "Clearcoat Roughness" })) {
                if (BlendReadLinkedOrDefaultFloat(g, sock, flat.coatRoughness, nullptr)) {
                    flat.hasCoatRoughness = true;
                }
            } else if (BlendSockNameIsAny(sock, { "Emission Color", "Emission" })) {
                float tmp[4]{};
                if (BlendReadLinkedOrDefaultColor(g, sock, tmp, &flat.mapEmission)) {
                    flat.emissionColor[0] = tmp[0];
                    flat.emissionColor[1] = tmp[1];
                    flat.emissionColor[2] = tmp[2];
                    flat.hasEmissionColor = true;
                }
            } else if (BlendSockNameIs(sock, "Emission Strength")) {
                if (BlendReadSocketFloat(sock, flat.emissionStrength)) {
                    flat.hasEmissionStrength = true;
                }
            } else if (BlendSockNameIsAny(sock, { "Specular", "Specular IOR Level" })) {
                // Factor only. Linked ColorRamp/Image chains stay HostEval (network).
                float v = 0.f;
                if (BlendReadLinkedOrDefaultFloat(g, sock, v, nullptr)) {
                    flat.specular = v;
                    flat.hasSpecular = true;
                }
            } else if (BlendSockNameIs(sock, "Normal")) {
                const bNodeLink *l = g.FindLinkToSocket(sock);
                if (l) {
                    const bNode *src = BlendCastNode(l->fromnode.get());
                    const bNode *tex = g.FollowToTexImage(src, 0, BlendCastSocket(l->fromsock.get()));
                    if (tex) {
                        BlendFillTexMap(g, tex, flat.mapNormal);
                    }
                }
            }
        });
        return finish();
    }

    if (BlendNodeIsGlass(node)) {
        flat.output = "Glass BSDF";
        // Node-type fixed: Glass BSDF is refractive (blender ShaderNodeBsdfGlass).
        flat.transmission = 1.f;
        flat.hasTransmission = true;
        flat.metallic = 0.f;
        flat.hasMetallic = true;
        foreachInput([&](const bNodeSocket &sock) {
            if (BlendSockNameIs(sock, "Color")) {
                if (BlendReadLinkedOrDefaultColor(g, sock, flat.baseColor, &flat.mapBaseColor)) {
                    flat.hasBaseColor = true;
                }
            } else if (BlendSockNameIs(sock, "Roughness")) {
                if (readRoughness(sock, flat.roughness, &flat.mapRoughness)) {
                    flat.hasRoughness = true;
                }
            } else if (BlendSockNameIs(sock, "IOR")) {
                if (BlendReadSocketFloat(sock, flat.ior)) {
                    flat.hasIor = true;
                }
            }
        });
        return finish();
    }

    if (BlendNodeIsGlossy(node)) {
        flat.output = "Glossy BSDF";
        // Node-type fixed: Glossy BSDF is a metallic-like specular lobe.
        flat.metallic = 1.f;
        flat.hasMetallic = true;
        flat.transmission = 0.f;
        flat.hasTransmission = true;
        foreachInput([&](const bNodeSocket &sock) {
            if (BlendSockNameIs(sock, "Color")) {
                if (BlendReadLinkedOrDefaultColor(g, sock, flat.baseColor, &flat.mapBaseColor)) {
                    flat.hasBaseColor = true;
                }
            } else if (BlendSockNameIs(sock, "Roughness")) {
                // 0al15: DNA squared → RNA perceptual when file needs versioning_280.
                if (readRoughness(sock, flat.roughness, &flat.mapRoughness)) {
                    flat.hasRoughness = true;
                }
            }
        });
        return finish();
    }

    if (BlendNodeIsDiffuse(node)) {
        flat.output = "Diffuse BSDF";
        flat.metallic = 0.f;
        flat.hasMetallic = true;
        flat.transmission = 0.f;
        flat.hasTransmission = true;
        foreachInput([&](const bNodeSocket &sock) {
            if (BlendSockNameIs(sock, "Color")) {
                if (BlendReadLinkedOrDefaultColor(g, sock, flat.baseColor, &flat.mapBaseColor)) {
                    flat.hasBaseColor = true;
                }
            } else if (BlendSockNameIs(sock, "Roughness")) {
                if (BlendReadLinkedOrDefaultFloat(g, sock, flat.roughness, &flat.mapRoughness)) {
                    flat.hasRoughness = true;
                }
            }
        });
        return finish();
    }

    if (BlendNodeIsEmission(node)) {
        flat.output = "Emission";
        foreachInput([&](const bNodeSocket &sock) {
            if (BlendSockNameIs(sock, "Color")) {
                float tmp[4]{};
                const bNodeLink *l = g.FindLinkToSocket(sock);
                if (l) {
                    // Linked: only Image Tex or constant nodes count (no invent from unread Brick/Ramp).
                    const bNode *src = BlendCastNode(l->fromnode.get());
                    const bNode *tex = g.FollowToTexImage(src, 0, BlendCastSocket(l->fromsock.get()));
                    if (tex) {
                        BlendFillTexMap(g, tex, flat.mapEmission);
                    }
                    if (g.ReadConstantColor(src, tmp)) {
                        flat.baseColor[0] = flat.emissionColor[0] = tmp[0];
                        flat.baseColor[1] = flat.emissionColor[1] = tmp[1];
                        flat.baseColor[2] = flat.emissionColor[2] = tmp[2];
                        flat.baseColor[3] = tmp[3];
                        flat.hasBaseColor = true;
                        flat.hasEmissionColor = true;
                    } else if (flat.mapEmission) {
                        // Image-backed emission: no constant color key.
                        flat.mapBaseColor = flat.mapEmission;
                    }
                } else if (BlendReadSocketColor(sock, tmp)) {
                    flat.baseColor[0] = flat.emissionColor[0] = tmp[0];
                    flat.baseColor[1] = flat.emissionColor[1] = tmp[1];
                    flat.baseColor[2] = flat.emissionColor[2] = tmp[2];
                    flat.baseColor[3] = tmp[3];
                    flat.hasBaseColor = true;
                    flat.hasEmissionColor = true;
                }
                if (flat.mapEmission && !flat.hasBaseColor) {
                    // Splash / toon Emission surfaces: same Image is the visible albedo.
                    flat.mapBaseColor = flat.mapEmission;
                }
            } else if (BlendSockNameIs(sock, "Strength")) {
                // Strength default is authored when unlinked; linked unread procedural => omit.
                if (!g.FindLinkToSocket(sock)) {
                    if (BlendReadSocketFloat(sock, flat.emissionStrength)) {
                        flat.hasEmissionStrength = true;
                    }
                } else {
                    float linked = 0.f;
                    const bNodeLink *l = g.FindLinkToSocket(sock);
                    const bNode *src = l ? BlendCastNode(l->fromnode.get()) : nullptr;
                    if (src && g.ReadConstantFloat(src, linked)) {
                        flat.emissionStrength = linked;
                        flat.hasEmissionStrength = true;
                    }
                }
            }
        });
        return finish();
    }

    return flat;
}

BlendShaderFlat BlendFlattenMaterialNodes(const Assimp::Blender::Material &mat, const BlendNodeGraph &g,
        const Assimp::Blender::FileDatabase *db = nullptr) {
    using namespace Assimp::Blender;
    BlendShaderFlat flat;
    if (!mat.nodetree) {
        return flat;
    }

    const bNode *outputNode = nullptr;
    for (const bNode *n : g.nodes) {
        if (BlendNodeIsOutput(*n)) {
            outputNode = n;
            break;
        }
    }

    bool sawMix = false;
    bool sawAdd = false;
    const bNode *surfaceRoot = nullptr;
    const bNode *chosen = nullptr;
    if (outputNode != nullptr) {
        BlendPtrVisit blendVisit28;
        for (std::shared_ptr<ElemBase> cur = outputNode->inputs.first; cur && blendVisit28.enter(cur.get());) {
            const bNodeSocket *sock = BlendCastSocket(cur.get());
            if (sock == nullptr) {
                break;
            }
            if (BlendSockNameIsAny(*sock, { "Surface", "Displacement", "Volume" })) {
                if (BlendSockNameIs(*sock, "Surface") || BlendSockNameIs(*sock, "surface")) {
                    const bNodeLink *l = g.FindLinkToSocket(*sock);
                    if (l) {
                        surfaceRoot = BlendCastNode(l->fromnode.get());
                        chosen = g.ResolveSurface(surfaceRoot, sawMix, &sawAdd);
                    }
                }
            }
            cur = sock->next;
        }
        // Fallback: any link into the output node.
        if (chosen == nullptr) {
            for (const bNodeLink *l : g.links) {
                if (BlendCastNode(l->tonode.get()) == outputNode) {
                    surfaceRoot = BlendCastNode(l->fromnode.get());
                    chosen = g.ResolveSurface(surfaceRoot, sawMix, &sawAdd);
                    if (chosen) {
                        break;
                    }
                }
            }
        }
    }

    if (chosen == nullptr) {
        for (const bNode *n : g.nodes) {
            chosen = g.PickBest(chosen, BlendNodeIsFlattenable(*n) ? n : nullptr);
        }
    }

    if (chosen != nullptr) {
        flat = BlendFlattenFromNode(g, *chosen, db);
        flat.mixedGraph = sawMix;
        flat.addShader = sawAdd;
    }

    // C7 Phase 1: Presence-merge Emission siblings under Add/Mix (constants / Image only).
    // Emission leaf wins over Principled socket defaults (do not keep invent-black Emission Color).
    if (surfaceRoot != nullptr) {
        std::vector<const bNode *> emitLeaves;
        g.CollectEmissionLeaves(surfaceRoot, emitLeaves);
        for (const bNode *en : emitLeaves) {
            if (en == nullptr || en == chosen) {
                continue;
            }
            const BlendShaderFlat emitFlat = BlendFlattenFromNode(g, *en, db);
            bool merged = false;
            if (emitFlat.hasEmissionColor) {
                flat.emissionColor[0] = emitFlat.emissionColor[0];
                flat.emissionColor[1] = emitFlat.emissionColor[1];
                flat.emissionColor[2] = emitFlat.emissionColor[2];
                flat.hasEmissionColor = true;
                merged = true;
            } else if (emitFlat.mapEmission || emitFlat.hasEmissionStrength) {
                // Procedural Color link unread: drop Principled default emissionColor key.
                flat.hasEmissionColor = false;
                flat.emissionColor[0] = flat.emissionColor[1] = flat.emissionColor[2] = 0.f;
            }
            if (emitFlat.hasEmissionStrength) {
                flat.emissionStrength = emitFlat.emissionStrength;
                flat.hasEmissionStrength = true;
                merged = true;
            }
            if (emitFlat.mapEmission) {
                flat.mapEmission = emitFlat.mapEmission;
                merged = true;
            }
            if (merged || emitFlat.hasEmissionStrength || emitFlat.mapEmission) {
                flat.ok = true;
                flat.addShader = true;
            }
        }
    }

    // Principled Volume on Material Output Volume socket (Water Caustics Material.002).
    if (outputNode != nullptr) {
        BlendPtrVisit blendVisit29;
        for (std::shared_ptr<ElemBase> cur = outputNode->inputs.first; cur && blendVisit29.enter(cur.get());) {
            const bNodeSocket *sock = BlendCastSocket(cur.get());
            if (sock == nullptr) {
                break;
            }
            if (BlendSockNameIs(*sock, "Volume") || BlendSockNameIs(*sock, "volume")) {
                const bNodeLink *l = g.FindLinkToSocket(*sock);
                const bNode *vn = l ? BlendCastNode(l->fromnode.get()) : nullptr;
                if (vn != nullptr &&
                        ((vn->idname[0] != '\0' && BlendDnaCStrEq(vn->idname, "NodeReroute")) ||
                                vn->type == kSH_NODE_REROUTE)) {
                    for (const bNodeLink *rl : g.links) {
                        if (BlendCastNode(rl->tonode.get()) == vn) {
                            vn = BlendCastNode(rl->fromnode.get());
                            break;
                        }
                    }
                }
                if (vn != nullptr && BlendNodeIsVolumePrincipled(*vn)) {
                    flat.ok = true;
                    if (flat.output == nullptr) {
                        flat.output = "Principled Volume";
                    }
                    BlendPtrVisit blendVisit30;
                    for (std::shared_ptr<ElemBase> sc = vn->inputs.first; sc && blendVisit30.enter(sc.get());) {
                        const bNodeSocket *vs = BlendCastSocket(sc.get());
                        if (vs == nullptr) {
                            break;
                        }
                        const bool linked = (g.FindLinkToSocket(*vs) != nullptr);
                        if (BlendSockNameIs(*vs, "Color") || BlendSockNameIs(*vs, "color")) {
                            if (!linked) {
                                float rgba[4] = { 0, 0, 0, 0 };
                                if (BlendReadSocketColor(*vs, rgba)) {
                                    flat.hasVolumeColor = true;
                                    flat.volumeColor[0] = rgba[0];
                                    flat.volumeColor[1] = rgba[1];
                                    flat.volumeColor[2] = rgba[2];
                                    flat.volumeColor[3] = rgba[3];
                                }
                            }
                        } else if (BlendSockNameIs(*vs, "Density") || BlendSockNameIs(*vs, "density")) {
                            // Presence C12: unlinked -> density; linked -> densityLinked (+
                            // densityDefault only when socket default_value is readable).
                            float dens = 0.f;
                            const bool gotDefault = BlendReadSocketFloat(*vs, dens);
                            if (linked) {
                                flat.hasVolumeDensityLinked = true;
                                if (gotDefault) {
                                    flat.hasVolumeDensityDefault = true;
                                    flat.volumeDensityDefault = dens;
                                }
                            } else if (gotDefault) {
                                flat.hasVolumeDensity = true;
                                flat.volumeDensity = dens;
                            }
                        } else if (BlendSockNameIs(*vs, "Density Attribute") ||
                                   BlendSockNameIs(*vs, "density_attribute")) {
                            if (vs->default_value && vs->default_value->dna_type &&
                                    BlendElemConvertedHullIs(*(vs->default_value), "bNodeSocketValueString")) {
                                const auto *sv = static_cast<const bNodeSocketValueString *>(
                                        vs->default_value.get());
                                if (sv->value[0] != '\0') {
                                    flat.hasVolumeDensityAttribute = true;
                                    flat.volumeDensityAttribute = sv->value;
                                }
                            }
                        } else if ((BlendSockNameIs(*vs, "Anisotropy") ||
                                           BlendSockNameIs(*vs, "anisotropy")) &&
                                   !linked) {
                            float a = 0.f;
                            if (BlendReadSocketFloat(*vs, a)) {
                                flat.hasVolumeAnisotropy = true;
                                flat.volumeAnisotropy = a;
                            }
                        } else if ((BlendSockNameIs(*vs, "Absorption Color") ||
                                           BlendSockNameIs(*vs, "absorption_color")) &&
                                   !linked) {
                            float rgba[4] = { 0, 0, 0, 0 };
                            if (BlendReadSocketColor(*vs, rgba)) {
                                flat.hasVolumeAbsorptionColor = true;
                                flat.volumeAbsorptionColor[0] = rgba[0];
                                flat.volumeAbsorptionColor[1] = rgba[1];
                                flat.volumeAbsorptionColor[2] = rgba[2];
                                flat.volumeAbsorptionColor[3] = rgba[3];
                            }
                        } else if ((BlendSockNameIs(*vs, "Emission Strength") ||
                                           BlendSockNameIs(*vs, "emission_strength")) &&
                                   !linked) {
                            float s = 0.f;
                            if (BlendReadSocketFloat(*vs, s)) {
                                flat.hasVolumeEmissionStrength = true;
                                flat.volumeEmissionStrength = s;
                            }
                        } else if ((BlendSockNameIs(*vs, "Emission Color") ||
                                           BlendSockNameIs(*vs, "emission_color")) &&
                                   !linked) {
                            float rgba[4] = { 0, 0, 0, 0 };
                            if (BlendReadSocketColor(*vs, rgba)) {
                                flat.hasVolumeEmissionColor = true;
                                flat.volumeEmissionColor[0] = rgba[0];
                                flat.volumeEmissionColor[1] = rgba[1];
                                flat.volumeEmissionColor[2] = rgba[2];
                                flat.volumeEmissionColor[3] = rgba[3];
                            }
                        }
                        sc = vs->next;
                    }
                }
            }
            cur = sock->next;
        }
    }

    // Splash / toon setups: Principled often inside ShaderNodeGroup; flatten there with that graph.
    if (!flat.mapBaseColor) {
        for (const bNode *n : g.nodes) {
            const bNodeTree *gt = BlendNodeGroupTree(*n);
            if (gt == nullptr) {
                continue;
            }
            const BlendNodeGraph &gg = g.Nested(*gt);
            const bNode *inner = nullptr;
            for (const bNode *gn : gg.nodes) {
                inner = gg.PickBest(inner, BlendNodeIsFlattenable(*gn) ? gn : nullptr);
            }
            if (inner == nullptr) {
                continue;
            }
            BlendShaderFlat innerFlat = BlendFlattenFromNode(gg, *inner, db);
            if (!flat.ok || (innerFlat.mapBaseColor && !flat.mapBaseColor) ||
                    (innerFlat.HasAnyFactor() && !flat.HasAnyFactor())) {
                flat = innerFlat;
                flat.mixedGraph = true;
            }
            if (flat.mapBaseColor) {
                break;
            }
        }
    }

    // Presence: only Image Tex maps reached via bNodeLink (same as Blender). No name-guess.
    return flat;
}

BlendShaderFlat BlendFlattenMaterialNodes(const Assimp::Blender::Material &mat) {
    (void)mat;
    return BlendShaderFlat();
}

/** Embed packed Image into conv.textures (dedupe by Image*). Returns true when *N or filepath usable. */
bool BlendEnsureEmbeddedImage(const Assimp::Blender::Image *img, Assimp::Blender::ConversionData &conv_data,
        aiString &outName, int *outEmbedIndex = nullptr) {
    using namespace Assimp::Blender;
    if (img == nullptr) {
        return false;
    }
    unsigned int texIndex = 0;
    if (BlendEnsureEmbeddedPackedTexture(img, conv_data, &texIndex)) {
        outName.data[0] = '*';
        outName.length = 1 + Assimp::ASSIMP_itoa10(outName.data + 1, static_cast<unsigned int>(AI_MAXLEN - 1),
                                     static_cast<int32_t>(texIndex));
        if (outEmbedIndex != nullptr) {
            *outEmbedIndex = static_cast<int>(texIndex);
        }
        return true;
    }
    const char *dispPath = BlendImageDisplayPath(img);
    if (dispPath == nullptr || dispPath[0] == '\0') {
        return false;
    }
    outName = aiString(BlendEmitExternalImagePath(conv_data, dispPath));
    if (outEmbedIndex != nullptr) {
        *outEmbedIndex = -1;
    }
    return true;
}

void BlendAttachNodeImage(aiMaterial *mout, const BlendTexMap &map, aiTextureType type,
        Assimp::Blender::ConversionData &conv_data, unsigned matIndex, const char *usage = nullptr) {
    using namespace Assimp::Blender;
    if (mout == nullptr || map.img == nullptr) {
        return;
    }
    aiString name;
    if (!BlendEnsureEmbeddedImage(map.img, conv_data, name)) {
        return;
    }
    const unsigned slot = conv_data.next_texture[type]++;
    mout->AddProperty(&name, AI_MATKEY_TEXTURE(type, slot));
    const int uvIndex = BlendFindUvIndex(conv_data, matIndex, map.uvname);
    BlendEmitUvWsrc(mout, type, slot, uvIndex);
    BlendEmitUvTransformFromMap(mout, type, slot, map);
    // Fully typed = $tex.file + usage meta (inventory decommission only then).
    // UNKNOWN slots still get usage/uvName so Host can parse later.
    const char *u = (usage != nullptr && usage[0] != '\0') ? usage : (type == aiTextureType_UNKNOWN ? "unknown" : nullptr);
    BlendEmitTexUsageMeta(mout, type, slot, u, 0, false, map.uvname);
}

/** Inventory: every ShaderNodeTexImage (incl. nested groups), linked or not. */
struct BlendMapInventoryEntry {
    const Assimp::Blender::Image *img{ nullptr };
    const Assimp::Blender::bNode *node{ nullptr };
    bool linked{ false };
    /** Set when emitted as typed $tex.* (+ usage meta) - drop from Sidecar inventory. */
    bool typed{ false };
};

struct BlendTexUsageHit {
    aiTextureType type{ aiTextureType_UNKNOWN };
    const char *usage{ "unknown" }; // key=value meta ($tex.blend.usage)
    /** Destination socket on the consuming node (e.g. Mix Fac). */
    char socket[64]{};
    /**
     * Source socket on the TexImage (or walk start) that feeds this hit
     * (e.g. Color / Alpha into Mix Fac). Presence only - omit when unread.
     */
    char fromSocket[64]{};
};

/** Map Principled/BSDF/Bump/Displacement/Mix socket name -> typed type + usage label. */
bool BlendClassifySocketUsage(const char *sockName, const Assimp::Blender::bNode &toNode,
        BlendTexUsageHit &out) {
    using namespace Assimp::Blender;
    if (sockName == nullptr || sockName[0] == '\0') {
        return false;
    }
    out.socket[0] = '\0';
    BlendCopyCStr(out.socket, sizeof(out.socket), sockName, sizeof(out.socket));

    // Fac into ColorRamp selects the ramp - not a terminal usage (keep walking).
    // Mix Shader Fac ≠ Mix RGB Fac (Enterprise Decals / Aztec_Base_Material).
    if (BlendCStrEq(sockName, "Fac", 64) || BlendCStrEq(sockName, "Factor", 64)) {
        if (BlendNodeIsColorRamp(toNode)) {
            return false;
        }
        if (BlendNodeIsMixShader(toNode)) {
            out.type = aiTextureType_UNKNOWN;
            out.usage = "shaderMixFac";
            return true;
        }
        if (BlendNodeIsMixColor(toNode)) {
            out.type = aiTextureType_UNKNOWN;
            out.usage = "mixFac";
            return true;
        }
        // Fac into other nodes: not a typed albedo mix mask - leave unresolved.
        return false;
    }
    // Mix Color1/Color2/A/B are pass-through operands - not a terminal usage.
    if (BlendNodeIsMixColor(toNode) &&
            (BlendCStrEq(sockName, "Color1", 64) || BlendCStrEq(sockName, "Color2", 64) ||
                    BlendCStrEq(sockName, "Color", 64) || BlendCStrEq(sockName, "A", 64) ||
                    BlendCStrEq(sockName, "B", 64) || BlendCStrEq(sockName, "Result", 64))) {
        return false;
    }
    // Glossy BSDF Color = specular/gloss lobe (not albedo baseColor / mixColor).
    if (BlendNodeIsGlossy(toNode) &&
            (BlendCStrEq(sockName, "Color", 64) || BlendCStrEq(sockName, "color", 64))) {
        out.type = aiTextureType_SPECULAR;
        out.usage = "glossyColor";
        return true;
    }
    if (BlendNodeIsBump(toNode) || BlendNodeIsDisplacement(toNode)) {
        if (BlendCStrEq(sockName, "Height", 64) || BlendCStrEq(sockName, "height", 64)) {
            out.type = aiTextureType_HEIGHT;
            out.usage = "height";
            return true;
        }
        if (BlendCStrEq(sockName, "Displacement", 64)) {
            out.type = aiTextureType_DISPLACEMENT;
            out.usage = "displacement";
            return true;
        }
    }
    if (BlendNodeIsNormalMap(toNode)) {
        if (BlendCStrEq(sockName, "Color", 64) || BlendCStrEq(sockName, "color", 64)) {
            out.type = aiTextureType_NORMALS;
            out.usage = "normal";
            return true;
        }
    }
    if (BlendCStrEq(sockName, "Base Color", 64) || BlendCStrEq(sockName, "BaseColor", 64)) {
        out.type = aiTextureType_BASE_COLOR;
        out.usage = "baseColor";
        return true;
    }
    // Color on Principled/Diffuse/Emission/Glass = base (not Mix - handled above).
    if (BlendCStrEq(sockName, "Color", 64) && BlendNodeIsFlattenable(toNode)) {
        out.type = aiTextureType_BASE_COLOR;
        out.usage = "baseColor";
        return true;
    }
    if (BlendCStrEq(sockName, "Normal", 64)) {
        out.type = aiTextureType_NORMALS;
        out.usage = "normal";
        return true;
    }
    if (BlendCStrEq(sockName, "Roughness", 64)) {
        out.type = aiTextureType_DIFFUSE_ROUGHNESS;
        out.usage = "roughness";
        return true;
    }
    if (BlendCStrEq(sockName, "Metallic", 64) || BlendCStrEq(sockName, "Metalness", 64)) {
        out.type = aiTextureType_METALNESS;
        out.usage = "metallic";
        return true;
    }
    if (BlendCStrEq(sockName, "Emission Color", 64) || BlendCStrEq(sockName, "Emission", 64)) {
        out.type = aiTextureType_EMISSIVE;
        out.usage = "emission";
        return true;
    }
    if (BlendCStrEq(sockName, "Alpha", 64)) {
        out.type = aiTextureType_OPACITY;
        out.usage = "opacity";
        return true;
    }
    if (BlendCStrEq(sockName, "Specular", 64) || BlendCStrEq(sockName, "Specular IOR Level", 64) ||
            BlendCStrEq(sockName, "Specular Tint", 64)) {
        out.type = aiTextureType_SPECULAR;
        out.usage = "specular";
        return true;
    }
    if (BlendCStrEq(sockName, "Sheen", 64) || BlendCStrEq(sockName, "Sheen Weight", 64) ||
            BlendCStrEq(sockName, "Sheen Color", 64) || BlendCStrEq(sockName, "Sheen Roughness", 64)) {
        out.type = aiTextureType_SHEEN;
        out.usage = "sheen";
        return true;
    }
    if (BlendCStrEq(sockName, "Coat Weight", 64) || BlendCStrEq(sockName, "Clearcoat", 64) ||
            BlendCStrEq(sockName, "Coat Roughness", 64) || BlendCStrEq(sockName, "Clearcoat Roughness", 64) ||
            BlendCStrEq(sockName, "Coat Normal", 64) || BlendCStrEq(sockName, "Clearcoat Normal", 64)) {
        out.type = aiTextureType_CLEARCOAT;
        out.usage = "clearcoat";
        return true;
    }
    if (BlendCStrEq(sockName, "Transmission", 64) || BlendCStrEq(sockName, "Transmission Weight", 64)) {
        out.type = aiTextureType_TRANSMISSION;
        out.usage = "transmission";
        return true;
    }
    if (BlendCStrEq(sockName, "Anisotropic", 64) || BlendCStrEq(sockName, "Anisotropy", 64)) {
        out.type = aiTextureType_ANISOTROPY;
        out.usage = "anisotropy";
        return true;
    }
    if (BlendCStrEq(sockName, "Ambient Occlusion", 64) || BlendCStrEq(sockName, "AO", 64)) {
        out.type = aiTextureType_AMBIENT_OCCLUSION;
        out.usage = "ambientOcclusion";
        return true;
    }
    // Volume / principled density maps - no dedicated Assimp type; UNKNOWN + usage for Host.
    if (BlendCStrEq(sockName, "Density", 64) || BlendCStrEq(sockName, "density", 64)) {
        out.type = aiTextureType_UNKNOWN;
        out.usage = "density";
        return true;
    }
    if (BlendCStrEq(sockName, "Height", 64) || BlendCStrEq(sockName, "height", 64)) {
        out.type = aiTextureType_HEIGHT;
        out.usage = "height";
        return true;
    }
    if (BlendNodeIsOutput(toNode) &&
            (BlendCStrEq(sockName, "Displacement", 64) || BlendCStrEq(sockName, "displacement", 64))) {
        out.type = aiTextureType_DISPLACEMENT;
        out.usage = "displacement";
        return true;
    }
    if (BlendNodeIsOutput(toNode) &&
            (BlendCStrEq(sockName, "Thickness", 64) || BlendCStrEq(sockName, "thickness", 64))) {
        out.type = aiTextureType_UNKNOWN;
        out.usage = "thickness";
        return true;
    }
    if (BlendNodeIsOutput(toNode) &&
            (BlendCStrEq(sockName, "Volume", 64) || BlendCStrEq(sockName, "volume", 64))) {
        out.type = aiTextureType_UNKNOWN;
        out.usage = "volume";
        return true;
    }
    if (BlendNodeIsOutputLight(toNode) &&
            (BlendCStrEq(sockName, "Surface", 64) || BlendCStrEq(sockName, "surface", 64))) {
        out.type = aiTextureType_EMISSIVE;
        out.usage = "lightSurface";
        return true;
    }
    if (BlendNodeIsOutputAov(toNode)) {
        if (BlendCStrEq(sockName, "Color", 64) || BlendCStrEq(sockName, "color", 64)) {
            out.type = aiTextureType_UNKNOWN;
            out.usage = "aovColor";
            return true;
        }
        if (BlendCStrEq(sockName, "Value", 64) || BlendCStrEq(sockName, "value", 64)) {
            out.type = aiTextureType_UNKNOWN;
            out.usage = "aovValue";
            return true;
        }
    }
    if (BlendNodeIsOutputLineStyle(toNode)) {
        if (BlendCStrEq(sockName, "Color", 64)) {
            out.type = aiTextureType_UNKNOWN;
            out.usage = "lineStyleColor";
            return true;
        }
        if (BlendCStrEq(sockName, "Color Fac", 64) || BlendCStrEq(sockName, "ColorFac", 64)) {
            out.type = aiTextureType_UNKNOWN;
            out.usage = "lineStyleColorFac";
            return true;
        }
        if (BlendCStrEq(sockName, "Alpha", 64)) {
            out.type = aiTextureType_UNKNOWN;
            out.usage = "lineStyleAlpha";
            return true;
        }
        if (BlendCStrEq(sockName, "Alpha Fac", 64) || BlendCStrEq(sockName, "AlphaFac", 64)) {
            out.type = aiTextureType_UNKNOWN;
            out.usage = "lineStyleAlphaFac";
            return true;
        }
    }
    return false;
}

void BlendCollectTexImageInventory(const BlendNodeGraph &g, const BlendNodeGraph &rootLinks,
        std::vector<BlendMapInventoryEntry> &out, int depth = 0) {
    using namespace Assimp::Blender;
    if (depth > 8) {
        return;
    }
    auto nodeHasOutboundLink = [&](const bNode *n) -> bool {
        for (const bNodeLink *l : rootLinks.links) {
            if (BlendCastNode(l->fromnode.get()) == n) {
                return true;
            }
        }
        for (const bNodeLink *l : g.links) {
            if (BlendCastNode(l->fromnode.get()) == n) {
                return true;
            }
        }
        return false;
    };
    for (const bNode *n : g.nodes) {
        if (n == nullptr) {
            continue;
        }
        if (BlendNodeIsTexImage(*n)) {
            const Image *img = BlendNodeImage(*n);
            if (img != nullptr) {
                BlendMapInventoryEntry e;
                e.img = img;
                e.node = n;
                e.linked = nodeHasOutboundLink(n);
                out.push_back(e);
            }
        }
        if (BlendNodeIsGroup(*n)) {
            const bNodeTree *gt = BlendNodeGroupTree(*n);
            if (gt != nullptr) {
                const BlendNodeGraph &sub = g.Nested(*gt);
                BlendCollectTexImageInventory(sub, rootLinks, out, depth + 1);
            }
        }
    }
}

/**
 * Walk outbound DNA links from a TexImage (through Mix/Reroute/NormalMap/Bump/
 * Group Output) and collect usage hits. Presence only - no filename invent.
 * ColorRamp is procedural HostEval: do not attribute ramp-output sockets to the
 * source Image (keeps mixFac on MixRGB Fac; shaderMixFac on Mix Shader Fac).
 */
void BlendCollectTexImageUsages(const BlendNodeGraph &g, const Assimp::Blender::bNode *texNode,
        std::vector<BlendTexUsageHit> &out, int depth = 0,
        const BlendNodeGraph *hostGraph = nullptr, const Assimp::Blender::bNode *hostGroup = nullptr,
        bool throughMixColor = false) {
    using namespace Assimp::Blender;
    if (texNode == nullptr || depth > 20) {
        return;
    }
    auto sockLabel = [](const bNodeSocket *s) -> const char * {
        if (s == nullptr) {
            return "";
        }
        return s->identifier[0] != '\0' ? s->identifier : s->name;
    };
    auto already = [&](const BlendTexUsageHit &h) -> bool {
        for (const BlendTexUsageHit &e : out) {
            if (e.type == h.type && BlendCStrEq(e.usage, h.usage) &&
                    BlendCStrEq(e.socket, h.socket, sizeof(e.socket)) &&
                    BlendCStrEq(e.fromSocket, h.fromSocket, sizeof(e.fromSocket))) {
                return true;
            }
        }
        return false;
    };
    auto markMixLayer = [&](BlendTexUsageHit &h) {
        // Mix Color1/Color2 layers that reach Principled Base Color are not the folded primary.
        if (throughMixColor && BlendCStrEq(h.usage, "baseColor")) {
            h.usage = "mixColor";
        }
    };
    auto isMixColorOperand = [](const char *sockName) -> bool {
        return sockName != nullptr &&
               (BlendCStrEq(sockName, "Color1", 64) || BlendCStrEq(sockName, "Color2", 64) ||
                       BlendCStrEq(sockName, "Color", 64) || BlendCStrEq(sockName, "A", 64) ||
                       BlendCStrEq(sockName, "B", 64) || BlendCStrEq(sockName, "Result", 64));
    };
    auto fillFromSock = [&](BlendTexUsageHit &hit, const bNodeLink *link) {
        if (link == nullptr) {
            return;
        }
        const char *fs = sockLabel(BlendCastSocket(link->fromsock.get()));
        if (fs == nullptr || fs[0] == '\0') {
            return;
        }
        BlendCopyCStr(hit.fromSocket, sizeof(hit.fromSocket), fs, sizeof(hit.fromSocket));
    };
    for (const bNodeLink *l : g.links) {
        if (l == nullptr || BlendCastNode(l->fromnode.get()) != texNode) {
            continue;
        }
        const bNode *to = BlendCastNode(l->tonode.get());
        const bNodeSocket *ts = BlendCastSocket(l->tosock.get());
        if (to == nullptr) {
            continue;
        }
        const char *toSock = sockLabel(ts);
        BlendTexUsageHit hit;
        const bool classified = BlendClassifySocketUsage(toSock, *to, hit);
        if (classified) {
            markMixLayer(hit);
            fillFromSock(hit, l);
            if (!already(hit)) {
                out.push_back(hit);
            }
            // MixRGB.Fac / MixShader.Fac: do not attribute Mix Color/Shader operands to this map.
            if (BlendCStrEq(hit.usage, "mixFac") || BlendCStrEq(hit.usage, "shaderMixFac")) {
                continue;
            }
        }
        // ColorRamp: Fac/Color select ramp output - HostEval via BLEND_shader_network.
        if (BlendNodeIsColorRamp(*to)) {
            continue;
        }
        const bool nextThroughMix =
                throughMixColor || (BlendNodeIsMixColor(*to) && isMixColorOperand(toSock));
        if (BlendNodeIsGroupOutput(*to)) {
            // Cross into host ShaderNodeGroup outputs.
            if (hostGraph != nullptr && hostGroup != nullptr) {
                for (const bNodeLink *hl : hostGraph->links) {
                    if (hl == nullptr || BlendCastNode(hl->fromnode.get()) != hostGroup) {
                        continue;
                    }
                    const bNodeSocket *hos = BlendCastSocket(hl->fromsock.get());
                    if (hos == nullptr || ts == nullptr) {
                        continue;
                    }
                    const bool nameHit =
                            (hos->identifier[0] && ts->identifier[0] &&
                                    BlendDnaCStrEq(hos->identifier, ts->identifier)) ||
                            BlendSockNameIs(*hos, ts->name) || BlendSockNameIs(*ts, hos->name);
                    if (!nameHit) {
                        continue;
                    }
                    const bNode *hnt = BlendCastNode(hl->tonode.get());
                    if (hnt == nullptr) {
                        continue;
                    }
                    const bNodeSocket *hts = BlendCastSocket(hl->tosock.get());
                    BlendTexUsageHit hh;
                    if (BlendClassifySocketUsage(sockLabel(hts), *hnt, hh)) {
                        markMixLayer(hh);
                        fillFromSock(hh, hl);
                        if (!already(hh)) {
                            out.push_back(hh);
                        }
                    }
                    if (!BlendNodeIsTexWalkBarrier(*hnt) || BlendNodeIsNormalMap(*hnt) ||
                            BlendNodeIsBump(*hnt) || BlendNodeIsDisplacement(*hnt)) {
                        BlendCollectTexImageUsages(*hostGraph, hnt, out, depth + 1, nullptr, nullptr,
                                nextThroughMix);
                    }
                }
            }
            continue;
        }
        if (BlendNodeIsGroup(*to)) {
            const bNodeTree *gt = BlendNodeGroupTree(*to);
            if (gt == nullptr || ts == nullptr) {
                continue;
            }
            const BlendNodeGraph &sub = g.Nested(*gt);
            // Enter only via Group Input outputs that match the fed group input socket.
            for (const bNode *gin : sub.nodes) {
                if (gin == nullptr || !BlendNodeIsGroupInput(*gin)) {
                    continue;
                }
                for (const bNodeLink *il : sub.links) {
                    if (il == nullptr || BlendCastNode(il->fromnode.get()) != gin) {
                        continue;
                    }
                    const bNodeSocket *fos = BlendCastSocket(il->fromsock.get());
                    if (fos == nullptr) {
                        continue;
                    }
                    const bool nameHit =
                            (fos->identifier[0] && ts->identifier[0] &&
                                    BlendDnaCStrEq(fos->identifier, ts->identifier)) ||
                            BlendSockNameIs(*fos, ts->name) || BlendSockNameIs(*ts, fos->name) ||
                            (ts->identifier[0] && BlendSockNameIs(*fos, ts->identifier));
                    if (!nameHit) {
                        continue;
                    }
                    const bNode *inner = BlendCastNode(il->tonode.get());
                    if (inner == nullptr) {
                        continue;
                    }
                    BlendTexUsageHit ih;
                    const bNodeSocket *its = BlendCastSocket(il->tosock.get());
                    if (BlendClassifySocketUsage(sockLabel(its), *inner, ih)) {
                        markMixLayer(ih);
                        fillFromSock(ih, il);
                        if (!already(ih)) {
                            out.push_back(ih);
                        }
                        if (BlendCStrEq(ih.usage, "mixFac") ||
                                BlendCStrEq(ih.usage, "shaderMixFac")) {
                            continue;
                        }
                    }
                    if (BlendNodeIsColorRamp(*inner)) {
                        continue;
                    }
                    if (!BlendNodeIsTexWalkBarrier(*inner) || BlendNodeIsNormalMap(*inner) ||
                            BlendNodeIsBump(*inner) || BlendNodeIsDisplacement(*inner)) {
                        BlendCollectTexImageUsages(sub, inner, out, depth + 1, &g, to, nextThroughMix);
                    }
                }
            }
            continue;
        }
        if (BlendNodeIsTexWalkBarrier(*to)) {
            continue;
        }
        // Continue through filters / mix / reroute / normal / bump (not ColorRamp).
        BlendCollectTexImageUsages(g, to, out, depth + 1, hostGraph, hostGroup, nextThroughMix);
    }
}

bool BlendMatHasTextureFile(const aiMaterial *mout, aiTextureType type, const aiString &file) {
    if (mout == nullptr || file.length == 0) {
        return false;
    }
    const unsigned n = mout->GetTextureCount(type);
    for (unsigned i = 0; i < n; ++i) {
        aiString path;
        if (mout->Get(AI_MATKEY_TEXTURE(type, i), path) == AI_SUCCESS &&
                std::strcmp(path.C_Str(), file.C_Str()) == 0) {
            return true;
        }
    }
    return false;
}

/** Fully typed = same $tex.file slot also has $tex.blend.usage (no invent). */
bool BlendMatHasFullyTypedFile(const aiMaterial *mout, const aiString &file) {
    if (mout == nullptr || file.length == 0) {
        return false;
    }
    for (int ti = 1; ti <= static_cast<int>(AI_TEXTURE_TYPE_MAX); ++ti) {
        const auto type = static_cast<aiTextureType>(ti);
        const unsigned n = mout->GetTextureCount(type);
        for (unsigned i = 0; i < n; ++i) {
            aiString path;
            if (mout->Get(AI_MATKEY_TEXTURE(type, i), path) != AI_SUCCESS ||
                    std::strcmp(path.C_Str(), file.C_Str()) != 0) {
                continue;
            }
            aiString usage;
            if (mout->Get("$tex.blend.usage", type, i, usage) == AI_SUCCESS && usage.length > 0) {
                return true;
            }
        }
    }
    return false;
}

/**
 * Linked maps.inventory TexImages -> typed $tex.file + usage meta.
 * typed=true only when $tex.file AND $tex.blend.usage Present (fully typed).
 * Unlinked / usage-unresolved stay in inventory (honest leftover).
 */
void BlendEmitInventoryTypedMaps(aiMaterial *mout, const BlendShaderFlat &flat,
        std::vector<BlendMapInventoryEntry> &inventory, Assimp::Blender::ConversionData &conv_data,
        unsigned matIndex, const BlendNodeGraph &rootG) {
    using namespace Assimp::Blender;
    if (mout == nullptr) {
        return;
    }
    (void)flat;

    for (BlendMapInventoryEntry &e : inventory) {
        // Unlinked Previz stay inventory-only (no usage invent).
        if (e.img == nullptr || e.node == nullptr || !e.linked) {
            continue;
        }
        // Resolve UV once for this TexImage node.
        BlendTexMap map;
        BlendFillTexMap(rootG, e.node, map);
        if (!map.img) {
            map.img = e.img;
        }
        // Usages: search from node in root; if node lives in a nested group, walk each group.
        std::vector<BlendTexUsageHit> hits;
        BlendCollectTexImageUsages(rootG, e.node, hits);
        if (hits.empty()) {
            for (const bNode *gn : rootG.nodes) {
                if (gn == nullptr || !BlendNodeIsGroup(*gn)) {
                    continue;
                }
                const bNodeTree *gt = BlendNodeGroupTree(*gn);
                if (gt == nullptr) {
                    continue;
                }
                const BlendNodeGraph &sub = rootG.Nested(*gt);
                bool inSub = false;
                for (const bNode *sn : sub.nodes) {
                    if (sn == e.node) {
                        inSub = true;
                        break;
                    }
                }
                if (!inSub) {
                    // deeper nesting: one more level
                    for (const bNode *sn : sub.nodes) {
                        if (sn == nullptr || !BlendNodeIsGroup(*sn)) {
                            continue;
                        }
                        const bNodeTree *gt2 = BlendNodeGroupTree(*sn);
                        if (gt2 == nullptr) {
                            continue;
                        }
                        const BlendNodeGraph &sub2 = sub.Nested(*gt2);
                        for (const bNode *sn2 : sub2.nodes) {
                            if (sn2 == e.node) {
                                BlendCollectTexImageUsages(sub2, e.node, hits, 0, &sub, sn);
                                break;
                            }
                        }
                    }
                    continue;
                }
                BlendCollectTexImageUsages(sub, e.node, hits, 0, &rootG, gn);
            }
        }
        // UV for nested nodes: BlendFillTexMap on root may miss; try again with empty uv ok.
        if (map.uvname[0] == '\0') {
            BlendFillTexMap(rootG, e.node, map);
            if (!map.img) {
                map.img = e.img;
            }
        }

        if (hits.empty()) {
            // Linked but usage unresolved - keep inventory (teilresolved / honest).
            continue;
        }
        aiString embedName;
        if (!BlendEnsureEmbeddedImage(e.img, conv_data, embedName)) {
            // No file/embed Presence - keep inventory, do not invent typed slot.
            continue;
        }
        for (const BlendTexUsageHit &h : hits) {
            if (h.usage == nullptr || h.usage[0] == '\0') {
                continue;
            }
            // Already fully typed for this file - skip duplicate slot.
            if (BlendMatHasFullyTypedFile(mout, embedName) &&
                    BlendMatHasTextureFile(mout, h.type, embedName)) {
                continue;
            }
            if (BlendMatHasTextureFile(mout, h.type, embedName)) {
                // File present without usage (legacy flatten) - attach usage on existing slot.
                const unsigned n = mout->GetTextureCount(h.type);
                for (unsigned si = 0; si < n; ++si) {
                    aiString path;
                    if (mout->Get(AI_MATKEY_TEXTURE(h.type, si), path) != AI_SUCCESS ||
                            std::strcmp(path.C_Str(), embedName.C_Str()) != 0) {
                        continue;
                    }
                    aiString existing;
                    if (mout->Get("$tex.blend.usage", h.type, si, existing) == AI_SUCCESS &&
                            existing.length > 0) {
                        break;
                    }
                    aiString usage(h.usage);
                    mout->AddProperty(&usage, "$tex.blend.usage", h.type, si);
                    if (h.socket[0] != '\0') {
                        aiString sock(h.socket);
                        mout->AddProperty(&sock, "$tex.blend.socket", h.type, si);
                    }
                    if (h.fromSocket[0] != '\0') {
                        aiString fromSock(h.fromSocket);
                        mout->AddProperty(&fromSock, "$tex.blend.fromSocket", h.type, si);
                    }
                    if (e.node->name[0] != '\0') {
                        aiString nname(e.node->name);
                        mout->AddProperty(&nname, "$tex.blend.node", h.type, si);
                    }
                    break;
                }
                continue;
            }
            const unsigned slot = conv_data.next_texture[h.type]++;
            mout->AddProperty(&embedName, AI_MATKEY_TEXTURE(h.type, slot));
            const int uvIndex = BlendFindUvIndex(conv_data, matIndex, map.uvname);
            BlendEmitUvWsrc(mout, h.type, slot, uvIndex);
            BlendEmitUvTransformFromMap(mout, h.type, slot, map);
            BlendEmitTexUsageMeta(mout, h.type, slot, h.usage, 0, false, map.uvname);
            if (h.socket[0] != '\0') {
                aiString sock(h.socket);
                mout->AddProperty(&sock, "$tex.blend.socket", h.type, slot);
            }
            if (h.fromSocket[0] != '\0') {
                aiString fromSock(h.fromSocket);
                mout->AddProperty(&fromSock, "$tex.blend.fromSocket", h.type, slot);
            }
            if (e.node->name[0] != '\0') {
                aiString nname(e.node->name);
                mout->AddProperty(&nname, "$tex.blend.node", h.type, slot);
            }
            // Mirror BASE onto DIFFUSE (Looks compat) with same usage meta.
            if (h.type == aiTextureType_BASE_COLOR &&
                    !BlendMatHasTextureFile(mout, aiTextureType_DIFFUSE, embedName)) {
                const unsigned dslot = conv_data.next_texture[aiTextureType_DIFFUSE]++;
                mout->AddProperty(&embedName, AI_MATKEY_TEXTURE(aiTextureType_DIFFUSE, dslot));
                BlendEmitUvWsrc(mout, aiTextureType_DIFFUSE, dslot, uvIndex);
                BlendEmitUvTransformFromMap(mout, aiTextureType_DIFFUSE, dslot, map);
                BlendEmitTexUsageMeta(mout, aiTextureType_DIFFUSE, dslot, h.usage, 0, false, map.uvname);
            }
        }
    }
    // Reconcile: fully typed only when $tex.file + $tex.blend.usage Present.
    for (BlendMapInventoryEntry &e : inventory) {
        if (e.img == nullptr) {
            e.typed = false;
            continue;
        }
        aiString embedName;
        if (!BlendEnsureEmbeddedImage(e.img, conv_data, embedName)) {
            e.typed = false;
            continue;
        }
        e.typed = BlendMatHasFullyTypedFile(mout, embedName);
    }
}

struct BlendWorldEnvFlat {
    const Assimp::Blender::Image *img{ nullptr };
    bool hasStrength{ false };
    float strength{ 0.f };
    /** Unlinked Background.Color (solid World IR). Omit when Color is Env-linked. */
    bool hasColor{ false };
    float color[4]{ 0.f, 0.f, 0.f, 1.f };
};

BlendWorldEnvFlat BlendFlattenWorldNodes(const Assimp::Blender::World &world,
        Assimp::Blender::ConversionData &conv) {
    using namespace Assimp::Blender;
    BlendWorldEnvFlat out;
    if (!world.nodetree) {
        return out;
    }
    const BlendNodeGraph &g = BlendGraphCacheGet(conv, *world.nodetree);
    const bNode *outputNode = nullptr;
    for (const bNode *n : g.nodes) {
        if (n != nullptr && BlendNodeIsOutputWorld(*n)) {
            outputNode = n;
            break;
        }
    }
    if (outputNode == nullptr) {
        return out;
    }
    const bNode *bg = nullptr;
    BlendPtrVisit blendVisit31;
    for (std::shared_ptr<ElemBase> cur = outputNode->inputs.first; cur && blendVisit31.enter(cur.get());) {
        const bNodeSocket *sock = BlendCastSocket(cur.get());
        if (sock == nullptr) {
            break;
        }
        if (BlendSockNameIs(*sock, "Surface") || BlendSockNameIs(*sock, "surface")) {
            const bNodeLink *l = g.FindLinkToSocket(*sock);
            if (l) {
                bg = BlendCastNode(l->fromnode.get());
            }
        }
        cur = sock->next;
    }
    if (bg == nullptr) {
        return out;
    }
    // Peel single Reroute.
    if ((bg->idname[0] != '\0' && BlendDnaCStrEq(bg->idname, "NodeReroute")) || bg->type == kSH_NODE_REROUTE) {
        for (const bNodeLink *rl : g.links) {
            if (BlendCastNode(rl->tonode.get()) == bg) {
                bg = BlendCastNode(rl->fromnode.get());
                break;
            }
        }
    }
    if (bg == nullptr || !BlendNodeIsBackground(*bg)) {
        return out;
    }
    BlendPtrVisit blendVisit32;
    for (std::shared_ptr<ElemBase> cur = bg->inputs.first; cur && blendVisit32.enter(cur.get());) {
        const bNodeSocket *sock = BlendCastSocket(cur.get());
        if (sock == nullptr) {
            break;
        }
        if (BlendSockNameIs(*sock, "Color") || BlendSockNameIs(*sock, "color")) {
            const bNodeLink *l = g.FindLinkToSocket(*sock);
            if (l) {
                const bNode *src = BlendCastNode(l->fromnode.get());
                if (src != nullptr && (BlendNodeIsTexEnvironment(*src) || BlendNodeIsTexImage(*src))) {
                    out.img = BlendNodeImage(*src);
                }
            } else {
                float rgba[4] = { 0.f, 0.f, 0.f, 1.f };
                if (BlendReadSocketColor(*sock, rgba)) {
                    out.hasColor = true;
                    out.color[0] = rgba[0];
                    out.color[1] = rgba[1];
                    out.color[2] = rgba[2];
                    out.color[3] = rgba[3];
                }
            }
        } else if (BlendSockNameIs(*sock, "Strength") || BlendSockNameIs(*sock, "strength")) {
            if (!g.FindLinkToSocket(*sock)) {
                float s = 0.f;
                if (BlendReadSocketFloat(*sock, s)) {
                    out.hasStrength = true;
                    out.strength = s;
                }
            }
        }
        cur = sock->next;
    }
    return out;
}

/** Walk IDProperty GROUP children (Presence — no invent). */
static const Assimp::Blender::IDProperty *BlendIdPropChildByName(const Assimp::Blender::IDProperty *group,
        const char *want) {
    using namespace Assimp::Blender;
    if (group == nullptr || want == nullptr || group->type != IDProperty::Type_Group) {
        return nullptr;
    }
    BlendPtrVisit blendVisit33;
    for (std::shared_ptr<ElemBase> e = group->data.group.first; e && blendVisit33.enter(e.get());) {
        if (!BlendElemConvertedHullIs(*e, "IDProperty") &&
                (e->dna_type == nullptr || !BlendCStrEq(e->dna_type, "IDProperty"))) {
            break;
        }
        const IDProperty *p = static_cast<const IDProperty *>(e.get());
        if (BlendDnaCStrEq(p->name, want)) {
            return p;
        }
        e = p->next;
    }
    return nullptr;
}

/** Resolve named GROUP under ID.properties (root may itself be the named group). */
static const Assimp::Blender::IDProperty *BlendIdPropNamedGroup(const Assimp::Blender::IDProperty *root,
        const char *want) {
    using namespace Assimp::Blender;
    if (root == nullptr || want == nullptr || root->type != IDProperty::Type_Group) {
        return nullptr;
    }
    if (BlendDnaCStrEq(root->name, want)) {
        return root;
    }
    return BlendIdPropChildByName(root, want);
}

/** IDProperty INT/FLOAT bits → float (Blender stores floats in data.val). */
static bool BlendIdPropAsFloat(const Assimp::Blender::IDProperty *p, float &out) {
    using namespace Assimp::Blender;
    if (p == nullptr) {
        return false;
    }
    if (p->type == IDProperty::Type_Float) {
        int bits = p->data.val;
        std::memcpy(&out, &bits, sizeof(float));
        return true;
    }
    if (p->type == IDProperty::Type_Int) {
        out = static_cast<float>(p->data.val);
        return true;
    }
    return false;
}

static bool BlendIdPropAsInt(const Assimp::Blender::IDProperty *p, int &out) {
    using namespace Assimp::Blender;
    if (p == nullptr) {
        return false;
    }
    if (p->type == IDProperty::Type_Int) {
        out = p->data.val;
        return true;
    }
    if (p->type == IDProperty::Type_Float) {
        float f = 0.f;
        if (!BlendIdPropAsFloat(p, f)) {
            return false;
        }
        out = static_cast<int>(f);
        return true;
    }
    return false;
}

static bool BlendIdPropAsBool(const Assimp::Blender::IDProperty *p, bool &out) {
    int v = 0;
    if (!BlendIdPropAsInt(p, v)) {
        return false;
    }
    out = (v != 0);
    return true;
}

/**
 * RNA Light.use_shadow after Blender load versioning (not raw DNA bit0 alone).
 * versioning_280.cc !ATLEAST(280,11): LA_SHAD_RAY (1<<13) promotes to LA_SHADOW.
 * versioning_402.cc !ATLEAST(402,39): when Light.cycles.cast_shadow IDProp is Present,
 * that value overwrites DNA LA_SHADOW (Cycles/EEVEE unify). Key absent -> keep DNA.
 */
static bool BlendLampCastShadowRna(const Assimp::Blender::Lamp *lamp,
        const Assimp::Blender::FileDatabase &db) {
    using namespace Assimp::Blender;
    constexpr int kLaShadow = 1 << 0;
    constexpr int kLaShadRay = 1 << 13;
    if (lamp == nullptr || !lamp->hasMode) {
        return false;
    }
    bool castShadow = (lamp->mode & kLaShadow) != 0;
    const int ver = db.blender_file_version;
    const int sub = db.has_blender_file_subversion ? db.blender_file_subversion : 0;
    if ((ver < 280 || (ver == 280 && sub < 11)) && (lamp->mode & kLaShadRay) != 0) {
        castShadow = true;
    }
    if (ver < 402 || (ver == 402 && sub < 39)) {
        const IDProperty *cycles = BlendIdPropNamedGroup(lamp->id.properties.get(), "cycles");
        if (cycles != nullptr) {
            const IDProperty *cs = BlendIdPropChildByName(cycles, "cast_shadow");
            bool idp = false;
            if (BlendIdPropAsBool(cs, idp)) {
                castShadow = idp;
            }
        }
    }
    return castShadow;
}

static const char *BlendLampTypeKind(Assimp::Blender::Lamp::Type t) {
    using Assimp::Blender::Lamp;
    switch (t) {
    case Lamp::Type_Local: return "point";
    case Lamp::Type_Sun: return "sun";
    case Lamp::Type_Spot: return "spot";
    case Lamp::Type_Hemi: return "hemi";
    case Lamp::Type_Area: return "area";
    default: return nullptr;
    }
}

static const char *BlendAiLightTypeName(aiLightSourceType t) {
    switch (t) {
    case aiLightSource_DIRECTIONAL: return "DIRECTIONAL";
    case aiLightSource_POINT: return "POINT";
    case aiLightSource_SPOT: return "SPOT";
    case aiLightSource_AMBIENT: return "AMBIENT";
    case aiLightSource_AREA: return "AREA";
    default: return "UNDEFINED";
    }
}

static const char *BlendLampFalloffKind(Assimp::Blender::Lamp::FalloffType t) {
    using Assimp::Blender::Lamp;
    switch (t) {
    case Lamp::FalloffType_Constant: return "constant";
    case Lamp::FalloffType_InvLinear: return "inverse_linear";
    case Lamp::FalloffType_InvSquare: return "inverse_square";
    default: return nullptr;
    }
}

/** Fill aiLight typed fields from DNA Lamp/Light. No invent when SDNA absent. */
static void BlendFillTypedAiLight(aiLight *out, const Assimp::Blender::Lamp *lamp,
        const Assimp::Blender::FileDatabase &db) {
    using Assimp::Blender::Lamp;
    if (out == nullptr || lamp == nullptr) {
        return;
    }
    out->mPosition = aiVector3D(0.f, 0.f, 0.f);
    switch (lamp->type) {
    case Lamp::Type_Local:
        out->mType = aiLightSource_POINT;
        break;
    case Lamp::Type_Spot:
        out->mType = aiLightSource_SPOT;
        out->mDirection = aiVector3D(0.f, 0.f, -1.f);
        out->mUp = aiVector3D(0.f, 1.f, 0.f);
        if (lamp->hasSpotSize) {
            out->mAngleOuterCone = lamp->spotsize;
            if (lamp->hasSpotBlend) {
                out->mAngleInnerCone = lamp->spotsize * (1.0f - lamp->spotblend);
            }
        }
        break;
    case Lamp::Type_Sun:
        out->mType = aiLightSource_DIRECTIONAL;
        out->mDirection = aiVector3D(0.f, 0.f, -1.f);
        out->mUp = aiVector3D(0.f, 1.f, 0.f);
        break;
    case Lamp::Type_Hemi:
        // versioning_280 removed Hemi; files map to Sun / DIRECTIONAL.
        out->mType = aiLightSource_DIRECTIONAL;
        out->mDirection = aiVector3D(0.f, 0.f, -1.f);
        out->mUp = aiVector3D(0.f, 1.f, 0.f);
        break;
    case Lamp::Type_Area:
        out->mType = aiLightSource_AREA;
        out->mDirection = aiVector3D(0.f, 0.f, -1.f);
        out->mUp = aiVector3D(0.f, 1.f, 0.f);
        if (lamp->hasAreaSize) {
            if (!lamp->hasAreaShape || lamp->area_shape == 0) {
                out->mSize = aiVector2D(lamp->area_size, lamp->area_size);
            } else {
                out->mSize = aiVector2D(lamp->area_size, lamp->area_sizey);
            }
        }
        break;
    default:
        break;
    }

    if (lamp->hasColor) {
        float r = lamp->r, g = lamp->g, b = lamp->b;
        float rnaEnergy = 0.f;
        if (BlendLampEnergyDnaToRna(*lamp, db, rnaEnergy)) {
            r *= rnaEnergy;
            g *= rnaEnergy;
            b *= rnaEnergy;
        }
        const aiColor3D col(r, g, b);
        out->mColorAmbient = col;
        out->mColorSpecular = col;
        out->mColorDiffuse = col;
    }

    if (lamp->hasAttCoeff) {
        out->mAttenuationConstant = lamp->constant_coefficient;
        out->mAttenuationLinear = lamp->linear_coefficient;
        out->mAttenuationQuadratic = lamp->quadratic_coefficient;
    }
}

/** DNA Lamp/Light Presence onto lights[] extras (not the shader bag). */
static void BlendEmitLampDnaToPatch(rapidjson::Document &patch, const Assimp::Blender::Lamp *lamp,
        const aiLight *typed, const Assimp::Blender::FileDatabase &db) {
    using namespace Assimp::Blender;
    using Assimp::Blender::Lamp;
    if (lamp == nullptr) {
        return;
    }
    auto &a = patch.GetAllocator();
    if (const char *kind = BlendLampTypeKind(lamp->type)) {
        BlendJsonAddString(patch, a, "lampType", kind);
        BlendJsonAddString(patch, a, "type", kind);
    }
    BlendJsonAddInt(patch, a, "lampTypeCode", static_cast<int>(lamp->type));
    if (typed != nullptr) {
        BlendJsonAddInt(patch, a, "aiType", static_cast<int>(typed->mType));
        BlendJsonAddString(patch, a, "aiTypeName", BlendAiLightTypeName(typed->mType));
        // Typed ABI ctor zeros/2pi/atten 0,1,0 are not DNA. Copy only fields DNA filled.
        if (lamp->hasColor) {
            BlendJsonAddFloat3(patch, a, "colorDiffuse", typed->mColorDiffuse.r, typed->mColorDiffuse.g,
                    typed->mColorDiffuse.b);
            BlendJsonAddFloat3(patch, a, "colorSpecular", typed->mColorSpecular.r, typed->mColorSpecular.g,
                    typed->mColorSpecular.b);
            BlendJsonAddFloat3(patch, a, "colorAmbient", typed->mColorAmbient.r, typed->mColorAmbient.g,
                    typed->mColorAmbient.b);
        }
        if (typed->mType != aiLightSource_POINT) {
            BlendJsonAddFloat3(patch, a, "direction", typed->mDirection.x, typed->mDirection.y,
                    typed->mDirection.z);
            BlendJsonAddFloat3(patch, a, "up", typed->mUp.x, typed->mUp.y, typed->mUp.z);
        }
        if (typed->mType == aiLightSource_SPOT && lamp->hasSpotSize) {
            BlendJsonAddDouble(patch, a, "angleOuterCone", typed->mAngleOuterCone);
            if (lamp->hasSpotBlend) {
                BlendJsonAddDouble(patch, a, "angleInnerCone", typed->mAngleInnerCone);
            }
        }
        if (typed->mType == aiLightSource_AREA && lamp->hasAreaSize) {
            BlendJsonAddFloat2(patch, a, "size", typed->mSize.x, typed->mSize.y);
        }
        if (lamp->hasAttCoeff) {
            BlendJsonAddDouble(patch, a, "attenuationConstant", typed->mAttenuationConstant);
            BlendJsonAddDouble(patch, a, "attenuationLinear", typed->mAttenuationLinear);
            BlendJsonAddDouble(patch, a, "attenuationQuadratic", typed->mAttenuationQuadratic);
        }
    }
    if (lamp->hasColor) {
        BlendJsonAddFloat3(patch, a, "color", lamp->r, lamp->g, lamp->b);
    }
    {
        float rnaEnergy = 0.f;
        if (BlendLampEnergyDnaToRna(*lamp, db, rnaEnergy)) {
            BlendJsonAddDouble(patch, a, "energy", rnaEnergy);
        }
    }
    if (lamp->hasK) {
        BlendJsonAddDouble(patch, a, "k", lamp->k);
    }
    if (lamp->hasDist) {
        BlendJsonAddDouble(patch, a, "dist", lamp->dist);
    }
    if (lamp->hasSpotSize) {
        BlendJsonAddDouble(patch, a, "spotsize", lamp->spotsize);
    }
    if (lamp->hasSpotBlend) {
        BlendJsonAddDouble(patch, a, "spotblend", lamp->spotblend);
    }
    if (lamp->hasFalloff) {
        BlendJsonAddInt(patch, a, "falloffType", static_cast<int>(lamp->falloff_type));
        if (const char *fk = BlendLampFalloffKind(lamp->falloff_type)) {
            BlendJsonAddString(patch, a, "falloff", fk);
        }
    }
    if (lamp->hasAtt1) {
        BlendJsonAddDouble(patch, a, "att1", lamp->att1);
    }
    if (lamp->hasAtt2) {
        BlendJsonAddDouble(patch, a, "att2", lamp->att2);
    }
    if (lamp->hasAttCoeff) {
        BlendJsonAddDouble(patch, a, "coeffConst", lamp->constant_coefficient);
        BlendJsonAddDouble(patch, a, "coeffLin", lamp->linear_coefficient);
        BlendJsonAddDouble(patch, a, "coeffQuad", lamp->quadratic_coefficient);
    }
    if (lamp->hasAreaShape) {
        BlendJsonAddInt(patch, a, "areaShape", lamp->area_shape);
    }
    if (lamp->hasAreaSize) {
        BlendJsonAddDouble(patch, a, "areaSize", lamp->area_size);
        BlendJsonAddDouble(patch, a, "areaSizeY", lamp->area_sizey);
        BlendJsonAddDouble(patch, a, "areaSizeZ", lamp->area_sizez);
    }
    if (lamp->hasFlags) {
        BlendJsonAddInt(patch, a, "flag", lamp->flags);
    }
    if (lamp->hasSunAngle) {
        BlendJsonAddDouble(patch, a, "sunAngle", lamp->sun_angle);
    }
    constexpr int kLaUnnormalized = 1 << 25;
    float rnaRadius = 0.f;
    const bool haveRnaRadius = BlendLampRadiusDnaToRna(*lamp, db, rnaRadius);
    if (haveRnaRadius) {
        BlendJsonAddDouble(patch, a, "radius", rnaRadius);
        BlendJsonAddDouble(patch, a, "shadow_soft_size", rnaRadius);
    }
    if (lamp->hasExposure) {
        BlendJsonAddDouble(patch, a, "exposure", lamp->exposure);
    }
    if (lamp->hasMode) {
        const bool unnormalized = (lamp->mode & kLaUnnormalized) != 0;
        if (unnormalized || haveRnaRadius || lamp->hasExposure) {
            BlendJsonAddBool(patch, a, "normalize", !unnormalized);
            BlendJsonAddBool(patch, a, "use_normalized", !unnormalized);
        }
        const bool castShadow = BlendLampCastShadowRna(lamp, db);
        BlendJsonAddBool(patch, a, "cast_shadow", castShadow);
        BlendJsonAddBool(patch, a, "use_shadow", castShadow);
    }
}

static void BlendEmitLampNodeMeta(aiNode *node, const Assimp::Blender::Lamp *lamp,
        const aiLight *typed, const Assimp::Blender::FileDatabase &db) {
    using Assimp::Blender::Lamp;
    if (node == nullptr || lamp == nullptr) {
        return;
    }
    if (node->mMetaData == nullptr) {
        node->mMetaData = new aiMetadata();
    }
    if (const char *kind = BlendLampTypeKind(lamp->type)) {
        node->mMetaData->Add("$light.blend.type", aiString(kind));
    }
    if (typed != nullptr) {
        node->mMetaData->Add("$light.blend.aiType", static_cast<int32_t>(typed->mType));
    }
    if (lamp->hasColor) {
        node->mMetaData->Add("$light.blend.color", aiVector3D(lamp->r, lamp->g, lamp->b));
    }
    {
        float rnaEnergy = 0.f;
        if (BlendLampEnergyDnaToRna(*lamp, db, rnaEnergy)) {
            node->mMetaData->Add("$light.blend.energy", rnaEnergy);
        }
    }
    if (lamp->hasDist) {
        node->mMetaData->Add("$light.blend.dist", lamp->dist);
    }
    if (lamp->hasSpotSize) {
        node->mMetaData->Add("$light.blend.spotsize", lamp->spotsize);
    }
    if (lamp->hasSpotBlend) {
        node->mMetaData->Add("$light.blend.spotblend", lamp->spotblend);
    }
    if (lamp->hasFalloff) {
        node->mMetaData->Add("$light.blend.falloffType", static_cast<int32_t>(lamp->falloff_type));
    }
    if (lamp->hasAtt1) {
        node->mMetaData->Add("$light.blend.att1", lamp->att1);
    }
    if (lamp->hasAtt2) {
        node->mMetaData->Add("$light.blend.att2", lamp->att2);
    }
    if (lamp->hasAreaSize) {
        node->mMetaData->Add("$light.blend.areaSize", lamp->area_size);
        node->mMetaData->Add("$light.blend.areaSizeY", lamp->area_sizey);
    }
    if (lamp->hasAreaShape) {
        node->mMetaData->Add("$light.blend.areaShape", static_cast<int32_t>(lamp->area_shape));
    }
    if (lamp->hasSunAngle && lamp->type == Lamp::Type_Sun) {
        node->mMetaData->Add("$light.blend.sunAngle", lamp->sun_angle);
    }
    constexpr int kLaUnnormalized = 1 << 25;
    float rnaRadius = 0.f;
    const bool haveRnaRadius = BlendLampRadiusDnaToRna(*lamp, db, rnaRadius);
    if (haveRnaRadius) {
        node->mMetaData->Add("$light.blend.radius", rnaRadius);
    }
    if (lamp->hasExposure) {
        node->mMetaData->Add("$light.blend.exposure", lamp->exposure);
    }
    if (lamp->hasMode) {
        const bool unnormalized = (lamp->mode & kLaUnnormalized) != 0;
        if (unnormalized || haveRnaRadius || lamp->hasExposure) {
            node->mMetaData->Add("$light.blend.normalize", !unnormalized);
        }
        const bool castShadow = BlendLampCastShadowRna(lamp, db);
        node->mMetaData->Add("$light.blend.castShadow", castShadow);
        node->mMetaData->Add("$light.blend.useShadow", castShadow);
    }
}

/**
 * Engine / render IDProperty group whitelist (Cycles / Hydra Storm / rare eevee IDProp).
 * Addon junk (blenderkit, SunPos, …) stays out — Presence only for these names.
 */
static bool BlendIdPropIsEngineGroupName(const char *name) {
    if (name == nullptr || name[0] == '\0') {
        return false;
    }
    static const char *kNames[] = {
        "cycles",
        "cycles_curves",
        "cycles_visibility",
        "cycles_custom",
        "hydra_storm",
        "eevee",
        "arnold",
        "renderman",
        "luxcore",
        "octane",
        "appleseed",
        "rpr",
        "hydra",
        nullptr
    };
    for (const char **p = kNames; *p; ++p) {
        if (BlendCStrEq(name, *p, 64)) {
            return true;
        }
    }
    return false;
}

static bool BlendIdPropToRapidJson(const Assimp::Blender::IDProperty *p, rapidjson::Value &out,
        rapidjson::Document::AllocatorType &a);

static bool BlendIdPropGroupToObject(const Assimp::Blender::IDProperty *group, rapidjson::Value &out,
        rapidjson::Document::AllocatorType &a) {
    using namespace Assimp::Blender;
    if (group == nullptr || group->type != IDProperty::Type_Group) {
        return false;
    }
    out.SetObject();
    bool any = false;
    BlendPtrVisit blendVisit34;
    for (std::shared_ptr<ElemBase> e = group->data.group.first; e && blendVisit34.enter(e.get());) {
        if (!BlendElemConvertedHullIs(*e, "IDProperty") &&
                (e->dna_type == nullptr || !BlendCStrEq(e->dna_type, "IDProperty"))) {
            break;
        }
        const IDProperty *child = static_cast<const IDProperty *>(e.get());
        rapidjson::Value childVal;
        if (BlendIdPropToRapidJson(child, childVal, a) && child->name[0] != '\0') {
            rapidjson::Value k(child->name, a);
            out.AddMember(k, childVal, a);
            any = true;
        }
        e = child->next;
    }
    return any;
}

static bool BlendIdPropToRapidJson(const Assimp::Blender::IDProperty *p, rapidjson::Value &out,
        rapidjson::Document::AllocatorType &a) {
    using namespace Assimp::Blender;
    if (p == nullptr) {
        return false;
    }
    switch (p->type) {
    case IDProperty::Type_String:
        if (!p->hasString) {
            return false;
        }
        if (p->subtype == 1) {
            out.SetArray();
            for (unsigned char c : p->str)
                out.PushBack(static_cast<unsigned>(c), a);
        } else if (p->subtype == 0) {
            out.SetString(p->str.c_str(), static_cast<rapidjson::SizeType>(p->str.size()), a);
        } else {
            return false;
        }
        return true;
    case IDProperty::Type_Int:
        out.SetInt(p->data.val);
        return true;
    case IDProperty::Type_Float: {
        float f = 0.f;
        if (!BlendIdPropAsFloat(p, f)) {
            return false;
        }
        out.SetDouble(f);
        return true;
    }
    case IDProperty::Type_Double: {
        double d = 0.0;
        const int bits[2] = { p->data.val, p->data.val2 };
        std::memcpy(&d, bits, sizeof(d));
        out.SetDouble(d);
        return true;
    }
    case IDProperty::Type_Group:
        return BlendIdPropGroupToObject(p, out, a);
    case IDProperty::Type_Array:
        if (!p->hasArray) return false;
        out.SetArray();
        if (p->subtype == IDProperty::Array_Int || p->subtype == IDProperty::Array_Boolean) {
            for (int v : p->intArray) {
                out.PushBack(v, a);
            }
            return true;
        }
        if (p->subtype == IDProperty::Array_Float) {
            for (float v : p->floatArray) {
                out.PushBack(v, a);
            }
            return true;
        }
        if (p->subtype == IDProperty::Array_Double) {
            for (double v : p->doubleArray) {
                out.PushBack(v, a);
            }
            return true;
        }
        return false;
    default:
        return false;
    }
}

/**
 * Compare FileGlobal version to Cycles addon version_update.py tuples
 * (major, minor, subversion) as bpy.data.version.
 */
static bool BlendFileVersionLessEqual(const Assimp::Blender::FileDatabase &db, int maj, int min,
        int sub) {
    const int ver = db.blender_file_version;
    const int s = db.has_blender_file_subversion ? db.blender_file_subversion : 0;
    const int fmaj = ver / 100;
    const int fmin = ver % 100;
    if (fmaj != maj) {
        return fmaj < maj;
    }
    if (fmin != min) {
        return fmin < min;
    }
    return s <= sub;
}

static bool BlendJsonObjectHasMember(const rapidjson::Value &obj, const char *key) {
    return obj.IsObject() && obj.FindMember(key) != obj.MemberEnd();
}

/**
 * 0al62: CyclesRenderSettings that live as RNA (not always in scene["cycles"] IDProp).
 * Mirror blender.git intern/cycles/blender/addon/version_update.py fills when the
 * IDProp key is absent - same effective RNA Blender exposes after load. Do not invent
 * current PropertyGroup defaults for unset keys (e.g. light_sampling_threshold 0.01).
 */
static void BlendApplyCyclesRenderSettingsVersioning(rapidjson::Value &cycles,
        rapidjson::Document::AllocatorType &a, const Assimp::Blender::FileDatabase &db,
        const Assimp::Blender::RenderData &rd) {
    using Assimp::Blender::BlendJsonAddBool;
    using Assimp::Blender::BlendJsonAddDouble;
    using Assimp::Blender::BlendJsonAddInt;
    using Assimp::Blender::BlendJsonAddString;
    if (!cycles.IsObject()) {
        cycles.SetObject();
    }

    // <= (2, 76, 8): samples / preview_samples default 10 when unset.
    if (BlendFileVersionLessEqual(db, 2, 76, 8)) {
        if (!BlendJsonObjectHasMember(cycles, "samples")) {
            BlendJsonAddInt(cycles, a, "samples", 10);
        }
        if (!BlendJsonObjectHasMember(cycles, "preview_samples")) {
            BlendJsonAddInt(cycles, a, "preview_samples", 10);
        }
        if (!BlendJsonObjectHasMember(cycles, "pixel_filter_type") &&
                !BlendJsonObjectHasMember(cycles, "filter_type")) {
            BlendJsonAddString(cycles, a, "pixel_filter_type", "GAUSSIAN");
        }
    }

    // <= (2, 76, 10): map legacy filter_type int -> pixel_filter_type.
    if (BlendFileVersionLessEqual(db, 2, 76, 10) &&
            !BlendJsonObjectHasMember(cycles, "pixel_filter_type")) {
        auto it = cycles.FindMember("filter_type");
        if (it != cycles.MemberEnd() && it->value.IsInt()) {
            const int ft = it->value.GetInt();
            if (ft == 0) {
                BlendJsonAddString(cycles, a, "pixel_filter_type", "BOX");
            } else if (ft == 1) {
                BlendJsonAddString(cycles, a, "pixel_filter_type", "GAUSSIAN");
            }
        }
    }

    // <= (2, 78, 2): unset light_sampling_threshold -> 0.0 (pre-default-change).
    if (BlendFileVersionLessEqual(db, 2, 78, 2) &&
            !BlendJsonObjectHasMember(cycles, "light_sampling_threshold")) {
        BlendJsonAddDouble(cycles, a, "light_sampling_threshold", 0.0);
    }

    // <= (3, 0, 25): samples 128 / adaptive false when unset; square-samples expand.
    if (BlendFileVersionLessEqual(db, 3, 0, 25)) {
        if (!BlendJsonObjectHasMember(cycles, "samples")) {
            BlendJsonAddInt(cycles, a, "samples", 128);
        }
        if (!BlendJsonObjectHasMember(cycles, "preview_samples")) {
            BlendJsonAddInt(cycles, a, "preview_samples", 32);
        }
        if (!BlendJsonObjectHasMember(cycles, "use_adaptive_sampling")) {
            BlendJsonAddBool(cycles, a, "use_adaptive_sampling", false);
        }
        bool useSquare = false;
        auto sq = cycles.FindMember("use_square_samples");
        if (sq != cycles.MemberEnd()) {
            if (sq->value.IsBool()) {
                useSquare = sq->value.GetBool();
            } else if (sq->value.IsInt()) {
                useSquare = sq->value.GetInt() != 0;
            }
        }
        if (useSquare) {
            auto mulInt = [&](const char *key) {
                auto it = cycles.FindMember(key);
                if (it != cycles.MemberEnd() && it->value.IsInt()) {
                    const int v = it->value.GetInt();
                    it->value.SetInt(v * v);
                }
            };
            mulInt("samples");
            mulInt("preview_samples");
        }
    }

    // <= (3, 5, 3): unset use_light_tree -> false for existing scenes.
    if (BlendFileVersionLessEqual(db, 3, 5, 3) &&
            !BlendJsonObjectHasMember(cycles, "use_light_tree")) {
        BlendJsonAddBool(cycles, a, "use_light_tree", false);
    }

    // DNA RenderData.gauss -> RNA render.filter_size / Cycles filter_width when Present.
    if (rd.hasGauss) {
        if (!BlendJsonObjectHasMember(cycles, "filter_width")) {
            BlendJsonAddDouble(cycles, a, "filter_width", rd.gauss);
        }
        if (!BlendJsonObjectHasMember(cycles, "filter_size")) {
            BlendJsonAddDouble(cycles, a, "filter_size", rd.gauss);
        }
    }
}

/**
 * Map Cycles EmissionSampling JSON (int or enum name) to 0..4.
 * Host readEnum accepts int only (NONE/AUTO/FRONT/BACK/FRONT_BACK).
 */
static bool BlendCyclesEmissionSamplingToInt(const rapidjson::Value &v, int &out) {
    if (v.IsInt()) {
        const int i = v.GetInt();
        if (i >= 0 && i <= 4) {
            out = i;
            return true;
        }
        return false;
    }
    if (v.IsString()) {
        const char *s = v.GetString();
        if (BlendCStrEq(s, "NONE")) {
            out = 0;
            return true;
        }
        if (BlendCStrEq(s, "AUTO")) {
            out = 1;
            return true;
        }
        if (BlendCStrEq(s, "FRONT")) {
            out = 2;
            return true;
        }
        if (BlendCStrEq(s, "BACK")) {
            out = 3;
            return true;
        }
        if (BlendCStrEq(s, "FRONT_BACK")) {
            out = 4;
            return true;
        }
    }
    return false;
}

/**
 * 0al65: materials[].cycles.emission_sampling as int 0..4 (Presence).
 * - Normalize IDProp enum string/int when Present.
 * - version_update.py <= (3,5,3): sample_as_light false -> NONE (0).
 * - Omit when unread (do not invent AUTO).
 */
static void BlendApplyCyclesMaterialSettingsVersioning(rapidjson::Value &cycles,
        rapidjson::Document::AllocatorType &a, const Assimp::Blender::FileDatabase &db) {
    using Assimp::Blender::BlendJsonAddInt;
    if (!cycles.IsObject()) {
        cycles.SetObject();
    }

    auto esIt = cycles.FindMember("emission_sampling");
    if (esIt != cycles.MemberEnd()) {
        int es = 0;
        if (BlendCyclesEmissionSamplingToInt(esIt->value, es)) {
            if (!esIt->value.IsInt() || esIt->value.GetInt() != es) {
                esIt->value.SetInt(es);
            }
        } else {
            cycles.RemoveMember(esIt);
        }
    }

    // blender.git version_update.py: if version <= (3, 5, 3) and not
    // cmat.get("sample_as_light", True): emission_sampling = NONE.
    if (BlendFileVersionLessEqual(db, 3, 5, 3) &&
            !BlendJsonObjectHasMember(cycles, "emission_sampling")) {
        auto sal = cycles.FindMember("sample_as_light");
        if (sal != cycles.MemberEnd()) {
            bool asLight = true;
            bool have = false;
            if (sal->value.IsBool()) {
                asLight = sal->value.GetBool();
                have = true;
            } else if (sal->value.IsInt()) {
                asLight = sal->value.GetInt() != 0;
                have = true;
            }
            if (have && !asLight) {
                BlendJsonAddInt(cycles, a, "emission_sampling", 0);
            }
        }
    }
}

void BlendAnnotateCyclesMaterialEnums(rapidjson::Value &cycles, rapidjson::Document::AllocatorType &a);

/** Ensure materials[].cycles emission_sampling Presence after engine IDProp dump. */
static void BlendEmitMaterialCyclesWithVersioning(rapidjson::Value &mjson,
        rapidjson::Document::AllocatorType &a, const Assimp::Blender::FileDatabase &db) {
    if (!mjson.IsObject()) {
        return;
    }
    rapidjson::Value cycles(rapidjson::kObjectType);
    auto it = mjson.FindMember("cycles");
    if (it != mjson.MemberEnd() && it->value.IsObject()) {
        cycles = it->value;
        mjson.RemoveMember(it);
    }
    BlendApplyCyclesMaterialSettingsVersioning(cycles, a, db);
    BlendAnnotateCyclesMaterialEnums(cycles, a);
    if (!cycles.ObjectEmpty()) {
        rapidjson::Value k("cycles", a);
        mjson.AddMember(k, cycles, a);
    }
}

/** Ensure BLEND_scene.cycles exists, apply 0al62 versioning fills onto it. */
static void BlendEmitSceneCyclesWithVersioning(rapidjson::Value &blendScene,
        rapidjson::Document::AllocatorType &a, const Assimp::Blender::FileDatabase &db,
        const Assimp::Blender::RenderData &rd) {
    using Assimp::Blender::BlendJsonAddDouble;
    rapidjson::Value cycles(rapidjson::kObjectType);
    auto it = blendScene.FindMember("cycles");
    if (it != blendScene.MemberEnd() && it->value.IsObject()) {
        cycles = it->value;
        blendScene.RemoveMember(it);
    }
    BlendApplyCyclesRenderSettingsVersioning(cycles, a, db, rd);
    if (!cycles.ObjectEmpty()) {
        rapidjson::Value k("cycles", a);
        blendScene.AddMember(k, cycles, a);
    }
    // Also surface DNA filter_size on BLEND_scene for Host render.filter_size maps.
    if (rd.hasGauss && !BlendJsonObjectHasMember(blendScene, "filter_size")) {
        BlendJsonAddDouble(blendScene, a, "filter_size", rd.gauss);
    }
}

/** Add whitelisted engine IDProp groups from @p root onto @p dest (Presence only). */
static void BlendEmitEngineIdPropGroups(const Assimp::Blender::IDProperty *root, rapidjson::Value &dest,
        rapidjson::Document::AllocatorType &a) {
    using namespace Assimp::Blender;
    if (root == nullptr || root->type != IDProperty::Type_Group || !dest.IsObject()) {
        return;
    }
    // Root itself may be a named engine group (rare) or a container of children.
    if (BlendIdPropIsEngineGroupName(root->name)) {
        rapidjson::Value obj;
        if (BlendIdPropGroupToObject(root, obj, a) && !obj.ObjectEmpty()) {
            rapidjson::Value k(root->name, a);
            auto found = dest.FindMember(k);
            if (found != dest.MemberEnd()) {
                dest.RemoveMember(found);
            }
            dest.AddMember(k, obj, a);
        }
        return;
    }
    BlendPtrVisit blendVisit35;
    for (std::shared_ptr<ElemBase> e = root->data.group.first; e && blendVisit35.enter(e.get());) {
        if (!BlendElemConvertedHullIs(*e, "IDProperty") &&
                (e->dna_type == nullptr || !BlendCStrEq(e->dna_type, "IDProperty"))) {
            break;
        }
        const IDProperty *child = static_cast<const IDProperty *>(e.get());
        if (BlendIdPropIsEngineGroupName(child->name) && child->type == IDProperty::Type_Group) {
            rapidjson::Value obj;
            if (BlendIdPropGroupToObject(child, obj, a) && !obj.ObjectEmpty()) {
                rapidjson::Value k(child->name, a);
                auto found = dest.FindMember(k);
                if (found != dest.MemberEnd()) {
                    dest.RemoveMember(found);
                }
                dest.AddMember(k, obj, a);
            }
        }
        e = child->next;
    }
}

/** DNA SceneEEVEE → JSON object (Presence fields only). */
static void BlendEmitSceneEeveeDna(const Assimp::Blender::SceneEEVEE &ee, rapidjson::Value &dest,
        rapidjson::Document::AllocatorType &a) {
    using Assimp::Blender::BlendJsonAddBool;
    using Assimp::Blender::BlendJsonAddDouble;
    using Assimp::Blender::BlendJsonAddInt;
    using Assimp::Blender::BlendJsonAddMember;
    const auto &p = ee.present;
    rapidjson::Value obj(rapidjson::kObjectType);
    auto addInt = [&](const char *k, int v) {
        if (p.count(k) != 0) {
            BlendJsonAddInt(obj, a, k, v);
        }
    };
    auto addF = [&](const char *k, float v) {
        if (p.count(k) != 0) {
            BlendJsonAddDouble(obj, a, k, v);
        }
    };
    addInt("flag", ee.flag);
    if (p.count("flag") != 0) {
        // Authored DNA eSceneEEVEE_Flag bits (not invented defaults).
        BlendJsonAddBool(obj, a, "volumetric_shadows", (ee.flag & (1 << 2)) != 0);
        BlendJsonAddBool(obj, a, "gtao_enabled", (ee.flag & (1 << 4)) != 0);
        BlendJsonAddBool(obj, a, "taa_reprojection", (ee.flag & (1 << 11)) != 0);
        BlendJsonAddBool(obj, a, "ssr_enabled", (ee.flag & (1 << 14)) != 0);
        BlendJsonAddBool(obj, a, "gi_autobake", (ee.flag & (1 << 19)) != 0);
        BlendJsonAddBool(obj, a, "overscan_enabled", (ee.flag & (1 << 21)) != 0);
        BlendJsonAddBool(obj, a, "dof_jitter", (ee.flag & (1 << 23)) != 0);
        BlendJsonAddBool(obj, a, "shadow_enabled", (ee.flag & (1 << 24)) != 0);
        BlendJsonAddBool(obj, a, "raytrace_options_split", (ee.flag & (1 << 25)) != 0);
        BlendJsonAddBool(obj, a, "shadow_jittered_viewport", (ee.flag & (1 << 26)) != 0);
        BlendJsonAddBool(obj, a, "volume_custom_range", (ee.flag & (1 << 27)) != 0);
        BlendJsonAddBool(obj, a, "fast_gi_enabled", (ee.flag & (1 << 28)) != 0);
    }
    addInt("gi_diffuse_bounces", ee.gi_diffuse_bounces);
    addInt("gi_cubemap_resolution", ee.gi_cubemap_resolution);
    addInt("gi_visibility_resolution", ee.gi_visibility_resolution);
    addF("gi_glossy_clamp", ee.gi_glossy_clamp);
    addInt("gi_irradiance_pool_size", ee.gi_irradiance_pool_size);
    addInt("taa_samples", ee.taa_samples);
    addInt("taa_render_samples", ee.taa_render_samples);
    addF("volumetric_start", ee.volumetric_start);
    addF("volumetric_end", ee.volumetric_end);
    addInt("volumetric_tile_size", ee.volumetric_tile_size);
    addInt("volumetric_samples", ee.volumetric_samples);
    addF("volumetric_sample_distribution", ee.volumetric_sample_distribution);
    addF("volumetric_light_clamp", ee.volumetric_light_clamp);
    addInt("volumetric_shadow_samples", ee.volumetric_shadow_samples);
    addInt("volumetric_ray_depth", ee.volumetric_ray_depth);
    addF("gtao_distance", ee.gtao_distance);
    addF("gtao_thickness", ee.gtao_thickness);
    addF("fast_gi_bias", ee.fast_gi_bias);
    addInt("fast_gi_resolution", ee.fast_gi_resolution);
    addInt("fast_gi_step_count", ee.fast_gi_step_count);
    addInt("fast_gi_ray_count", ee.fast_gi_ray_count);
    addF("fast_gi_quality", ee.fast_gi_quality);
    addF("fast_gi_distance", ee.fast_gi_distance);
    addF("fast_gi_thickness_near", ee.fast_gi_thickness_near);
    if (p.count("fast_gi_method") != 0) {
        BlendJsonAddInt(obj, a, "fast_gi_method", static_cast<int>(ee.fast_gi_method));
    }
    addF("bokeh_overblur", ee.bokeh_overblur);
    addF("bokeh_max_size", ee.bokeh_max_size);
    addF("bokeh_threshold", ee.bokeh_threshold);
    addF("bokeh_neighbor_max", ee.bokeh_neighbor_max);
    addInt("motion_blur_samples", ee.motion_blur_samples);
    addInt("motion_blur_max", ee.motion_blur_max);
    addInt("motion_blur_steps", ee.motion_blur_steps);
    addInt("motion_blur_position_deprecated", ee.motion_blur_position_deprecated);
    addF("motion_blur_shutter_deprecated", ee.motion_blur_shutter_deprecated);
    addF("motion_blur_depth_scale", ee.motion_blur_depth_scale);
    addInt("shadow_cube_size_deprecated", ee.shadow_cube_size_deprecated);
    addInt("shadow_pool_size", ee.shadow_pool_size);
    addInt("shadow_ray_count", ee.shadow_ray_count);
    addInt("shadow_step_count", ee.shadow_step_count);
    addF("shadow_resolution_scale", ee.shadow_resolution_scale);
    addF("clamp_surface_direct", ee.clamp_surface_direct);
    addF("clamp_surface_indirect", ee.clamp_surface_indirect);
    addF("clamp_volume_direct", ee.clamp_volume_direct);
    addF("clamp_volume_indirect", ee.clamp_volume_indirect);
    addF("direct_light_intensity", ee.direct_light_intensity);
    addF("indirect_light_intensity", ee.indirect_light_intensity);
    addInt("ray_tracing_method", ee.ray_tracing_method);
    if (p.count("ray_tracing_options") != 0) {
        const auto &rt = ee.ray_tracing_options;
        const auto &rp = rt.present;
        rapidjson::Value ro(rapidjson::kObjectType);
        auto addRtI = [&](const char *k, int v) {
            if (rp.count(k) != 0) {
                BlendJsonAddInt(ro, a, k, v);
            }
        };
        auto addRtF = [&](const char *k, float v) {
            if (rp.count(k) != 0) {
                BlendJsonAddDouble(ro, a, k, v);
            }
        };
        addRtF("screen_trace_quality", rt.screen_trace_quality);
        addRtF("screen_trace_thickness", rt.screen_trace_thickness);
        addRtF("trace_max_roughness", rt.trace_max_roughness);
        addRtI("resolution_scale", rt.resolution_scale);
        addRtI("flag", rt.flag);
        addRtI("denoise_stages", rt.denoise_stages);
        addRtF("backface_radiance_scale", rt.backface_radiance_scale);
        if (!ro.ObjectEmpty()) {
            BlendJsonAddMember(obj, a, "ray_tracing_options", std::move(ro));
        }
    }
    addF("overscan", ee.overscan);
    addF("light_threshold", ee.light_threshold);
    addF("time_limit", ee.time_limit);
    if (!obj.ObjectEmpty()) {
        rapidjson::Value k("eevee", a);
        dest.AddMember(k, obj, a);
    }
}

/** DNA SceneHydra → JSON object. */
static void BlendEmitSceneHydraDna(const Assimp::Blender::SceneHydra &hy, rapidjson::Value &dest,
        rapidjson::Document::AllocatorType &a) {
    using Assimp::Blender::BlendJsonAddInt;
    using Assimp::Blender::BlendJsonAddString;
    if (!hy.hasExportMethod) {
        return;
    }
    rapidjson::Value obj(rapidjson::kObjectType);
    BlendJsonAddInt(obj, a, "export_method", hy.export_method);
    const char *lab = nullptr;
    switch (hy.export_method) {
    case Assimp::Blender::SceneHydra::Export_Hydra: lab = "HYDRA"; break;
    case Assimp::Blender::SceneHydra::Export_Usd: lab = "USD"; break;
    default: break;
    }
    if (lab != nullptr) {
        BlendJsonAddString(obj, a, "export_method_kind", lab);
    }
    rapidjson::Value k("hydra", a);
    dest.AddMember(k, obj, a);
}

/** Attach ID.id.properties engine groups as a patch onto light/camera extras map. */
static void BlendMergeEngineIdPropsOntoExtras(Assimp::Blender::BlendJsonExtraMap &extras,
        const std::string &key, const Assimp::Blender::IDProperty *root) {
    if (root == nullptr) {
        return;
    }
    rapidjson::Document patch;
    patch.SetObject();
    BlendEmitEngineIdPropGroups(root, patch, patch.GetAllocator());
    if (!patch.ObjectEmpty()) {
        Assimp::Blender::BlendJsonMergeExtraMap(extras, key, patch);
    }
}

/** World Cycles sampling_method / sample_map_resolution from ID.properties (Presence). */
static void BlendAppendWorldCyclesSampling(const Assimp::Blender::World &world, rapidjson::Value &obj,
        rapidjson::Document::AllocatorType &a) {
    using namespace Assimp::Blender;
    const IDProperty *root = world.id.properties.get();
    if (root == nullptr) {
        return;
    }
    const IDProperty *cycles = nullptr;
    if (root->type == IDProperty::Type_Group) {
        if (BlendDnaCStrEq(root->name, "cycles")) {
            cycles = root;
        } else {
            cycles = BlendIdPropChildByName(root, "cycles");
        }
    }
    if (cycles == nullptr) {
        return;
    }
    const IDProperty *method = BlendIdPropChildByName(cycles, "sampling_method");
    const IDProperty *mapRes = BlendIdPropChildByName(cycles, "sample_map_resolution");
    if (method != nullptr) {
        const char *label = nullptr;
        if (method->type == IDProperty::Type_String && !method->str.empty()) {
            label = method->str.c_str();
        } else if (method->type == IDProperty::Type_Int) {
            // Cycles enum: NONE=0 AUTOMATIC=1 MANUAL=2 (RNA cycles.sampling_method).
            switch (method->data.val) {
            case 0: label = "NONE"; break;
            case 1: label = "AUTOMATIC"; break;
            case 2: label = "MANUAL"; break;
            default: break;
            }
        }
        if (label != nullptr) {
            BlendJsonAddString(obj, a, "samplingMethod", label);
        }
    }
    if (mapRes != nullptr && mapRes->type == IDProperty::Type_Int) {
        BlendJsonAddInt(obj, a, "sampleMapResolution", mapRes->data.val);
    }
}

/**
 * 0al13: Pre-2.80 hair thickness from ParticleSettings.id.properties["cycles"]
 * when DNA rad_* / shape_flag unresolved (Blender versioning_280 contract).
 */
static void BlendAppendParticleCyclesThickness(const Assimp::Blender::ParticleSettings &p,
        rapidjson::Value &settings, rapidjson::Document::AllocatorType &a) {
    using namespace Assimp::Blender;
    const bool needRoot = !p.hasRadRoot;
    const bool needTip = !p.hasRadTip;
    const bool needScale = !p.hasRadScale;
    const bool needShape = !p.hasShape;
    const bool needClose = !p.hasShapeFlag;
    if (!needRoot && !needTip && !needScale && !needShape && !needClose) {
        return;
    }
    const IDProperty *cycles = BlendIdPropNamedGroup(p.id.properties.get(), "cycles");
    if (cycles == nullptr) {
        return;
    }
    const IDProperty *rootW = BlendIdPropChildByName(cycles, "root_width");
    const IDProperty *tipW = BlendIdPropChildByName(cycles, "tip_width");
    const IDProperty *radScale = BlendIdPropChildByName(cycles, "radius_scale");
    const IDProperty *shapeP = BlendIdPropChildByName(cycles, "shape");
    const IDProperty *closeP = BlendIdPropChildByName(cycles, "use_closetip");

    float root = 0.f, tip = 0.f, scale = 0.f, shape = 0.f;
    const bool haveRoot = needRoot && BlendIdPropAsFloat(rootW, root);
    const bool haveTip = needTip && BlendIdPropAsFloat(tipW, tip);
    const bool haveScale = needScale && BlendIdPropAsFloat(radScale, scale);
    const bool haveShape = needShape && BlendIdPropAsFloat(shapeP, shape);
    bool closeTip = false;
    bool haveClose = false;
    if (needClose && closeP != nullptr) {
        haveClose = BlendIdPropAsBool(closeP, closeTip);
    }

    if (haveRoot) {
        BlendJsonAddDouble(settings, a, "rad_root", root);
        BlendJsonAddDouble(settings, a, "root_radius", root);
    }
    if (haveTip) {
        BlendJsonAddDouble(settings, a, "rad_tip", tip);
        BlendJsonAddDouble(settings, a, "tip_radius", tip);
    }
    if (haveScale) {
        BlendJsonAddDouble(settings, a, "rad_scale", scale);
        BlendJsonAddDouble(settings, a, "radius_scale", scale);
    }
    if (haveShape) {
        BlendJsonAddDouble(settings, a, "shape", shape);
    }
    if (haveClose) {
        BlendJsonAddBool(settings, a, "use_close_tip", closeTip);
    }
}

/**
 * 0al13 / full shade-module: CyclesCurveRenderSettings from
 * Scene.id.properties["cycles_curves"]. Emit nested `cycles_curves{}` with all
 * Present IDProp children (blender.git PropertyGroup fields across 2.x-5.x),
 * plus flat aliases cycles_curves_shape / cycles_curves_subdivisions for Hosts
 * that already consume those keys. Distinct from DNA RenderData.hair_type.
 */
static void BlendAppendSceneCyclesCurves(const Assimp::Blender::Scene &in, rapidjson::Value &obj,
        rapidjson::Document::AllocatorType &a) {
    using namespace Assimp::Blender;
    const IDProperty *cc = BlendIdPropNamedGroup(in.id.properties.get(), "cycles_curves");
    if (cc == nullptr) {
        return;
    }
    // Full module Presence dump (do not drop keys already emitted via engine merge).
    if (!BlendJsonObjectHasMember(obj, "cycles_curves")) {
        rapidjson::Value mod;
        if (BlendIdPropGroupToObject(cc, mod, a) && mod.IsObject() && !mod.ObjectEmpty()) {
            BlendJsonAddMember(obj, a, "cycles_curves", std::move(mod));
        }
    }
    const IDProperty *shape = BlendIdPropChildByName(cc, "shape");
    if (shape != nullptr) {
        if (shape->type == IDProperty::Type_String && !shape->str.empty()) {
            std::string s = shape->str;
            for (char &c : s) {
                c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            }
            BlendJsonAddString(obj, a, "cycles_curves_shape", s);
        } else {
            int code = -1;
            if (BlendIdPropAsInt(shape, code)) {
                // Cycles enum_curve_shape order: RIBBONS, THICK, THICK_LINEAR.
                const char *lab = nullptr;
                switch (code) {
                case 0: lab = "ribbons"; break;
                case 1: lab = "thick"; break;
                case 2: lab = "thick_linear"; break;
                default: break;
                }
                if (lab != nullptr) {
                    BlendJsonAddString(obj, a, "cycles_curves_shape", lab);
                }
            }
        }
    }
    const IDProperty *subdiv = BlendIdPropChildByName(cc, "subdivisions");
    int subdivVal = 0;
    if (BlendIdPropAsInt(subdiv, subdivVal)) {
        BlendJsonAddInt(obj, a, "cycles_curves_subdivisions", subdivVal);
    }
}

void BlendEmitWorldEnv(const Assimp::Blender::Scene &in, Assimp::Blender::ConversionData &conv) {
    using namespace Assimp::Blender;
    conv.worldEnv.SetNull();
    conv.worldShaderNetwork.SetNull();
    if (!in.world) {
        return;
    }
    if (in.world->nodetree) {
        conv.worldShaderNetwork =
                BlendBuildShaderNetworkJson(BlendGraphCacheGet(conv, *in.world->nodetree), BlendShaderNetRoot::World, &conv.db, &conv);
    }
    const BlendWorldEnvFlat flat = BlendFlattenWorldNodes(*in.world, conv);
    // Equirect / solid body, and/or Cycles sampling Presence (no invent) — RapidJSON emit.
    rapidjson::Document doc;
    doc.SetObject();
    auto &a = doc.GetAllocator();

    bool haveBody = false;
    if (flat.img != nullptr) {
        aiString embedName;
        int embedIndex = -1;
        if (BlendEnsureEmbeddedImage(flat.img, conv, embedName, &embedIndex)) {
            haveBody = true;
            const char *disp = BlendImageDisplayPath(flat.img);
            if (flat.img->name[0] != '\0') {
                BlendJsonAddStringN(doc, a, "image", flat.img->name + 2, MaxNameLen - 2);
            }
            if (disp != nullptr && disp[0] != '\0') {
                BlendJsonAddString(doc, a, "path", disp);
            }
            if (embedIndex >= 0) {
                const std::string emb = std::string("*") + std::to_string(embedIndex);
                BlendJsonAddString(doc, a, "embed", emb);
            }
            BlendJsonAddString(doc, a, "projection", "equirectangular");
        } else {
            // Image Present but embed failed — do not invent solid from linked Color.
            // Still allow cycles sampling keys below if Present.
        }
    } else if (flat.hasColor || flat.hasStrength) {
        // Solid Background World-IR (classroom-style: Color+Strength, no Env tex).
        haveBody = true;
        BlendJsonAddString(doc, a, "projection", "solid");
        if (flat.hasColor) {
            BlendJsonAddFloat3(doc, a, "color", flat.color[0], flat.color[1], flat.color[2]);
        }
    }
    if (haveBody && flat.hasStrength) {
        BlendJsonAddDouble(doc, a, "strength", flat.strength);
    }

    const rapidjson::SizeType beforeCycles = doc.MemberCount();
    BlendAppendWorldCyclesSampling(*in.world, doc, a);
    const bool haveCycles = doc.MemberCount() > beforeCycles;
    if (!haveBody && !haveCycles) {
        return;
    }
    conv.worldEnv = std::move(doc);
}

void BlendEmitLineStyleNetworks(Assimp::Blender::ConversionData &conv) {
    using namespace Assimp::Blender;
    conv.lineStyleJsonEntries.clear();
    const auto it = conv.db.dna.indices.find("FreestyleLineStyle");
    if (it == conv.db.dna.indices.end()) {
        return;
    }
    const Structure &ss = conv.db.dna.structures[it->second];
    DNA::FactoryPair builders = conv.db.dna.GetBlobToStructureConverter(ss, conv.db);
    if (!builders.first || !builders.second) {
        return;
    }
    for (const FileBlockHead &bl : conv.db.entries) {
        if (bl.id != "LS" || bl.dna_index != it->second) {
            continue;
        }
        std::shared_ptr<FreestyleLineStyle> ls;
        conv.db.cache(ls).get(ss, ls, bl.address, 0);
        if (!ls) {
            const auto pold = conv.db.reader->GetCurrentPos();
            const Pointer prevScope = conv.db.active_id_scope;
            conv.db.reader->SetCurrentPos(bl.start);
            conv.db.active_id_scope = bl.address;
            std::shared_ptr<ElemBase> base = (ss.*builders.first)();
            ls = std::static_pointer_cast<FreestyleLineStyle>(base);
            conv.db.cache(ls).set(ss, ls, bl.address, 0);
            (ss.*builders.second)(base, conv.db);
            BlendElemBindConvertedHull(*base, ss.name.c_str(), ss.name.c_str());
            conv.db.active_id_scope = prevScope;
            conv.db.reader->SetCurrentPos(pold);
        }
        if (!ls || !ls->nodetree) {
            continue;
        }
        rapidjson::Document net =
                BlendBuildShaderNetworkJson(BlendGraphCacheGet(conv, *ls->nodetree), BlendShaderNetRoot::LineStyle, &conv.db, &conv);
        if (!BlendJsonHasContent(net)) {
            continue;
        }
        const char *lsName = (ls->id.name[0] != '\0' && ls->id.name[2] != '\0') ? ls->id.name + 2 : ls->id.name;
        rapidjson::Document lj;
        lj.SetObject();
        BlendJsonAddString(lj, lj.GetAllocator(), "name", lsName);
        BlendJsonAddCopied(lj, lj.GetAllocator(), "BLEND_shader_network", net);
        conv.lineStyleJsonEntries.push_back(std::move(lj));
    }
}

/** DNA NodeShaderOutputTarget (bNode.custom1 on Material/World Output). nullptr when unknown. */
const char *BlendShdOutputTargetName(int code) {
    switch (code) {
    case 0: return "ALL";
    case 1: return "EEVEE";
    case 2: return "CYCLES";
    default: return nullptr;
    }
}

/** DNA eNode_Flag NODE_DO_OUTPUT (active Material/World/Light/LineStyle Output). */
constexpr int kBlendNodeDoOutput = 1 << 6;

const char *BlendMaRampBlendTypeName(int code);

void BlendEmitOutputPresence(rapidjson::Value &nj, rapidjson::Document::AllocatorType &a,
        const Assimp::Blender::bNode &n) {
    using namespace Assimp::Blender;
    const bool hasTarget = BlendNodeIsOutput(n) || BlendNodeIsOutputWorld(n) || BlendNodeIsOutputLight(n);
    if (BlendNodeIsOutput(n)) {
        BlendJsonAddString(nj, a, "kind", "OutputMaterial");
    } else if (BlendNodeIsOutputWorld(n)) {
        BlendJsonAddString(nj, a, "kind", "OutputWorld");
    } else if (BlendNodeIsOutputLight(n)) {
        BlendJsonAddString(nj, a, "kind", "OutputLight");
    } else if (BlendNodeIsOutputLineStyle(n)) {
        BlendJsonAddString(nj, a, "kind", "OutputLineStyle");
    } else if (BlendNodeIsOutputAov(n)) {
        BlendJsonAddString(nj, a, "kind", "OutputAOV");
    } else {
        return;
    }
    if (hasTarget && n.hasCustom1) {
        BlendJsonAddInt(nj, a, "targetCode", static_cast<int>(n.custom1));
        if (const char *tg = BlendShdOutputTargetName(static_cast<int>(n.custom1))) {
            BlendJsonAddString(nj, a, "target", tg);
        }
    }
    if (BlendNodeIsOutputLineStyle(n) && n.hasCustom1) {
        // RNA mix_rgb on Line Style Output: custom1 = MA_RAMP_* (not SHD_OUTPUT_*).
        BlendJsonAddInt(nj, a, "blend_typeCode", static_cast<int>(n.custom1));
        if (const char *bt = BlendMaRampBlendTypeName(static_cast<int>(n.custom1))) {
            BlendJsonAddString(nj, a, "blend_type", bt);
        }
        BlendJsonAddBool(nj, a, "useAlpha", (n.custom2 & 1) != 0);
        BlendJsonAddBool(nj, a, "clamp", (n.custom2 & 2) != 0);
    }
    if (BlendNodeIsOutputAov(n) && n.storage && n.storage->dna_type != nullptr &&
            BlendElemConvertedHullIs(*(n.storage), "NodeShaderOutputAOV")) {
        const auto *aov = static_cast<const NodeShaderOutputAOV *>(n.storage.get());
        if (aov->name[0] != '\0') {
            BlendJsonAddString(nj, a, "aovName", aov->name);
        }
    }
    if (n.hasFlag) {
        BlendJsonAddInt(nj, a, "flag", n.flag);
        BlendJsonAddBool(nj, a, "isActiveOutput", (n.flag & kBlendNodeDoOutput) != 0);
    }
}

/** DNA MA_RAMP_* (MixRGB custom1 / NodeShaderMix.blend_type). nullptr when unknown. */
const char *BlendMaRampBlendTypeName(int code) {
    switch (code) {
    case 0: return "MIX";
    case 1: return "ADD";
    case 2: return "MULTIPLY";
    case 3: return "SUBTRACT";
    case 4: return "SCREEN";
    case 5: return "DIVIDE";
    case 6: return "DIFFERENCE";
    case 7: return "DARKEN";
    case 8: return "LIGHTEN";
    case 9: return "OVERLAY";
    case 10: return "DODGE";
    case 11: return "BURN";
    case 12: return "HUE";
    case 13: return "SATURATION";
    case 14: return "VALUE";
    case 15: return "COLOR";
    case 16: return "SOFT_LIGHT";
    case 17: return "LINEAR_LIGHT";
    case 18: return "EXCLUSION";
    default: return nullptr;
    }
}

/** DNA ColorBand.ipotype (COLBAND_INTERP_*). */
const char *BlendColorBandIpoTypeName(int code) {
    switch (code) {
    case 0: return "LINEAR";
    case 1: return "EASE";
    case 2: return "B_SPLINE";
    case 3: return "CARDINAL";
    case 4: return "CONSTANT";
    default: return nullptr;
    }
}

/** DNA ColorBand.color_mode (COLBAND_BLEND_*). */
const char *BlendColorBandColorModeName(int code) {
    switch (code) {
    case 0: return "RGB";
    case 1: return "HSV";
    case 2: return "HSL";
    default: return nullptr;
    }
}

/** DNA ColorBand.ipotype_hue (COLBAND_HUE_*). */
const char *BlendColorBandHueIpoName(int code) {
    switch (code) {
    case 0: return "NEAR";
    case 1: return "FAR";
    case 2: return "CW";
    case 3: return "CCW";
    default: return nullptr;
    }
}

/** Emit Mix blend_type / clamp Presence from MixRGB custom1/2 or NodeShaderMix storage. */
void BlendEmitMixBlendPresence(rapidjson::Value &nj, rapidjson::Document::AllocatorType &a,
        const Assimp::Blender::bNode &n) {
    using namespace Assimp::Blender;
    // Legacy MixRGB: custom1 = MA_RAMP_*; custom2 = SHD_MIXRGB_USE_ALPHA|CLAMP.
    if (BlendNodeIsMixRgbBlendType(n)) {
        BlendJsonAddInt(nj, a, "blend_typeCode", static_cast<int>(n.custom1));
        if (const char *bt = BlendMaRampBlendTypeName(static_cast<int>(n.custom1))) {
            BlendJsonAddString(nj, a, "blend_type", bt);
        }
        BlendJsonAddBool(nj, a, "useAlpha", (n.custom2 & 1) != 0);
        BlendJsonAddBool(nj, a, "clamp", (n.custom2 & 2) != 0);
        // Fac bakery path - Host should consume (no invent ADD/clamp).
        return;
    }
    // ShaderNodeMix color: blend_type in NodeShaderMix storage (custom1 = data_type).
    if (n.idname[0] == '\0' || !BlendDnaCStrEq(n.idname, "ShaderNodeMix")) {
        return;
    }
    if (!n.storage || n.storage->dna_type == nullptr ||
            !BlendElemConvertedHullIs(*(n.storage), "NodeShaderMix")) {
        return;
    }
    const auto *mix = static_cast<const NodeShaderMix *>(n.storage.get());
    // SOCK_RGBA = 2: only then blend_type is a color ramp mode. Omit otherwise (no invent).
    constexpr short kSockRgba = 2;
    if (!mix->hasDataType || mix->data_type != kSockRgba) {
        return;
    }
    if (mix->hasBlendType) {
        BlendJsonAddInt(nj, a, "blend_typeCode", static_cast<int>(mix->blend_type));
        if (const char *bt = BlendMaRampBlendTypeName(static_cast<int>(mix->blend_type))) {
            BlendJsonAddString(nj, a, "blend_type", bt);
        }
    }
    if (mix->hasClampFactor) {
        BlendJsonAddBool(nj, a, "clampFactor", mix->clamp_factor != 0);
    }
    if (mix->hasClampResult) {
        BlendJsonAddBool(nj, a, "clamp", mix->clamp_result != 0);
    }
    // Per-node optional: bag-level eval/host + assimpEval:false do not skip nodes.
    // Host Fac bakery may ignore modern Mix Color until wired (Presence still honest).
    BlendJsonAddString(nj, a, "hostEval", "optional");
}

/** DNA NODE_MATH_* (ShaderNodeMath.custom1). */
const char *BlendMathOperationName(int code) {
    switch (code) {
    case 0: return "ADD";
    case 1: return "SUBTRACT";
    case 2: return "MULTIPLY";
    case 3: return "DIVIDE";
    case 4: return "SINE";
    case 5: return "COSINE";
    case 6: return "TANGENT";
    case 7: return "ARCSINE";
    case 8: return "ARCCOSINE";
    case 9: return "ARCTANGENT";
    case 10: return "POWER";
    case 11: return "LOGARITHM";
    case 12: return "MINIMUM";
    case 13: return "MAXIMUM";
    case 14: return "ROUND";
    case 15: return "LESS_THAN";
    case 16: return "GREATER_THAN";
    case 17: return "MODULO";
    case 18: return "ABSOLUTE";
    case 19: return "ARCTAN2";
    case 20: return "FLOOR";
    case 21: return "CEIL";
    case 22: return "FRACTION";
    case 23: return "SQRT";
    case 24: return "INV_SQRT";
    case 25: return "SIGN";
    case 26: return "EXPONENT";
    case 27: return "RADIANS";
    case 28: return "DEGREES";
    case 29: return "SINH";
    case 30: return "COSH";
    case 31: return "TANH";
    case 32: return "TRUNC";
    case 33: return "SNAP";
    case 34: return "WRAP";
    case 35: return "COMPARE";
    case 36: return "MULTIPLY_ADD";
    case 37: return "PINGPONG";
    case 38: return "SMOOTH_MIN";
    case 39: return "SMOOTH_MAX";
    case 40: return "FLOORED_MODULO";
    default: return nullptr;
    }
}

/** DNA NODE_MAP_RANGE_* interpolation. */
const char *BlendMapRangeInterpName(int code) {
    switch (code) {
    case 0: return "LINEAR";
    case 1: return "STEPPED";
    case 2: return "SMOOTHSTEP";
    case 3: return "SMOOTHERSTEP";
    default: return nullptr;
    }
}

bool BlendNodeIsMath(const Assimp::Blender::bNode &n) {
    return n.idname[0] != '\0' && BlendDnaCStrEq(n.idname, "ShaderNodeMath");
}

bool BlendNodeIsMapRange(const Assimp::Blender::bNode &n) {
    return n.idname[0] != '\0' && BlendDnaCStrEq(n.idname, "ShaderNodeMapRange");
}

void BlendEmitMathMapRangePresence(rapidjson::Value &nj, rapidjson::Document::AllocatorType &a,
        const Assimp::Blender::bNode &n) {
    using namespace Assimp::Blender;
    if (BlendNodeIsMath(n)) {
        BlendJsonAddString(nj, a, "kind", "Math");
        BlendJsonAddInt(nj, a, "operationCode", static_cast<int>(n.custom1));
        if (const char *op = BlendMathOperationName(static_cast<int>(n.custom1))) {
            BlendJsonAddString(nj, a, "operation", op);
        }
        BlendJsonAddBool(nj, a, "clamp", (n.custom2 & 1) != 0);
        BlendJsonAddString(nj, a, "hostEval", "optional");
        return;
    }
    if (!BlendNodeIsMapRange(n)) {
        return;
    }
    BlendJsonAddString(nj, a, "kind", "MapRange");
    int interp = static_cast<int>(n.custom2);
    bool clamp = (n.custom1 != 0);
    if (n.storage && n.storage->dna_type != nullptr &&
            BlendElemConvertedHullIs(*(n.storage), "NodeMapRange")) {
        const auto *mr = static_cast<const NodeMapRange *>(n.storage.get());
        if (mr->hasInterpolationType) {
            interp = static_cast<int>(static_cast<unsigned char>(mr->interpolation_type));
        }
        if (mr->hasClamp) {
            clamp = (mr->clamp != 0);
        }
        if (mr->hasDataType) {
            BlendJsonAddInt(nj, a, "dataTypeCode", static_cast<int>(static_cast<unsigned char>(mr->data_type)));
        }
    }
    BlendJsonAddInt(nj, a, "interpolationCode", interp);
    if (const char *iname = BlendMapRangeInterpName(interp)) {
        BlendJsonAddString(nj, a, "interpolation", iname);
    }
    BlendJsonAddBool(nj, a, "clamp", clamp);
    BlendJsonAddString(nj, a, "hostEval", "optional");
}

bool BlendNodeIdIs(const Assimp::Blender::bNode &n, const char *idname) {
    return n.idname[0] != '\0' && BlendDnaCStrEq(n.idname, idname);
}

const char *BlendGlossyDistName(int code, bool allowAshikhmin, bool allowMultiGgx) {
    switch (code) {
    case 0: return "BECKMANN";
    case 2: return "GGX";
    case 3: return allowAshikhmin ? "ASHIKHMIN_SHIRLEY" : nullptr;
    case 4: return allowMultiGgx ? "MULTI_GGX" : nullptr;
    default: return nullptr;
    }
}

const char *BlendPrincipledDistName(int code) {
    switch (code) {
    case 2: return "GGX";
    case 4: return "MULTI_GGX";
    default: return nullptr;
    }
}

const char *BlendSubsurfaceMethodName(int code) {
    switch (code) {
    case 0: return "COMPATIBLE";
    case 1: return "CUBIC";
    case 2: return "GAUSSIAN";
    case 3: return "BURLEY";
    case 4: return "RANDOM_WALK_LEGACY";
    case 5: return "RANDOM_WALK_SKIN";
    case 6: return "RANDOM_WALK";
    default: return nullptr;
    }
}

const char *BlendScatterPhaseName(int code) {
    switch (code) {
    case 0: return "HENYEY_GREENSTEIN";
    case 1: return "FOURNIER_FORAND";
    case 2: return "DRAINE";
    case 3: return "RAYLEIGH";
    case 4: return "MIE";
    default: return nullptr;
    }
}

const char *BlendMappingTypeName(int code) {
    switch (code) {
    case 0: return "POINT";
    case 1: return "TEXTURE";
    case 2: return "VECTOR";
    case 3: return "NORMAL";
    default: return nullptr;
    }
}

const char *BlendVectorRotateTypeName(int code) {
    switch (code) {
    case 0: return "AXIS_ANGLE";
    case 1: return "X_AXIS";
    case 2: return "Y_AXIS";
    case 3: return "Z_AXIS";
    case 4: return "EULER_XYZ";
    default: return nullptr;
    }
}

const char *BlendTexDimensionsName(int code) {
    switch (code) {
    case 1: return "1D";
    case 2: return "2D";
    case 3: return "3D";
    case 4: return "4D";
    default: return nullptr;
    }
}

const char *BlendDispSpaceName(int code, bool vectorDisp) {
    // DNA eNodeSpace_Normal: TANGENT=0 OBJECT=1 WORLD=2.
    // Displacement RNA items are OBJECT/WORLD (1/2). Vector Displacement is TANGENT/OBJECT/WORLD.
    if (vectorDisp) {
        switch (code) {
        case 0: return "TANGENT";
        case 1: return "OBJECT";
        case 2: return "WORLD";
        default: return nullptr;
        }
    }
    switch (code) {
    case 1: return "OBJECT";
    case 2: return "WORLD";
    default: return nullptr;
    }
}

const char *BlendVectorMathOpName(int code) {
    switch (code) {
    case 0: return "ADD";
    case 1: return "SUBTRACT";
    case 2: return "MULTIPLY";
    case 3: return "DIVIDE";
    case 4: return "CROSS_PRODUCT";
    case 5: return "PROJECT";
    case 6: return "REFLECT";
    case 7: return "DOT_PRODUCT";
    case 8: return "DISTANCE";
    case 9: return "LENGTH";
    case 10: return "SCALE";
    case 11: return "NORMALIZE";
    case 12: return "SNAP";
    case 13: return "FLOOR";
    case 14: return "CEIL";
    case 15: return "MODULO";
    case 16: return "FRACTION";
    case 17: return "ABSOLUTE";
    case 18: return "MINIMUM";
    case 19: return "MAXIMUM";
    case 20: return "WRAP";
    case 21: return "SINE";
    case 22: return "COSINE";
    case 23: return "TANGENT";
    case 24: return "REFRACT";
    case 25: return "FACEFORWARD";
    case 26: return "MULTIPLY_ADD";
    case 27: return "POWER";
    case 28: return "SIGN";
    case 29: return "ROUND";
    default: return nullptr;
    }
}

const char *BlendCombSepColorModeName(int code) {
    switch (code) {
    case 0: return "RGB";
    case 1: return "HSV";
    case 2: return "HSL";
    default: return nullptr;
    }
}

const char *BlendMixDataTypeName(int code) {
    switch (code) {
    case 0: return "FLOAT";
    case 1: return "VECTOR";
    case 2: return "RGBA";
    case 3: return "SHADER";
    case 14: return "ROTATION";
    default: return nullptr;
    }
}

/** RNA on bNode.custom1/custom2: emit DNA keys plus RNA names when the file stores the field. */
void BlendEmitShaderCustomPresence(rapidjson::Value &nj, rapidjson::Document::AllocatorType &a,
        const Assimp::Blender::bNode &n) {
    using namespace Assimp::Blender;
    const auto emitC1 = [&]() {
        if (n.hasCustom1) {
            BlendJsonAddInt(nj, a, "custom1", static_cast<int>(n.custom1));
        }
    };
    const auto emitC2 = [&]() {
        if (n.hasCustom2) {
            BlendJsonAddInt(nj, a, "custom2", static_cast<int>(n.custom2));
        }
    };
    const auto emitName = [&](const char *key, const char *name) {
        if (name != nullptr) {
            BlendJsonAddString(nj, a, key, name);
        }
    };
    const int c1 = static_cast<int>(n.custom1);
    const int c2 = static_cast<int>(n.custom2);

    if (BlendNodeIsGlossy(n)) {
        emitC1();
        if (n.hasCustom1) {
            emitName("distribution", BlendGlossyDistName(c1, true, true));
        }
        return;
    }
    if (BlendNodeIsGlass(n)) {
        emitC1();
        if (n.hasCustom1) {
            emitName("distribution", BlendGlossyDistName(c1, false, true));
        }
        return;
    }
    if (BlendNodeIdIs(n, "ShaderNodeBsdfRefraction")) {
        emitC1();
        if (n.hasCustom1) {
            emitName("distribution", BlendGlossyDistName(c1, false, false));
        }
        return;
    }
    if (BlendNodeIsPrincipled(n)) {
        emitC1();
        emitC2();
        if (n.hasCustom1) {
            emitName("distribution", BlendPrincipledDistName(c1));
        }
        if (n.hasCustom2) {
            emitName("subsurface_method", BlendSubsurfaceMethodName(c2));
        }
        return;
    }
    if (BlendNodeIdIs(n, "ShaderNodeBsdfMetallic")) {
        emitC1();
        emitC2();
        if (n.hasCustom1) {
            emitName("distribution", BlendGlossyDistName(c1, false, true));
        }
        if (n.hasCustom2) {
            emitName("fresnel_type", c2 == 0 ? "PHYSICAL_CONDUCTOR" : (c2 == 1 ? "F82" : nullptr));
        }
        return;
    }
    if (BlendNodeIdIs(n, "ShaderNodeBsdfSheen")) {
        emitC1();
        if (n.hasCustom1) {
            emitName("distribution", c1 == 0 ? "ASHIKHMIN" : (c1 == 1 ? "MICROFIBER" : nullptr));
        }
        return;
    }
    if (BlendNodeIdIs(n, "ShaderNodeBsdfToon")) {
        emitC1();
        if (n.hasCustom1) {
            emitName("component", c1 == 0 ? "DIFFUSE" : (c1 == 1 ? "GLOSSY" : nullptr));
        }
        return;
    }
    if (BlendNodeIsHair(n)) {
        emitC1();
        if (n.hasCustom1) {
            if (c1 == 0) {
                BlendJsonAddString(nj, a, "component", "Reflection");
            } else if (c1 == 1) {
                BlendJsonAddString(nj, a, "component", "Transmission");
            }
        }
        return;
    }
    if (BlendNodeIdIs(n, "ShaderNodeVolumeScatter") || BlendNodeIdIs(n, "ShaderNodeVolumeCoefficients")) {
        emitC1();
        if (n.hasCustom1) {
            emitName("phase", BlendScatterPhaseName(c1));
        }
        return;
    }
    if (BlendNodeIdIs(n, "ShaderNodeLightEvaluation")) {
        emitC1();
        if (n.hasCustom1) {
            emitName("mode", c1 == 0 ? "DIFFUSE" : (c1 == 1 ? "GLOSSY" : nullptr));
        }
        return;
    }
    if (BlendNodeIdIs(n, "ShaderNodeSubsurfaceScattering")) {
        emitC1();
        if (n.hasCustom1) {
            emitName("falloff", BlendSubsurfaceMethodName(c1));
        }
        return;
    }
    if (BlendNodeIsMath(n) || BlendNodeIsMapRange(n) || BlendNodeIsMixRgbBlendType(n) ||
            BlendNodeIsAnyShaderOutput(n)) {
        emitC1();
        emitC2();
        return;
    }
    if (BlendNodeIdIs(n, "ShaderNodeMix")) {
        emitC1();
        if (n.hasCustom1) {
            BlendJsonAddInt(nj, a, "data_typeCode", c1);
            emitName("data_type", BlendMixDataTypeName(c1));
        }
        return;
    }
    if (BlendNodeIdIs(n, "ShaderNodeVectorMath")) {
        emitC1();
        if (n.hasCustom1) {
            BlendJsonAddInt(nj, a, "operationCode", c1);
            emitName("operation", BlendVectorMathOpName(c1));
        }
        return;
    }
    if (BlendNodeIdIs(n, "ShaderNodeCombineColor") || BlendNodeIdIs(n, "ShaderNodeSeparateColor")) {
        emitC1();
        if (n.hasCustom1) {
            emitName("mode", BlendCombSepColorModeName(c1));
        }
        return;
    }
    if (BlendNodeIsTexBrick(n)) {
        emitC1();
        emitC2();
        // 0al76: RNA offset_frequency / squash_frequency live on NodeTexBrick storage,
        // not on leftover custom1/custom2 (those stay 0 on modern files).
        if (n.storage && BlendElemConvertedHullIs(*(n.storage), "NodeTexBrick")) {
            const auto *br = static_cast<const NodeTexBrick *>(n.storage.get());
            BlendJsonAddInt(nj, a, "offset_frequency", br->offset_freq);
            BlendJsonAddInt(nj, a, "squash_frequency", br->squash_freq);
            BlendJsonAddDouble(nj, a, "offset", br->offset);
            BlendJsonAddDouble(nj, a, "squash", br->squash);
        } else {
            if (n.hasCustom1) {
                BlendJsonAddInt(nj, a, "offset_frequency", c1);
            }
            if (n.hasCustom2) {
                BlendJsonAddInt(nj, a, "squash_frequency", c2);
            }
        }
        return;
    }
    if (BlendNodeIdIs(n, "ShaderNodeClamp")) {
        emitC1();
        if (n.hasCustom1) {
            emitName("clamp_type", c1 == 0 ? "MINMAX" : (c1 == 1 ? "RANGE" : nullptr));
        }
        return;
    }
    if (BlendNodeIsMapping(n)) {
        emitC1();
        if (n.hasCustom1) {
            emitName("vector_type", BlendMappingTypeName(c1));
        }
        return;
    }
    if (BlendNodeIdIs(n, "ShaderNodeVectorRotate")) {
        emitC1();
        emitC2();
        if (n.hasCustom1) {
            emitName("rotation_type", BlendVectorRotateTypeName(c1));
        }
        if (n.hasCustom2) {
            BlendJsonAddBool(nj, a, "invert", c2 != 0);
        }
        return;
    }
    if (BlendNodeIsBump(n)) {
        emitC1();
        if (n.hasCustom1) {
            BlendJsonAddBool(nj, a, "invert", (c1 & 1) != 0);
        }
        return;
    }
    if (BlendNodeIsTexCoord(n) || BlendNodeIsUVMap(n)) {
        emitC1();
        if (n.hasCustom1) {
            BlendJsonAddBool(nj, a, "from_instancer", (c1 & 1) != 0);
        }
        return;
    }
    if (BlendNodeIdIs(n, "ShaderNodeWireframe") || BlendNodeIdIs(n, "ShaderNodeTexWireframe")) {
        emitC1();
        if (n.hasCustom1) {
            BlendJsonAddBool(nj, a, "use_pixel_size", (c1 & 1) != 0);
        }
        return;
    }
    if (BlendNodeIdIs(n, "ShaderNodeTexWhiteNoise")) {
        emitC1();
        if (n.hasCustom1) {
            emitName("noise_dimensions", BlendTexDimensionsName(c1));
        }
        return;
    }
    if (BlendNodeIdIs(n, "ShaderNodeUVAlongStroke")) {
        emitC1();
        if (n.hasCustom1) {
            BlendJsonAddBool(nj, a, "use_tips", (c1 & 1) != 0);
        }
        return;
    }
    if (BlendNodeIdIs(n, "ShaderNodeRaycast")) {
        emitC1();
        if (n.hasCustom1) {
            BlendJsonAddBool(nj, a, "only_local", c1 != 0);
        }
        return;
    }
    if (BlendNodeIdIs(n, "ShaderNodeVectorDisplacement")) {
        emitC1();
        if (n.hasCustom1) {
            emitName("space", BlendDispSpaceName(c1, true));
        }
        return;
    }
    if (BlendNodeIdIs(n, "ShaderNodeDisplacement")) {
        emitC1();
        if (n.hasCustom1) {
            emitName("space", BlendDispSpaceName(c1, false));
        }
        return;
    }
    if (BlendNodeIdIs(n, "ShaderNodeBevel") || BlendNodeIdIs(n, "ShaderNodeAmbientOcclusion")) {
        emitC1();
        if (n.hasCustom1) {
            BlendJsonAddInt(nj, a, "samples", c1);
        }
        if (BlendNodeIdIs(n, "ShaderNodeAmbientOcclusion")) {
            emitC2();
            if (n.hasCustom2) {
                BlendJsonAddBool(nj, a, "inside", (c2 & 1) != 0);
                BlendJsonAddBool(nj, a, "only_local", (c2 & 2) != 0);
            }
        }
        return;
    }
}

/** Blender ID.name is "NTTreeName" - strip 2-char block code when present. */
std::string BlendDnaIdNameBody(const char *idName) {
    if (idName == nullptr || idName[0] == '\0') {
        return {};
    }
    if (idName[0] != '\0' && idName[1] != '\0') {
        return std::string(idName + 2);
    }
    return std::string(idName);
}

bool BlendNetworkSocketsMatch(const Assimp::Blender::bNodeSocket &a,
        const Assimp::Blender::bNodeSocket &b) {
    if (a.identifier[0] != '\0' && b.identifier[0] != '\0' &&
            BlendDnaCStrEq(a.identifier, b.identifier)) {
        return true;
    }
    if (BlendSockNameIs(a, b.name) || BlendSockNameIs(b, a.name)) {
        return true;
    }
    if (a.identifier[0] != '\0' &&
            (BlendSockNameIs(b, a.identifier) || BlendDnaCStrEq(b.name, a.identifier))) {
        return true;
    }
    if (b.identifier[0] != '\0' &&
            (BlendSockNameIs(a, b.identifier) || BlendDnaCStrEq(a.name, b.identifier))) {
        return true;
    }
    return false;
}

/** DNA Presence: HostEval procedural kinds on a nodetree (no invent). */
struct BlendHostProceduralKinds {
    bool brick = false;
    bool ramp = false;
    bool noise = false;
    bool musgrave = false;

    bool any() const {
        return brick || ramp || noise || musgrave;
    }

    void Collect(const BlendNodeGraph &g, int depth = 0) {
        using namespace Assimp::Blender;
        constexpr int kMaxGroupDepth = 16;
        for (const bNode *n : g.nodes) {
            if (n == nullptr) {
                continue;
            }
            if (BlendNodeIsTexBrick(*n)) {
                brick = true;
            } else if (BlendNodeIsColorRamp(*n)) {
                ramp = true;
            } else if (BlendNodeIsTexNoise(*n)) {
                noise = true;
            } else if (BlendNodeIsTexMusgrave(*n)) {
                musgrave = true;
            } else if (BlendNodeIsGroup(*n) && depth < kMaxGroupDepth) {
                const bNodeTree *gt = BlendNodeGroupTree(*n);
                if (gt != nullptr) {
                    Collect(g.Nested(*gt), depth + 1);
                }
            }
        }
    }

    std::string MatKeyCsv() const {
        std::string s;
        auto add = [&](const char *tok) {
            if (!s.empty()) {
                s += ',';
            }
            s += tok;
        };
        if (brick) {
            add("TexBrick");
        }
        if (ramp) {
            add("ColorRamp");
        }
        if (noise) {
            add("TexNoise");
        }
        if (musgrave) {
            add("TexMusgrave");
        }
        return s;
    }

    void AppendJsonArray(rapidjson::Value &nj, rapidjson::Document::AllocatorType &a) const {
        if (!any()) {
            return;
        }
        rapidjson::Value arr(rapidjson::kArrayType);
        if (brick) {
            BlendJsonPushString(arr, a, "TexBrick");
        }
        if (ramp) {
            BlendJsonPushString(arr, a, "ColorRamp");
        }
        if (noise) {
            BlendJsonPushString(arr, a, "TexNoise");
        }
        if (musgrave) {
            BlendJsonPushString(arr, a, "TexMusgrave");
        }
        rapidjson::Value k("hostProcedural", a);
        nj.AddMember(k, arr, a);
    }
};

/**
 * Presence MATKEYs mirroring bag eval / hostProcedural so Host can skip JSON
 * open when HostEval is not needed. Emit only when network bag is attached.
 */
void BlendEmitShaderNetworkHostEvalMatKeys(aiMaterial *mout, const BlendNodeGraph &g) {
    if (mout == nullptr) {
        return;
    }
    aiString evalOwner("host");
    mout->AddProperty(&evalOwner, "$mat.blend.shaderNetworkEval", 0, 0);
    BlendHostProceduralKinds hp;
    hp.Collect(g);
    if (!hp.any()) {
        return;
    }
    const std::string csv = hp.MatKeyCsv();
    aiString hostProc(csv.c_str());
    mout->AddProperty(&hostProc, "$mat.blend.hostProcedural", 0, 0);
}

static void BlendEmitTexMappingObj(rapidjson::Value &parent, rapidjson::Document::AllocatorType &a,
        const char *key, const Assimp::Blender::TexMapping &tm) {
    rapidjson::Value o(rapidjson::kObjectType);
    BlendJsonAddFloat3(o, a, "loc", tm.loc[0], tm.loc[1], tm.loc[2]);
    BlendJsonAddFloat3(o, a, "rot", tm.rot[0], tm.rot[1], tm.rot[2]);
    BlendJsonAddFloat3(o, a, "size", tm.size[0], tm.size[1], tm.size[2]);
    BlendJsonAddInt(o, a, "flag", tm.flag);
    BlendJsonAddInt(o, a, "projx", tm.projx);
    BlendJsonAddInt(o, a, "projy", tm.projy);
    BlendJsonAddInt(o, a, "projz", tm.projz);
    BlendJsonAddInt(o, a, "mapping", static_cast<int>(tm.mapping));
    BlendJsonAddInt(o, a, "type", tm.type);
    BlendJsonAddFloat3(o, a, "min", tm.min[0], tm.min[1], tm.min[2]);
    BlendJsonAddFloat3(o, a, "max", tm.max[0], tm.max[1], tm.max[2]);
    {
        rapidjson::Value m(rapidjson::kArrayType);
        for (int r = 0; r < 4; ++r) {
            for (int col = 0; col < 4; ++col) {
                m.PushBack(static_cast<double>(tm.mat[r][col]), a);
            }
        }
        o.AddMember(rapidjson::Value("mat", a), m, a);
    }
    if (!tm.ob.empty()) {
        BlendJsonAddString(o, a, "ob", tm.ob);
    }
    rapidjson::Value k(key, a);
    parent.AddMember(k, o, a);
}

static void BlendEmitNodeTexBase(rapidjson::Value &st, rapidjson::Document::AllocatorType &a,
        const Assimp::Blender::NodeTexBaseData &base) {
    if (!base.hasBase) {
        return;
    }
    BlendEmitTexMappingObj(st, a, "tex_mapping", base.tex_mapping);
    const auto &cm = base.color_mapping;
    rapidjson::Value o(rapidjson::kObjectType);
    BlendJsonAddDouble(o, a, "bright", cm.bright);
    BlendJsonAddDouble(o, a, "contrast", cm.contrast);
    BlendJsonAddDouble(o, a, "saturation", cm.saturation);
    BlendJsonAddInt(o, a, "flag", cm.flag);
    BlendJsonAddFloat3(o, a, "blend_color", cm.blend_color[0], cm.blend_color[1], cm.blend_color[2]);
    BlendJsonAddDouble(o, a, "blend_factor", cm.blend_factor);
    BlendJsonAddInt(o, a, "blend_type", cm.blend_type);
    const int tot = std::max(0, std::min(static_cast<int>(cm.coba.tot), 32));
    rapidjson::Value coba(rapidjson::kObjectType);
    BlendJsonAddInt(coba, a, "tot", tot);
    BlendJsonAddInt(coba, a, "cur", static_cast<int>(cm.coba.cur));
    BlendJsonAddInt(coba, a, "ipotype", static_cast<int>(cm.coba.ipotype));
    BlendJsonAddInt(coba, a, "ipotype_hue", static_cast<int>(cm.coba.ipotype_hue));
    BlendJsonAddInt(coba, a, "color_mode", static_cast<int>(cm.coba.color_mode));
    rapidjson::Value data(rapidjson::kArrayType);
    for (int i = 0; i < tot; ++i) {
        const auto &e = cm.coba.data[i];
        rapidjson::Value ent(rapidjson::kObjectType);
        BlendJsonAddDouble(ent, a, "r", e.r);
        BlendJsonAddDouble(ent, a, "g", e.g);
        BlendJsonAddDouble(ent, a, "b", e.b);
        BlendJsonAddDouble(ent, a, "a", e.a);
        BlendJsonAddDouble(ent, a, "pos", e.pos);
        BlendJsonAddInt(ent, a, "cur", e.cur);
        data.PushBack(ent, a);
    }
    coba.AddMember(rapidjson::Value("data", a), data, a);
    o.AddMember(rapidjson::Value("coba", a), coba, a);
    st.AddMember(rapidjson::Value("color_mapping", a), o, a);
}

static void BlendEmitImageUser(rapidjson::Value &st, rapidjson::Document::AllocatorType &a,
        const Assimp::Blender::ImageUser &iu) {
    rapidjson::Value o(rapidjson::kObjectType);
    BlendJsonAddInt(o, a, "framenr", iu.framenr);
    BlendJsonAddInt(o, a, "frames", iu.frames);
    BlendJsonAddInt(o, a, "offset", iu.offset);
    BlendJsonAddInt(o, a, "sfra", iu.sfra);
    BlendJsonAddInt(o, a, "cycl", static_cast<int>(iu.cycl));
    BlendJsonAddInt(o, a, "multiview_eye", static_cast<int>(iu.multiview_eye));
    BlendJsonAddInt(o, a, "pass", iu.pass);
    BlendJsonAddInt(o, a, "tile", iu.tile);
    BlendJsonAddInt(o, a, "multi_index", iu.multi_index);
    BlendJsonAddInt(o, a, "view", iu.view);
    BlendJsonAddInt(o, a, "layer", iu.layer);
    BlendJsonAddInt(o, a, "flag", iu.flag);
    if (!iu.scene.empty()) {
        BlendJsonAddString(o, a, "scene", iu.scene);
    }
    st.AddMember(rapidjson::Value("iuser", a), o, a);
}

/** DNA Volume object bag: Presence fields only. filepath uses the Image path normalizer when conv is set. */
static void BlendFillVolumeJson(rapidjson::Document &doc, const Assimp::Blender::Volume &vo,
        const Assimp::Blender::ConversionData *conv, const char *objectName) {
    using namespace Assimp::Blender;
    doc.SetObject();
    auto &a = doc.GetAllocator();
    BlendJsonAddString(doc, a, "dna", "Volume");
    BlendJsonAddString(doc, a, "kind", "Volume");
    BlendJsonAddStringN(doc, a, "name", vo.id.name + 2, MaxNameLen - 2);
    if (objectName != nullptr && objectName[0] != '\0') {
        BlendJsonAddString(doc, a, "object", objectName);
    }
    const auto &p = vo.present;
    if (p.count("filepath") != 0) {
        // Keep DNA // path; also emit host-relative path like Image textures (0al54).
        BlendJsonAddString(doc, a, "filepathDna", vo.filepath);
        if (conv != nullptr) {
            const std::string resolved = BlendEmitExternalImagePath(*conv, vo.filepath);
            BlendJsonAddString(doc, a, "filepath", resolved);
        } else {
            BlendJsonAddString(doc, a, "filepath", vo.filepath);
        }
    }
    if (p.count("packedfile") != 0) {
        BlendJsonAddBool(doc, a, "packed", vo.hasPackedFile);
    }
    const auto addI = [&](const char *k, int v) { if (p.count(k) != 0) BlendJsonAddInt(doc, a, k, v); };
    addI("is_sequence", vo.is_sequence);
    addI("sequence_mode", vo.sequence_mode);
    addI("frame_start", vo.frame_start);
    addI("frame_duration", vo.frame_duration);
    addI("frame_offset", vo.frame_offset);
    addI("flag", vo.flag);
    addI("active_grid", vo.active_grid);
    addI("totcol", vo.totcol);
    if (p.count("velocity_grid") != 0) {
        BlendJsonAddString(doc, a, "velocity_grid", vo.velocity_grid);
    }
    addI("velocity_unit", vo.velocity_unit);
    if (p.count("velocity_scale") != 0) {
        BlendJsonAddDouble(doc, a, "velocity_scale", vo.velocity_scale);
    }
    if (!vo.mat.empty()) {
        rapidjson::Value mats(rapidjson::kArrayType);
        for (const auto &m : vo.mat) {
            rapidjson::Value mv;
            if (m) {
                const std::string body = BlendBoundedString(m->id.name + 2, MaxNameLen - 2);
                mv.SetString(body.c_str(), static_cast<rapidjson::SizeType>(body.size()), a);
            } else {
                mv.SetString("", a);
            }
            mats.PushBack(mv, a);
        }
        doc.AddMember(rapidjson::Value("materials", a), mats, a);
    }
    if (p.count("render") != 0) {
        rapidjson::Value r(rapidjson::kObjectType);
        const auto &rp = vo.render.present;
        if (rp.count("precision") != 0) BlendJsonAddInt(r, a, "precision", vo.render.precision);
        if (rp.count("space") != 0) BlendJsonAddInt(r, a, "space", vo.render.space);
        if (rp.count("step_size") != 0) BlendJsonAddDouble(r, a, "step_size", vo.render.step_size);
        if (rp.count("clipping") != 0) BlendJsonAddDouble(r, a, "clipping", vo.render.clipping);
        doc.AddMember(rapidjson::Value("render", a), r, a);
    }
    if (p.count("display") != 0) {
        rapidjson::Value d(rapidjson::kObjectType);
        const auto &dp = vo.display.present;
        if (dp.count("density") != 0) BlendJsonAddDouble(d, a, "density", vo.display.density);
        if (dp.count("wireframe_type") != 0) BlendJsonAddInt(d, a, "wireframe_type", vo.display.wireframe_type);
        if (dp.count("wireframe_detail") != 0) BlendJsonAddInt(d, a, "wireframe_detail", vo.display.wireframe_detail);
        if (dp.count("interpolation_method") != 0) BlendJsonAddInt(d, a, "interpolation_method", vo.display.interpolation_method);
        if (dp.count("axis_slice_method") != 0) BlendJsonAddInt(d, a, "axis_slice_method", vo.display.axis_slice_method);
        if (dp.count("slice_axis") != 0) BlendJsonAddInt(d, a, "slice_axis", vo.display.slice_axis);
        if (dp.count("slice_depth") != 0) BlendJsonAddDouble(d, a, "slice_depth", vo.display.slice_depth);
        doc.AddMember(rapidjson::Value("display", a), d, a);
    }
}

static std::string BlendBuildVolumeJson(const Assimp::Blender::Volume &vo,
        const Assimp::Blender::ConversionData *conv, const char *objectName) {
    rapidjson::Document doc;
    BlendFillVolumeJson(doc, vo, conv, objectName);
    return BlendJsonSerialize(doc);
}

static std::string BlendBuildCurveJson(const Assimp::Blender::Curve &cu, const char *objType) {
    using namespace Assimp::Blender;
    rapidjson::Document doc;
    doc.SetObject();
    auto &a = doc.GetAllocator();
    BlendJsonAddString(doc, a, "dna", "Curve");
    BlendJsonAddStringN(doc, a, "name", cu.id.name + 2, MaxNameLen - 2);
    BlendJsonAddString(doc, a, "objectType", objType);
    BlendJsonAddInt(doc, a, "ob_type", cu.ob_type);
    BlendJsonAddFloat3(doc, a, "texspace_location", cu.texspace_location[0], cu.texspace_location[1], cu.texspace_location[2]);
    BlendJsonAddFloat3(doc, a, "texspace_size", cu.texspace_size[0], cu.texspace_size[1], cu.texspace_size[2]);
    BlendJsonAddInt(doc, a, "texspace_flag", static_cast<int>(cu.texspace_flag));
    BlendJsonAddInt(doc, a, "twist_mode", cu.twist_mode);
    BlendJsonAddDouble(doc, a, "twist_smooth", cu.twist_smooth);
    BlendJsonAddDouble(doc, a, "smallcaps_scale", cu.smallcaps_scale);
    BlendJsonAddInt(doc, a, "pathlen", cu.pathlen);
    BlendJsonAddInt(doc, a, "bevresol", cu.bevresol);
    BlendJsonAddInt(doc, a, "totcol", cu.totcol);
    BlendJsonAddInt(doc, a, "flag", cu.flag);
    BlendJsonAddDouble(doc, a, "offset", cu.offset);
    BlendJsonAddDouble(doc, a, "extrude", cu.extrude);
    BlendJsonAddDouble(doc, a, "bevel_radius", cu.bevel_radius);
    BlendJsonAddInt(doc, a, "resolu", cu.resolu);
    BlendJsonAddInt(doc, a, "resolv", cu.resolv);
    BlendJsonAddInt(doc, a, "resolu_ren", cu.resolu_ren);
    BlendJsonAddInt(doc, a, "resolv_ren", cu.resolv_ren);
    BlendJsonAddInt(doc, a, "actnu", cu.actnu);
    BlendJsonAddInt(doc, a, "actvert", cu.actvert);
    BlendJsonAddInt(doc, a, "overflow", static_cast<int>(cu.overflow));
    BlendJsonAddInt(doc, a, "spacemode", static_cast<int>(cu.spacemode));
    BlendJsonAddInt(doc, a, "align_y", static_cast<int>(cu.align_y));
    BlendJsonAddInt(doc, a, "bevel_mode", static_cast<int>(cu.bevel_mode));
    BlendJsonAddInt(doc, a, "taper_radius_mode", static_cast<int>(cu.taper_radius_mode));
    BlendJsonAddInt(doc, a, "fill_solver", static_cast<int>(cu.fill_solver));
    BlendJsonAddInt(doc, a, "fill_rule", static_cast<int>(cu.fill_rule));
    BlendJsonAddDouble(doc, a, "bevfac1", cu.bevfac1);
    BlendJsonAddDouble(doc, a, "bevfac2", cu.bevfac2);
    BlendJsonAddInt(doc, a, "bevfac1_mapping", static_cast<int>(cu.bevfac1_mapping));
    BlendJsonAddInt(doc, a, "bevfac2_mapping", static_cast<int>(cu.bevfac2_mapping));
    BlendJsonAddDouble(doc, a, "ctime", cu.ctime);
    if (cu.bevobj) {
        BlendJsonAddStringN(doc, a, "bevobj", cu.bevobj->id.name + 2, MaxNameLen - 2);
    }
    if (cu.taperobj) {
        BlendJsonAddStringN(doc, a, "taperobj", cu.taperobj->id.name + 2, MaxNameLen - 2);
    }
    if (cu.textoncurve) {
        BlendJsonAddStringN(doc, a, "textoncurve", cu.textoncurve->id.name + 2, MaxNameLen - 2);
    }
    BlendJsonAddInt(doc, a, "pos", cu.pos);
    BlendJsonAddInt(doc, a, "selstart", cu.selstart);
    BlendJsonAddInt(doc, a, "selend", cu.selend);
    if (cu.key) {
        BlendJsonAddStringN(doc, a, "key", cu.key->id.name + 2, MaxNameLen - 2);
    }
    if (!cu.mat.empty()) {
        rapidjson::Value mats(rapidjson::kArrayType);
        for (const auto &m : cu.mat) {
            rapidjson::Value mv;
            if (m) {
                const std::string body = BlendBoundedString(m->id.name + 2, MaxNameLen - 2);
                mv.SetString(body.c_str(), static_cast<rapidjson::SizeType>(body.size()), a);
            } else {
                mv.SetString("", a);
            }
            mats.PushBack(mv, a);
        }
        doc.AddMember(rapidjson::Value("materials", a), mats, a);
    }
    if (cu.bevel_profile) {
        const CurveProfile &bp = *cu.bevel_profile;
        rapidjson::Value prof(rapidjson::kObjectType);
        BlendJsonAddInt(prof, a, "path_len", bp.path_len);
        BlendJsonAddInt(prof, a, "segments_len", bp.segments_len);
        BlendJsonAddInt(prof, a, "preset", bp.preset);
        BlendJsonAddInt(prof, a, "flag", bp.flag);
        BlendJsonAddInt(prof, a, "changed_timestamp", bp.changed_timestamp);
        BlendJsonAddFloat4(prof, a, "view_rect", bp.view_rect[0], bp.view_rect[1], bp.view_rect[2], bp.view_rect[3]);
        BlendJsonAddFloat4(prof, a, "clip_rect", bp.clip_rect[0], bp.clip_rect[1], bp.clip_rect[2], bp.clip_rect[3]);
        auto addPts = [&](const char *name, const vector<CurveProfilePoint> &v) {
            if (v.empty()) {
                return;
            }
            rapidjson::Value arr(rapidjson::kArrayType);
            for (const CurveProfilePoint &p : v) {
                rapidjson::Value o(rapidjson::kObjectType);
                BlendJsonAddDouble(o, a, "x", p.x);
                BlendJsonAddDouble(o, a, "y", p.y);
                BlendJsonAddInt(o, a, "flag", p.flag);
                BlendJsonAddInt(o, a, "h1", static_cast<int>(p.h1));
                BlendJsonAddInt(o, a, "h2", static_cast<int>(p.h2));
                BlendJsonAddDouble(o, a, "h1_loc_x", p.h1_loc[0]);
                BlendJsonAddDouble(o, a, "h1_loc_y", p.h1_loc[1]);
                BlendJsonAddDouble(o, a, "h2_loc_x", p.h2_loc[0]);
                BlendJsonAddDouble(o, a, "h2_loc_y", p.h2_loc[1]);
                arr.PushBack(o, a);
            }
            prof.AddMember(rapidjson::Value(name, a), arr, a);
        };
        addPts("path", bp.path);
        addPts("table", bp.table);
        addPts("segments", bp.segments);
        doc.AddMember(rapidjson::Value("bevel_profile", a), prof, a);
    }
    {
        rapidjson::Value font(rapidjson::kObjectType);
        BlendJsonAddDouble(font, a, "spacing", cu.spacing);
        BlendJsonAddDouble(font, a, "linedist", cu.linedist);
        BlendJsonAddDouble(font, a, "shear", cu.shear);
        BlendJsonAddDouble(font, a, "fsize", cu.fsize);
        BlendJsonAddDouble(font, a, "wordspace", cu.wordspace);
        BlendJsonAddDouble(font, a, "ulpos", cu.ulpos);
        BlendJsonAddDouble(font, a, "ulheight", cu.ulheight);
        BlendJsonAddDouble(font, a, "xof", cu.xof);
        BlendJsonAddDouble(font, a, "yof", cu.yof);
        BlendJsonAddDouble(font, a, "linewidth", cu.linewidth);
        BlendJsonAddInt(font, a, "len_char32", cu.len_char32);
        BlendJsonAddInt(font, a, "len", cu.len);
        BlendJsonAddString(font, a, "family", cu.family);
        BlendJsonAddInt(font, a, "totbox", cu.totbox);
        BlendJsonAddInt(font, a, "actbox", cu.actbox);
        if (!cu.str.empty()) {
            BlendJsonAddString(font, a, "str", cu.str);
        }
        const std::pair<const char *, const std::shared_ptr<VFont> *> vf[] = {
            { "vfont", &cu.vfont }, { "vfontb", &cu.vfontb }, { "vfonti", &cu.vfonti }, { "vfontbi", &cu.vfontbi }
        };
        for (const auto &e : vf) {
            if (*e.second) {
                rapidjson::Value fo(rapidjson::kObjectType);
                BlendJsonAddStringN(fo, a, "name", (*e.second)->id.name + 2, MaxNameLen - 2);
                BlendJsonAddString(fo, a, "filepath", (*e.second)->filepath);
                font.AddMember(rapidjson::Value(e.first, a), fo, a);
            }
        }
        auto charInfo = [&](const CharInfo &ci) {
            rapidjson::Value o(rapidjson::kObjectType);
            BlendJsonAddDouble(o, a, "kern", ci.kern);
            BlendJsonAddInt(o, a, "mat_nr", ci.mat_nr);
            BlendJsonAddInt(o, a, "flag", ci.flag);
            return o;
        };
        font.AddMember(rapidjson::Value("curinfo", a), charInfo(cu.curinfo), a);
        if (!cu.strinfo.empty()) {
            rapidjson::Value arr(rapidjson::kArrayType);
            for (const CharInfo &ci : cu.strinfo) {
                arr.PushBack(charInfo(ci), a);
            }
            font.AddMember(rapidjson::Value("strinfo", a), arr, a);
        }
        if (!cu.tb.empty()) {
            rapidjson::Value arr(rapidjson::kArrayType);
            for (const TextBox &t : cu.tb) {
                rapidjson::Value o(rapidjson::kObjectType);
                BlendJsonAddDouble(o, a, "x", t.x);
                BlendJsonAddDouble(o, a, "y", t.y);
                BlendJsonAddDouble(o, a, "w", t.w);
                BlendJsonAddDouble(o, a, "h", t.h);
                arr.PushBack(o, a);
            }
            font.AddMember(rapidjson::Value("tb", a), arr, a);
        }
        doc.AddMember(rapidjson::Value("font", a), font, a);
    }

    auto addFloats = [&](rapidjson::Value &o, const char *key, const vector<float> &v) {
        if (v.empty()) {
            return;
        }
        rapidjson::Value arr(rapidjson::kArrayType);
        for (float f : v) {
            arr.PushBack(static_cast<double>(f), a);
        }
        o.AddMember(rapidjson::Value(key, a), arr, a);
    };

    rapidjson::Value splines(rapidjson::kArrayType);
    std::set<const Nurb *> seen;
    for (const Nurb *n = static_cast<const Nurb *>(cu.nurb.first.get()); n != nullptr && seen.insert(n).second;
            n = n->next.get()) {
        rapidjson::Value sp(rapidjson::kObjectType);
        BlendJsonAddInt(sp, a, "type", n->type);
        BlendJsonAddInt(sp, a, "mat_nr", n->mat_nr);
        BlendJsonAddInt(sp, a, "hide", n->hide);
        BlendJsonAddInt(sp, a, "flag", n->flag);
        BlendJsonAddInt(sp, a, "pntsu", n->pntsu);
        BlendJsonAddInt(sp, a, "pntsv", n->pntsv);
        BlendJsonAddInt(sp, a, "resolu", n->resolu);
        BlendJsonAddInt(sp, a, "resolv", n->resolv);
        BlendJsonAddInt(sp, a, "orderu", n->orderu);
        BlendJsonAddInt(sp, a, "orderv", n->orderv);
        BlendJsonAddInt(sp, a, "flagu", n->flagu);
        BlendJsonAddInt(sp, a, "flagv", n->flagv);
        BlendJsonAddInt(sp, a, "tilt_interp", n->tilt_interp);
        BlendJsonAddInt(sp, a, "radius_interp", n->radius_interp);
        BlendJsonAddInt(sp, a, "charidx", n->charidx);
        addFloats(sp, "knotsu", n->knotsu);
        addFloats(sp, "knotsv", n->knotsv);
        if (!n->bp.empty()) {
            rapidjson::Value pts(rapidjson::kArrayType);
            for (const BPoint &p : n->bp) {
                rapidjson::Value o(rapidjson::kObjectType);
                rapidjson::Value v(rapidjson::kArrayType);
                for (float f : p.vec) {
                    v.PushBack(static_cast<double>(f), a);
                }
                o.AddMember(rapidjson::Value("vec", a), v, a);
                BlendJsonAddDouble(o, a, "tilt", p.tilt);
                BlendJsonAddDouble(o, a, "weight", p.weight);
                BlendJsonAddDouble(o, a, "radius", p.radius);
                BlendJsonAddInt(o, a, "f1", p.f1);
                BlendJsonAddInt(o, a, "hide", p.hide);
                pts.PushBack(o, a);
            }
            sp.AddMember(rapidjson::Value("bp", a), pts, a);
        }
        if (!n->bezt.empty()) {
            rapidjson::Value pts(rapidjson::kArrayType);
            for (const BezTriple &p : n->bezt) {
                rapidjson::Value o(rapidjson::kObjectType);
                BlendJsonAddFloat3(o, a, "handle_left", p.vec[0][0], p.vec[0][1], p.vec[0][2]);
                BlendJsonAddFloat3(o, a, "co", p.vec[1][0], p.vec[1][1], p.vec[1][2]);
                BlendJsonAddFloat3(o, a, "handle_right", p.vec[2][0], p.vec[2][1], p.vec[2][2]);
                BlendJsonAddDouble(o, a, "tilt", p.tilt);
                BlendJsonAddDouble(o, a, "weight", p.weight);
                BlendJsonAddDouble(o, a, "radius", p.radius);
                BlendJsonAddInt(o, a, "ipo", static_cast<int>(p.ipo));
                BlendJsonAddInt(o, a, "h1", static_cast<int>(p.h1));
                BlendJsonAddInt(o, a, "h2", static_cast<int>(p.h2));
                BlendJsonAddInt(o, a, "hide", static_cast<int>(p.hide));
                BlendJsonAddInt(o, a, "f1", static_cast<int>(p.f1));
                BlendJsonAddInt(o, a, "f2", static_cast<int>(p.f2));
                BlendJsonAddInt(o, a, "f3", static_cast<int>(p.f3));
                BlendJsonAddInt(o, a, "easing", static_cast<int>(p.easing));
                BlendJsonAddInt(o, a, "auto_handle_type", static_cast<int>(p.auto_handle_type));
                BlendJsonAddDouble(o, a, "back", p.back);
                BlendJsonAddDouble(o, a, "amplitude", p.amplitude);
                BlendJsonAddDouble(o, a, "period", p.period);
                pts.PushBack(o, a);
            }
            sp.AddMember(rapidjson::Value("bezt", a), pts, a);
        }
        splines.PushBack(sp, a);
    }
    doc.AddMember(rapidjson::Value("splines", a), splines, a);
    return BlendJsonSerialize(doc);
}

/**
 * Emit every DNA-converted bNode.storage as one Presence object:
 *   ,"storage":{"dna":"<Hull>", ...all converted fields...}
 * Unknown / unconverted storage: omit (no invent). Callsites must not special-case
 * individual hulls for network emit - this is the single dump path.
 */
bool BlendEmitNodeStorageJson(rapidjson::Value &nj, rapidjson::Document::AllocatorType &a,
        const Assimp::Blender::ElemBase *storage,
        const Assimp::Blender::FileDatabase *db = nullptr,
        BlendShaderNetRoot rootKind = BlendShaderNetRoot::Material) {
    using namespace Assimp::Blender;
    if (storage == nullptr) {
        return false;
    }

    rapidjson::Value st(rapidjson::kObjectType);
    auto finish = [&]() {
        rapidjson::Value k("storage", a);
        nj.AddMember(k, st, a);
        return true;
    };

    if (BlendElemConvertedHullIs(*storage, "NodeShaderUVMap")) {
        const auto *uv = static_cast<const NodeShaderUVMap *>(storage);
        BlendJsonAddString(st, a, "dna", "NodeShaderUVMap");
        if (uv->uv_map[0] != '\0') {
            BlendJsonAddString(st, a, "uv_map", uv->uv_map);
        }
        return finish();
    }
    if (BlendElemConvertedHullIs(*storage, "TexMapping")) {
        const auto *tm = static_cast<const TexMapping *>(storage);
        BlendJsonAddString(st, a, "dna", "TexMapping");
        BlendJsonAddFloat3(st, a, "loc", tm->loc[0], tm->loc[1], tm->loc[2]);
        BlendJsonAddFloat3(st, a, "rot", tm->rot[0], tm->rot[1], tm->rot[2]);
        BlendJsonAddFloat3(st, a, "size", tm->size[0], tm->size[1], tm->size[2]);
        BlendJsonAddInt(st, a, "flag", tm->flag);
        BlendJsonAddInt(st, a, "projx", tm->projx);
        BlendJsonAddInt(st, a, "projy", tm->projy);
        BlendJsonAddInt(st, a, "projz", tm->projz);
        BlendJsonAddInt(st, a, "mapping", static_cast<int>(tm->mapping));
        BlendJsonAddInt(st, a, "type", tm->type);
        BlendJsonAddFloat3(st, a, "min", tm->min[0], tm->min[1], tm->min[2]);
        BlendJsonAddFloat3(st, a, "max", tm->max[0], tm->max[1], tm->max[2]);
        return finish();
    }
    if (BlendElemConvertedHullIs(*storage, "NodeTexNoise")) {
        const auto *noise = static_cast<const NodeTexNoise *>(storage);
        BlendJsonAddString(st, a, "dna", "NodeTexNoise");
        // 0al74: emit as after Blender load versioning. Members absent from this
        // file's SDNA are still written by versioning_280/400/401 on load, so the
        // versioned value is Presence of the loaded node. Files already past a
        // gate keep authored storage; unread and unversioned members stay omitted.
        const bool shaderTree = (rootKind != BlendShaderNetRoot::LineStyle);
        const bool verDim = (db != nullptr && shaderTree && !BlendFileAtLeast(*db, 281, 7));
        const bool verType = (db != nullptr && !BlendFileAtLeast(*db, 401, 4));
        const bool verNorm = (db != nullptr && !BlendFileAtLeast(*db, 400, 16));
        if (noise->hasDimensions || verDim) {
            const int dimensions = verDim ? 3 : noise->dimensions;
            BlendJsonAddInt(st, a, "dimensions", dimensions);
        }
        if (noise->hasType || verType) {
            const int type = verType ? 1 : static_cast<int>(noise->type); // SHD_NOISE_FBM
            BlendJsonAddInt(st, a, "type", type);
            if (const char *alias = BlendMusgraveTypeAlias(type)) {
                BlendJsonAddString(st, a, "typeName", alias);
            }
        }
        if (noise->hasNormalize || verNorm) {
            const int normalize = verNorm ? 1 : static_cast<int>(noise->normalize);
            BlendJsonAddInt(st, a, "normalize", normalize);
        }
        BlendEmitNodeTexBase(st, a, noise->base);
        return finish();
    }
    if (BlendElemConvertedHullIs(*storage, "NodeTexMusgrave")) {
        const auto *mus = static_cast<const NodeTexMusgrave *>(storage);
        BlendJsonAddString(st, a, "dna", "NodeTexMusgrave");
        BlendJsonAddInt(st, a, "musgrave_type", mus->musgrave_type);
        if (const char *alias = BlendMusgraveTypeAlias(mus->musgrave_type)) {
            BlendJsonAddString(st, a, "musgrave_typeName", alias);
        }
        BlendJsonAddInt(st, a, "dimensions", mus->dimensions);
        return finish();
    }
    if (BlendElemConvertedHullIs(*storage, "NodeTexImage")) {
        const auto *t = static_cast<const NodeTexImage *>(storage);
        BlendJsonAddString(st, a, "dna", "NodeTexImage");
        BlendEmitNodeTexBase(st, a, t->base);
        BlendEmitImageUser(st, a, t->iuser);
        BlendJsonAddInt(st, a, "color_space", t->color_space);
        BlendJsonAddInt(st, a, "projection", t->projection);
        BlendJsonAddDouble(st, a, "projection_blend", t->projection_blend);
        BlendJsonAddInt(st, a, "interpolation", t->interpolation);
        BlendJsonAddInt(st, a, "extension", t->extension);
        return finish();
    }
    if (BlendElemConvertedHullIs(*storage, "NodeTexEnvironment")) {
        const auto *t = static_cast<const NodeTexEnvironment *>(storage);
        BlendJsonAddString(st, a, "dna", "NodeTexEnvironment");
        BlendEmitNodeTexBase(st, a, t->base);
        BlendEmitImageUser(st, a, t->iuser);
        BlendJsonAddInt(st, a, "color_space", t->color_space);
        BlendJsonAddInt(st, a, "projection", t->projection);
        BlendJsonAddInt(st, a, "interpolation", t->interpolation);
        return finish();
    }
    if (BlendElemConvertedHullIs(*storage, "NodeTexGradient")) {
        const auto *t = static_cast<const NodeTexGradient *>(storage);
        BlendJsonAddString(st, a, "dna", "NodeTexGradient");
        BlendEmitNodeTexBase(st, a, t->base);
        BlendJsonAddInt(st, a, "gradient_type", t->gradient_type);
        return finish();
    }
    if (BlendElemConvertedHullIs(*storage, "NodeTexVoronoi")) {
        const auto *t = static_cast<const NodeTexVoronoi *>(storage);
        BlendJsonAddString(st, a, "dna", "NodeTexVoronoi");
        BlendEmitNodeTexBase(st, a, t->base);
        BlendJsonAddInt(st, a, "dimensions", t->dimensions);
        BlendJsonAddInt(st, a, "feature", t->feature);
        BlendJsonAddInt(st, a, "distance", t->distance);
        BlendJsonAddInt(st, a, "normalize", t->normalize);
        BlendJsonAddInt(st, a, "coloring", t->coloring);
        return finish();
    }
    if (BlendElemConvertedHullIs(*storage, "NodeTexWave")) {
        const auto *t = static_cast<const NodeTexWave *>(storage);
        BlendJsonAddString(st, a, "dna", "NodeTexWave");
        BlendEmitNodeTexBase(st, a, t->base);
        BlendJsonAddInt(st, a, "wave_type", t->wave_type);
        // R2 #3: enum names (DNA SHD_WAVE_*) for Host bakery without invent.
        static const char *kWaveType[] = { "bands", "rings" };
        if (t->wave_type >= 0 && t->wave_type < 2) {
            BlendJsonAddString(st, a, "wave_typeName", kWaveType[t->wave_type]);
        }
        BlendJsonAddInt(st, a, "bands_direction", t->bands_direction);
        static const char *kBandsDir[] = { "x", "y", "z", "diagonal" };
        if (t->bands_direction >= 0 && t->bands_direction < 4) {
            BlendJsonAddString(st, a, "bands_directionName", kBandsDir[t->bands_direction]);
        }
        BlendJsonAddInt(st, a, "rings_direction", t->rings_direction);
        static const char *kRingsDir[] = { "x", "y", "z", "spherical" };
        if (t->rings_direction >= 0 && t->rings_direction < 4) {
            BlendJsonAddString(st, a, "rings_directionName", kRingsDir[t->rings_direction]);
        }
        BlendJsonAddInt(st, a, "wave_profile", t->wave_profile);
        static const char *kWaveProfile[] = { "sine", "saw", "triangle" };
        if (t->wave_profile >= 0 && t->wave_profile < 3) {
            BlendJsonAddString(st, a, "wave_profileName", kWaveProfile[t->wave_profile]);
        }
        return finish();
    }
    if (BlendElemConvertedHullIs(*storage, "NodeTexMagic")) {
        const auto *t = static_cast<const NodeTexMagic *>(storage);
        BlendJsonAddString(st, a, "dna", "NodeTexMagic");
        BlendEmitNodeTexBase(st, a, t->base);
        BlendJsonAddInt(st, a, "depth", t->depth);
        return finish();
    }
    if (BlendElemConvertedHullIs(*storage, "NodeTexChecker")) {
        const auto *t = static_cast<const NodeTexChecker *>(storage);
        BlendJsonAddString(st, a, "dna", "NodeTexChecker");
        BlendEmitNodeTexBase(st, a, t->base);
        return finish();
    }
    if (BlendElemConvertedHullIs(*storage, "NodeTexBrick")) {
        const auto *t = static_cast<const NodeTexBrick *>(storage);
        BlendJsonAddString(st, a, "dna", "NodeTexBrick");
        BlendEmitNodeTexBase(st, a, t->base);
        BlendJsonAddInt(st, a, "offset_freq", t->offset_freq);
        BlendJsonAddInt(st, a, "squash_freq", t->squash_freq);
        BlendJsonAddDouble(st, a, "offset", t->offset);
        BlendJsonAddDouble(st, a, "squash", t->squash);
        return finish();
    }
    if (BlendElemConvertedHullIs(*storage, "NodeTexSky")) {
        const auto *t = static_cast<const NodeTexSky *>(storage);
        BlendJsonAddString(st, a, "dna", "NodeTexSky");
        BlendEmitNodeTexBase(st, a, t->base);
        BlendJsonAddInt(st, a, "sky_model", t->sky_model);
        BlendJsonAddFloat3(st, a, "sun_direction", t->sun_direction[0], t->sun_direction[1], t->sun_direction[2]);
        BlendJsonAddDouble(st, a, "turbidity", t->turbidity);
        BlendJsonAddDouble(st, a, "ground_albedo", t->ground_albedo);
        BlendJsonAddDouble(st, a, "sun_size", t->sun_size);
        BlendJsonAddDouble(st, a, "sun_intensity", t->sun_intensity);
        BlendJsonAddDouble(st, a, "sun_elevation", t->sun_elevation);
        BlendJsonAddDouble(st, a, "sun_rotation", t->sun_rotation);
        BlendJsonAddDouble(st, a, "altitude", t->altitude);
        BlendJsonAddDouble(st, a, "air_density", t->air_density);
        if (t->hasAerosolDensity || t->hasDustDensity) {
            BlendJsonAddDouble(st, a, "aerosol_density", t->aerosol_density);
            if (t->hasDustDensity && !t->hasAerosolDensity) {
                BlendJsonAddDouble(st, a, "dust_density", t->aerosol_density);
            }
        }
        BlendJsonAddDouble(st, a, "ozone_density", t->ozone_density);
        BlendJsonAddInt(st, a, "sun_disc", static_cast<int>(t->sun_disc));
        return finish();
    }
    if (BlendElemConvertedHullIs(*storage, "NodeTexGabor")) {
        const auto *t = static_cast<const NodeTexGabor *>(storage);
        BlendJsonAddString(st, a, "dna", "NodeTexGabor");
        BlendEmitNodeTexBase(st, a, t->base);
        BlendJsonAddInt(st, a, "type", t->type);
        return finish();
    }
    if (BlendElemConvertedHullIs(*storage, "NodeShaderNormalMap")) {
        const auto *t = static_cast<const NodeShaderNormalMap *>(storage);
        BlendJsonAddString(st, a, "dna", "NodeShaderNormalMap");
        BlendJsonAddInt(st, a, "space", t->space);
        if (t->uv_map[0] != '\0') {
            BlendJsonAddString(st, a, "uv_map", t->uv_map);
        }
        BlendJsonAddInt(st, a, "convention", static_cast<int>(t->convention));
        BlendJsonAddInt(st, a, "base", static_cast<int>(t->base));
        return finish();
    }
    if (BlendElemConvertedHullIs(*storage, "NodeFrame")) {
        const auto *t = static_cast<const NodeFrame *>(storage);
        BlendJsonAddString(st, a, "dna", "NodeFrame");
        BlendJsonAddInt(st, a, "flag", t->flag);
        BlendJsonAddInt(st, a, "label_size", t->label_size);
        return finish();
    }
    if (BlendElemConvertedHullIs(*storage, "NodeShaderMix")) {
        const auto *mix = static_cast<const NodeShaderMix *>(storage);
        BlendJsonAddString(st, a, "dna", "NodeShaderMix");
        if (mix->hasDataType) {
            BlendJsonAddInt(st, a, "data_type", static_cast<int>(mix->data_type));
        }
        if (mix->hasFactorMode) {
            BlendJsonAddInt(st, a, "factor_mode", static_cast<int>(mix->factor_mode));
        }
        if (mix->hasClampFactor) {
            BlendJsonAddInt(st, a, "clamp_factor", static_cast<int>(mix->clamp_factor));
        }
        if (mix->hasClampResult) {
            BlendJsonAddInt(st, a, "clamp_result", static_cast<int>(mix->clamp_result));
        }
        if (mix->hasBlendType) {
            BlendJsonAddInt(st, a, "blend_type", static_cast<int>(mix->blend_type));
            if (const char *bt = BlendMaRampBlendTypeName(static_cast<int>(mix->blend_type))) {
                BlendJsonAddString(st, a, "blend_typeName", bt);
            }
        }
        return finish();
    }
    if (BlendElemConvertedHullIs(*storage, "NodeMapRange")) {
        const auto *mr = static_cast<const NodeMapRange *>(storage);
        BlendJsonAddString(st, a, "dna", "NodeMapRange");
        if (mr->hasDataType) {
            BlendJsonAddInt(st, a, "data_type", static_cast<int>(static_cast<unsigned char>(mr->data_type)));
        }
        if (mr->hasInterpolationType) {
            BlendJsonAddInt(st, a, "interpolation_type", static_cast<int>(static_cast<unsigned char>(mr->interpolation_type)));
            if (const char *iname = BlendMapRangeInterpName(static_cast<int>(static_cast<unsigned char>(mr->interpolation_type)))) {
                BlendJsonAddString(st, a, "interpolation_typeName", iname);
            }
        }
        if (mr->hasClamp) {
            BlendJsonAddInt(st, a, "clamp", static_cast<int>(static_cast<unsigned char>(mr->clamp)));
        }
        return finish();
    }
    if (BlendElemConvertedHullIs(*storage, "NodeShaderOutputAOV")) {
        const auto *aov = static_cast<const NodeShaderOutputAOV *>(storage);
        BlendJsonAddString(st, a, "dna", "NodeShaderOutputAOV");
        if (aov->name[0] != '\0') {
            BlendJsonAddString(st, a, "name", aov->name);
        }
        return finish();
    }
    if (BlendElemConvertedHullIs(*storage, "NodeShaderAttribute")) {
        const auto *attr = static_cast<const NodeShaderAttribute *>(storage);
        BlendJsonAddString(st, a, "dna", "NodeShaderAttribute");
        if (attr->name[0] != '\0') {
            BlendJsonAddString(st, a, "name", attr->name);
        }
        BlendJsonAddInt(st, a, "type", attr->type);
        return finish();
    }
    if (BlendElemConvertedHullIs(*storage, "ColorBand")) {
        const auto *band = static_cast<const ColorBand *>(storage);
        const int tot = std::max(0, std::min(static_cast<int>(band->tot), 32));
        BlendJsonAddString(st, a, "dna", "ColorBand");
        BlendJsonAddInt(st, a, "tot", tot);
        BlendJsonAddInt(st, a, "cur", static_cast<int>(band->cur));
        BlendJsonAddInt(st, a, "ipotype", static_cast<int>(band->ipotype));
        if (const char *ipo = BlendColorBandIpoTypeName(static_cast<int>(band->ipotype))) {
            BlendJsonAddString(st, a, "ipotypeName", ipo);
        }
        BlendJsonAddInt(st, a, "ipotype_hue", static_cast<int>(band->ipotype_hue));
        if (const char *hue = BlendColorBandHueIpoName(static_cast<int>(band->ipotype_hue))) {
            BlendJsonAddString(st, a, "ipotype_hueName", hue);
        }
        BlendJsonAddInt(st, a, "color_mode", static_cast<int>(band->color_mode));
        if (const char *cm = BlendColorBandColorModeName(static_cast<int>(band->color_mode))) {
            BlendJsonAddString(st, a, "color_modeName", cm);
        }
        rapidjson::Value data(rapidjson::kArrayType);
        for (int ei = 0; ei < tot; ++ei) {
            const CBData &e = band->data[ei];
            rapidjson::Value ent(rapidjson::kObjectType);
            BlendJsonAddDouble(ent, a, "r", e.r);
            BlendJsonAddDouble(ent, a, "g", e.g);
            BlendJsonAddDouble(ent, a, "b", e.b);
            BlendJsonAddDouble(ent, a, "a", e.a);
            BlendJsonAddDouble(ent, a, "pos", e.pos);
            BlendJsonAddInt(ent, a, "cur", e.cur);
            data.PushBack(ent, a);
        }
        rapidjson::Value dk("data", a);
        st.AddMember(dk, data, a);
        return finish();
    }
    return false;
}

/** Presence emit of authored socket default_value. Keys differ for linked vs unlinked inputs. */
bool BlendEmitSocketDefaultValue(rapidjson::Value &dst, rapidjson::Document::AllocatorType &a,
        const Assimp::Blender::bNodeSocket &sock, const Assimp::Blender::bNode &n,
        const Assimp::Blender::FileDatabase *db, bool linkedInputKeys) {
    using namespace Assimp::Blender;
    float f = 0.f;
    float rgba[4] = { 0, 0, 0, 0 };
    float vec[3] = { 0, 0, 0 };
    float rot[3] = { 0, 0, 0 };
    int iv = 0;
    bool bv = false;
    const char *sv = nullptr;
    if (BlendReadSocketColor(sock, rgba)) {
        BlendJsonAddFloat4(dst, a, linkedInputKeys ? "defaultRgba" : "rgba", rgba[0], rgba[1], rgba[2], rgba[3]);
        return true;
    }
    if (BlendReadSocketVector(sock, vec)) {
        BlendJsonAddFloat3(dst, a, linkedInputKeys ? "defaultVector" : "vector", vec[0], vec[1], vec[2]);
        return true;
    }
    if (BlendReadSocketRotation(sock, rot)) {
        BlendJsonAddFloat3(dst, a, linkedInputKeys ? "defaultRotation" : "rotation", rot[0], rot[1], rot[2]);
        return true;
    }
    if (BlendReadSocketFloat(sock, f)) {
        if (db != nullptr) {
            if (BlendSockNameIs(sock, "Roughness")) {
                f = BlendRoughnessDnaToRna(f, n, db);
            } else if (BlendNodeIsPrincipled(n) && BlendSockNameIs(sock, "Clearcoat")) {
                f = BlendPrincipledCoatDnaToRna(f, sock, n, db);
            }
        }
        BlendJsonAddDouble(dst, a, linkedInputKeys ? "defaultValue" : "value", f);
        return true;
    }
    if (BlendReadSocketBool(sock, bv)) {
        BlendJsonAddBool(dst, a, linkedInputKeys ? "defaultValue" : "value", bv);
        return true;
    }
    if (BlendReadSocketInt(sock, iv) || BlendReadSocketMenu(sock, iv)) {
        BlendJsonAddInt(dst, a, linkedInputKeys ? "defaultValue" : "value", iv);
        return true;
    }
    if (BlendReadSocketString(sock, sv)) {
        BlendJsonAddString(dst, a, linkedInputKeys ? "defaultValue" : "value", sv);
        return true;
    }
    return false;
}

/** DNA Presence collections Host can use without Assimp usage/CSE/Merkle walks. */
void BlendAnnotateShaderNetworkWalk(rapidjson::Document &nj) {
    using namespace Assimp::Blender;
    if (!nj.IsObject() || !nj.HasMember("nodes") || !nj["nodes"].IsArray()) {
        return;
    }
    auto &a = nj.GetAllocator();
    std::set<std::string> rootSet;
    auto takeRoots = [&](const char *key) {
        const auto it = nj.FindMember(key);
        if (it == nj.MemberEnd() || !it->value.IsArray()) {
            return;
        }
        for (const auto &v : it->value.GetArray()) {
            if (v.IsString()) {
                rootSet.insert(v.GetString());
            }
        }
    };
    takeRoots("roots");
    takeRoots("aovRoots");

    rapidjson::Value attributeBindings(rapidjson::kArrayType);
    std::vector<std::string> eeveeRoots;
    std::vector<std::string> cyclesRoots;
    std::vector<std::string> activeEeveeOutputs;
    std::vector<std::string> activeCyclesOutputs;

    for (auto &node : nj["nodes"].GetArray()) {
        if (!node.IsObject() || !node.HasMember("name") || !node["name"].IsString()) {
            continue;
        }
        const char *nname = node["name"].GetString();
        const char *idname = (node.HasMember("idname") && node["idname"].IsString()) ? node["idname"].GetString() : "";
        const char *kind = (node.HasMember("kind") && node["kind"].IsString()) ? node["kind"].GetString() : "";
        const bool isGraphRoot = rootSet.find(nname) != rootSet.end();
        if (isGraphRoot && node.HasMember("target") && node["target"].IsString()) {
            const char *tg = node["target"].GetString();
            if (BlendCStrEq(tg, "ALL") || BlendCStrEq(tg, "EEVEE")) {
                eeveeRoots.push_back(nname);
                if (node.HasMember("isActiveOutput") && node["isActiveOutput"].IsBool() &&
                        node["isActiveOutput"].GetBool()) {
                    activeEeveeOutputs.push_back(nname);
                }
            }
            if (BlendCStrEq(tg, "ALL") || BlendCStrEq(tg, "CYCLES")) {
                cyclesRoots.push_back(nname);
                if (node.HasMember("isActiveOutput") && node["isActiveOutput"].IsBool() &&
                        node["isActiveOutput"].GetBool()) {
                    activeCyclesOutputs.push_back(nname);
                }
            }
        }

        if (BlendCStrEq(idname, "ShaderNodeUVMap") || BlendCStrEq(kind, "UVMap")) {
            rapidjson::Value bind(rapidjson::kObjectType);
            BlendJsonAddString(bind, a, "node", nname);
            BlendJsonAddString(bind, a, "kind", "UVMap");
            const char *uv = nullptr;
            if (node.HasMember("uv_map") && node["uv_map"].IsString()) {
                uv = node["uv_map"].GetString();
            } else if (node.HasMember("storage") && node["storage"].IsObject() &&
                    node["storage"].HasMember("uv_map") && node["storage"]["uv_map"].IsString()) {
                uv = node["storage"]["uv_map"].GetString();
            }
            if (uv != nullptr && uv[0] != '\0') {
                BlendJsonAddString(bind, a, "name", uv);
            } else {
                BlendJsonAddBool(bind, a, "activeUv", true);
            }
            attributeBindings.PushBack(bind, a);
        } else if (BlendCStrEq(idname, "ShaderNodeVertexColor")) {
            rapidjson::Value bind(rapidjson::kObjectType);
            BlendJsonAddString(bind, a, "node", nname);
            BlendJsonAddString(bind, a, "kind", "VertexColor");
            const char *layer = nullptr;
            if (node.HasMember("properties") && node["properties"].IsObject() &&
                    node["properties"].HasMember("layer_name") && node["properties"]["layer_name"].IsString()) {
                layer = node["properties"]["layer_name"].GetString();
            } else if (node.HasMember("storageDump") && node["storageDump"].IsObject() &&
                    node["storageDump"].HasMember("layer_name") && node["storageDump"]["layer_name"].IsString()) {
                layer = node["storageDump"]["layer_name"].GetString();
            }
            if (layer != nullptr && layer[0] != '\0') {
                BlendJsonAddString(bind, a, "name", layer);
            } else {
                BlendJsonAddBool(bind, a, "activeColor", true);
            }
            attributeBindings.PushBack(bind, a);
        } else if (BlendCStrEq(idname, "ShaderNodeAttribute") || BlendCStrEq(kind, "Attribute")) {
            rapidjson::Value bind(rapidjson::kObjectType);
            BlendJsonAddString(bind, a, "node", nname);
            BlendJsonAddString(bind, a, "kind", "Attribute");
            if (node.HasMember("attributeName") && node["attributeName"].IsString() &&
                    node["attributeName"].GetStringLength() > 0) {
                BlendJsonAddString(bind, a, "name", node["attributeName"].GetString());
            }
            attributeBindings.PushBack(bind, a);
        }
    }

    BlendJsonAddStringArray(nj, a, "eeveeRoots", eeveeRoots);
    BlendJsonAddStringArray(nj, a, "cyclesRoots", cyclesRoots);
    BlendJsonAddStringArray(nj, a, "activeEeveeOutputs", activeEeveeOutputs);
    BlendJsonAddStringArray(nj, a, "activeCyclesOutputs", activeCyclesOutputs);
    if (!attributeBindings.Empty()) {
        rapidjson::Value k("attributeBindings", a);
        nj.AddMember(k, attributeBindings, a);
    }
}

const char *BlendDisplacementMethodName(int code) {
    switch (code) {
    case 0: return "BUMP";
    case 1: return "DISPLACEMENT";
    case 2: return "BOTH";
    default: return nullptr;
    }
}

const char *BlendSurfaceRenderMethodName(int code) {
    switch (code) {
    case 0: return "DITHERED";
    case 1: return "BLENDED";
    default: return nullptr;
    }
}

const char *BlendShadowMethodName(int code) {
    switch (code) {
    case 0: return "NONE";
    case 1: return "OPAQUE";
    case 2: return "CLIP";
    case 3: return "HASHED";
    default: return nullptr;
    }
}

const char *BlendThicknessModeName(int code) {
    switch (code) {
    case 0: return "SPHERE";
    case 1: return "SLAB";
    default: return nullptr;
    }
}

const char *BlendVolumeIntersectionName(int code) {
    switch (code) {
    case 0: return "FAST";
    case 1: return "ACCURATE";
    default: return nullptr;
    }
}

void BlendEmitMaterialOutsideTreeSettings(rapidjson::Value &mjson, rapidjson::Document::AllocatorType &a,
        const Assimp::Blender::Material &mat) {
    using namespace Assimp::Blender;
    rapidjson::Value st(rapidjson::kObjectType);
    if (mat.hasBlendMethod) {
        BlendJsonAddInt(st, a, "blend_method_code", static_cast<int>(static_cast<unsigned char>(mat.blend_method)));
        const unsigned char bm = static_cast<unsigned char>(mat.blend_method);
        if (bm == 0) {
            BlendJsonAddString(st, a, "blend_method", "OPAQUE");
        } else if (bm == 3) {
            BlendJsonAddString(st, a, "blend_method", "CLIP");
        } else if (bm == 4) {
            BlendJsonAddString(st, a, "blend_method", "HASHED");
        } else if (bm == 5) {
            BlendJsonAddString(st, a, "blend_method", "BLEND");
        }
    }
    if (mat.hasAlphaThreshold) {
        BlendJsonAddDouble(st, a, "alpha_threshold", mat.alpha_threshold);
    }
    if (mat.hasSurfaceRenderMethod) {
        const int code = static_cast<int>(static_cast<unsigned char>(mat.surface_render_method));
        BlendJsonAddInt(st, a, "surface_render_method_code", code);
        if (const char *nm = BlendSurfaceRenderMethodName(code)) {
            BlendJsonAddString(st, a, "surface_render_method", nm);
        }
    }
    if (mat.hasBlendShadow) {
        const int code = static_cast<int>(static_cast<unsigned char>(mat.blend_shadow));
        BlendJsonAddInt(st, a, "shadow_method_code", code);
        if (const char *nm = BlendShadowMethodName(code)) {
            BlendJsonAddString(st, a, "shadow_method", nm);
        }
    }
    if (mat.hasDisplacementMethod) {
        const int code = static_cast<int>(static_cast<unsigned char>(mat.displacement_method));
        BlendJsonAddInt(st, a, "displacement_method_code", code);
        if (const char *nm = BlendDisplacementMethodName(code)) {
            BlendJsonAddString(st, a, "displacement_method", nm);
        }
    }
    if (mat.hasThicknessMode) {
        const int code = static_cast<int>(static_cast<unsigned char>(mat.thickness_mode));
        BlendJsonAddInt(st, a, "thickness_mode_code", code);
        if (const char *nm = BlendThicknessModeName(code)) {
            BlendJsonAddString(st, a, "thickness_mode", nm);
        }
    }
    if (mat.hasVolumeIntersectionMethod) {
        const int code = static_cast<int>(static_cast<unsigned char>(mat.volume_intersection_method));
        BlendJsonAddInt(st, a, "volume_intersection_method_code", code);
        if (const char *nm = BlendVolumeIntersectionName(code)) {
            BlendJsonAddString(st, a, "volume_intersection_method", nm);
        }
    }
    if (mat.hasRefractDepth) {
        BlendJsonAddDouble(st, a, "refraction_depth", mat.refract_depth);
    }
    if (mat.hasBlendFlag) {
        const unsigned char bf = static_cast<unsigned char>(mat.blend_flag);
        BlendJsonAddInt(st, a, "blend_flag", static_cast<int>(bf));
        BlendJsonAddBool(st, a, "hide_backface", (bf & (1 << 0)) != 0);
        BlendJsonAddBool(st, a, "use_screen_refraction", (bf & (1 << 1)) != 0);
        BlendJsonAddBool(st, a, "use_backface_culling", (bf & (1 << 2)) != 0);
        BlendJsonAddBool(st, a, "use_translucency", (bf & (1 << 3)) != 0);
        BlendJsonAddBool(st, a, "use_lightprobe_volume_double_sided", (bf & (1 << 4)) != 0);
        BlendJsonAddBool(st, a, "use_backface_culling_shadow", (bf & (1 << 5)) != 0);
        BlendJsonAddBool(st, a, "use_transparent_shadow", (bf & (1 << 6)) != 0);
        BlendJsonAddBool(st, a, "use_thickness_from_shadow", (bf & (1 << 7)) != 0);
    }
    if (!st.ObjectEmpty()) {
        rapidjson::Value k("BLEND_material_settings", a);
        mjson.AddMember(k, st, a);
    }
}

void BlendAnnotateCyclesMaterialEnums(rapidjson::Value &cycles, rapidjson::Document::AllocatorType &a) {
    using namespace Assimp::Blender;
    if (!cycles.IsObject()) {
        return;
    }
    auto nameIfInt = [&](const char *key, const char *outKey, const char *(*mapFn)(int)) {
        const auto it = cycles.FindMember(key);
        if (it == cycles.MemberEnd() || cycles.HasMember(outKey)) {
            return;
        }
        int code = 0;
        bool have = false;
        if (it->value.IsInt()) {
            code = it->value.GetInt();
            have = true;
        } else if (it->value.IsString()) {
            BlendJsonAddString(cycles, a, outKey, it->value.GetString());
            return;
        }
        if (have) {
            if (const char *nm = mapFn(code)) {
                BlendJsonAddString(cycles, a, outKey, nm);
            }
        }
    };
    nameIfInt("volume_sampling", "volume_samplingName", [](int code) -> const char * {
        switch (code) {
        case 0: return "DISTANCE";
        case 1: return "EQUIANGULAR";
        case 2: return "MULTIPLE_IMPORTANCE";
        default: return nullptr;
        }
    });
    nameIfInt("volume_interpolation", "volume_interpolationName", [](int code) -> const char * {
        switch (code) {
        case 0: return "LINEAR";
        case 1: return "CUBIC";
        default: return nullptr;
        }
    });
    nameIfInt("emission_sampling", "emission_samplingName", [](int code) -> const char * {
        switch (code) {
        case 0: return "NONE";
        case 1: return "AUTO";
        case 2: return "FRONT";
        case 3: return "BACK";
        case 4: return "FRONT_BACK";
        default: return nullptr;
        }
    });
    nameIfInt("displacement_method", "displacement_methodName", BlendDisplacementMethodName);
}

rapidjson::Document BlendBuildShaderNetworkJson(const BlendNodeGraph &g, BlendShaderNetRoot rootKind,
        const Assimp::Blender::FileDatabase *db, const Assimp::Blender::ConversionData *conv) {
    using namespace Assimp::Blender;

    // HostEval bag: root nodetree + DNA-resolved ShaderNodeGroup trees inlined
    // under "GroupInstance/InnerNode" names, with bridge links across Group I/O.
    // MixRGB / NodeShaderMix color emit blend_type; modern Mix marks hostEval:optional.
    struct FlatNode {
        std::string name;
        const bNode *node = nullptr;
        const BlendNodeGraph *graph = nullptr;
        bool groupStub = false;
        bool groupExpanded = false;
        std::string groupTree;
    };
    struct FlatLink {
        std::string from;
        std::string to;
        std::string fromSock;
        std::string toSock;
        bool hasFlag = false;
        int flag = 0;
    };

    constexpr int kMaxGroupDepth = 16;
    // Nested group graphs live in ConversionData.nodeGraphs (unique_ptr, pointer-stable).
    std::vector<FlatNode> flatNodes;
    std::vector<FlatLink> flatLinks;
    flatNodes.reserve(g.nodes.size() * 2);
    flatLinks.reserve(g.links.size() * 2);

    auto sockLabel = [](const bNodeSocket *s) -> std::string {
        if (s == nullptr) {
            return {};
        }
        return s->identifier[0] != '\0' ? BlendBoundedString(s->identifier) : BlendBoundedString(s->name);
    };

    std::function<void(const BlendNodeGraph &, const std::string &, int)> appendGraph;
    appendGraph = [&](const BlendNodeGraph &gg, const std::string &prefix, int depth) {
        auto qname = [&](const char *raw) -> std::string {
            if (raw == nullptr || raw[0] == '\0') {
                return {};
            }
            return prefix.empty() ? std::string(raw) : (prefix + raw);
        };

        for (const bNode *n : gg.nodes) {
            if (n == nullptr || n->name[0] == '\0') {
                continue;
            }
            FlatNode fn;
            fn.name = qname(n->name);
            fn.node = n;
            fn.graph = &gg;
            if (BlendNodeIsGroup(*n)) {
                fn.groupStub = true;
                const bNodeTree *gt = BlendNodeGroupTree(*n);
                if (gt != nullptr) {
                    fn.groupTree = BlendDnaIdNameBody(gt->id.name);
                    if (depth < kMaxGroupDepth) {
                        fn.groupExpanded = true;
                    }
                }
            }
            flatNodes.push_back(std::move(fn));
        }

        for (const bNodeLink *l : gg.links) {
            if (l == nullptr) {
                continue;
            }
            const bNode *fn = BlendCastNode(l->fromnode.get());
            const bNode *tn = BlendCastNode(l->tonode.get());
            if (fn == nullptr || tn == nullptr || fn->name[0] == '\0' || tn->name[0] == '\0') {
                continue;
            }
            FlatLink fl;
            fl.from = qname(fn->name);
            fl.to = qname(tn->name);
            fl.fromSock = sockLabel(BlendCastSocket(l->fromsock.get()));
            fl.toSock = sockLabel(BlendCastSocket(l->tosock.get()));
            fl.hasFlag = l->hasFlag;
            fl.flag = l->flag;
            flatLinks.push_back(std::move(fl));
        }

        if (depth >= kMaxGroupDepth) {
            return;
        }
        for (const bNode *gn : gg.nodes) {
            if (gn == nullptr || !BlendNodeIsGroup(*gn) || gn->name[0] == '\0') {
                continue;
            }
            const bNodeTree *gt = BlendNodeGroupTree(*gn);
            if (gt == nullptr) {
                continue;
            }
            const BlendNodeGraph &sub = gg.Nested(*gt);
            const std::string subPrefix = qname(gn->name) + "/";

            // Bridge host -> group inputs into GroupInput destinations.
            for (const bNodeLink *hl : gg.links) {
                if (hl == nullptr || BlendCastNode(hl->tonode.get()) != gn) {
                    continue;
                }
                const bNode *hFrom = BlendCastNode(hl->fromnode.get());
                const bNodeSocket *hToSock = BlendCastSocket(hl->tosock.get());
                if (hFrom == nullptr || hFrom->name[0] == '\0' || hToSock == nullptr) {
                    continue;
                }
                for (const bNode *gin : sub.nodes) {
                    if (gin == nullptr || !BlendNodeIsGroupInput(*gin)) {
                        continue;
                    }
                    for (const bNodeLink *il : sub.links) {
                        if (il == nullptr || BlendCastNode(il->fromnode.get()) != gin) {
                            continue;
                        }
                        const bNodeSocket *gOut = BlendCastSocket(il->fromsock.get());
                        if (gOut == nullptr || !BlendNetworkSocketsMatch(*gOut, *hToSock)) {
                            continue;
                        }
                        const bNode *inner = BlendCastNode(il->tonode.get());
                        if (inner == nullptr || inner->name[0] == '\0') {
                            continue;
                        }
                        FlatLink bridge;
                        bridge.from = qname(hFrom->name);
                        bridge.to = subPrefix + inner->name;
                        bridge.fromSock = sockLabel(BlendCastSocket(hl->fromsock.get()));
                        bridge.toSock = sockLabel(BlendCastSocket(il->tosock.get()));
                        flatLinks.push_back(std::move(bridge));
                    }
                }
            }

            // Bridge GroupOutput sources -> host consumers.
            for (const bNodeLink *hl : gg.links) {
                if (hl == nullptr || BlendCastNode(hl->fromnode.get()) != gn) {
                    continue;
                }
                const bNode *hTo = BlendCastNode(hl->tonode.get());
                const bNodeSocket *hFromSock = BlendCastSocket(hl->fromsock.get());
                if (hTo == nullptr || hTo->name[0] == '\0' || hFromSock == nullptr) {
                    continue;
                }
                for (const bNode *gout : sub.nodes) {
                    if (gout == nullptr || !BlendNodeIsGroupOutput(*gout)) {
                        continue;
                    }
                    for (const bNodeLink *il : sub.links) {
                        if (il == nullptr || BlendCastNode(il->tonode.get()) != gout) {
                            continue;
                        }
                        const bNodeSocket *gIn = BlendCastSocket(il->tosock.get());
                        if (gIn == nullptr || !BlendNetworkSocketsMatch(*gIn, *hFromSock)) {
                            continue;
                        }
                        const bNode *inner = BlendCastNode(il->fromnode.get());
                        if (inner == nullptr || inner->name[0] == '\0') {
                            continue;
                        }
                        FlatLink bridge;
                        bridge.from = subPrefix + inner->name;
                        bridge.to = qname(hTo->name);
                        bridge.fromSock = sockLabel(BlendCastSocket(il->fromsock.get()));
                        bridge.toSock = sockLabel(BlendCastSocket(hl->tosock.get()));
                        flatLinks.push_back(std::move(bridge));
                    }
                }
            }

            appendGraph(sub, subPrefix, depth + 1);
        }
    };
    appendGraph(g, std::string(), 0);

    auto pushUnique = [](std::vector<std::string> &dst, const std::string &name) {
        if (name.empty()) {
            return;
        }
        if (std::find(dst.begin(), dst.end(), name) == dst.end()) {
            dst.push_back(name);
        }
    };
    std::map<std::string, std::vector<std::string>> parentsOf;
    std::map<std::string, std::vector<std::string>> childrenOf;
    std::vector<std::string> roots;
    std::vector<std::string> aovRoots;
    for (const FlatNode &fn : flatNodes) {
        if (fn.node == nullptr || fn.name.find('/') != std::string::npos) {
            continue;
        }
        bool isRoot = false;
        switch (rootKind) {
        case BlendShaderNetRoot::Material:
            isRoot = BlendNodeIsOutput(*fn.node);
            break;
        case BlendShaderNetRoot::World:
            isRoot = BlendNodeIsOutputWorld(*fn.node);
            break;
        case BlendShaderNetRoot::Light:
            isRoot = BlendNodeIsOutputLight(*fn.node);
            break;
        case BlendShaderNetRoot::LineStyle:
            isRoot = BlendNodeIsOutputLineStyle(*fn.node);
            break;
        }
        if (isRoot) {
            pushUnique(roots, fn.name);
        }
        if (BlendNodeIsOutputAov(*fn.node)) {
            pushUnique(aovRoots, fn.name);
        }
    }
    for (const FlatLink &l : flatLinks) {
        pushUnique(childrenOf[l.from], l.to);
        pushUnique(parentsOf[l.to], l.from);
    }

    BlendHostProceduralKinds hostProc;
    hostProc.Collect(g);

    rapidjson::Document nj;
    nj.SetObject();
    auto &a = nj.GetAllocator();
    BlendJsonAddInt(nj, a, "schemaVersion", 1);
    BlendJsonAddString(nj, a, "eval", "host");
    BlendJsonAddBool(nj, a, "assimpEval", false);
    BlendJsonAddStringArray(nj, a, "roots", roots);
    BlendJsonAddStringArray(nj, a, "aovRoots", aovRoots);

    rapidjson::Value nodes(rapidjson::kArrayType);
    for (const FlatNode &fn : flatNodes) {
        const bNode *n = fn.node;
        if (n == nullptr) {
            continue;
        }
        rapidjson::Value node(rapidjson::kObjectType);
        if (n->idname[0] != '\0') {
            BlendJsonAddString(node, a, "idname", n->idname);
        } else {
            BlendJsonAddInt(node, a, "type", n->type);
        }
        BlendJsonAddString(node, a, "name", fn.name);
        BlendEmitShaderNodeCategory(node, a, *n);
        if (BlendNodeIsCurveMapping(*n)) {
            // Complete DNA CurveMapping (cm[4] = R/G/B/Combined or X/Y/Z/-; points, handles,
            // extend_mode, black/white, clip rect). Missing data is flagged, never silent.
            rapidjson::Document cmDoc(&a);
            if (!n->curveMappingJson.empty() && !cmDoc.Parse(n->curveMappingJson.c_str()).HasParseError() && cmDoc.IsObject()) {
                // R2 #4: file version Presence for legacy CUMA extrapolate bit migrate
                // (versioning_280 !ATLEAST(282,2): CurveMap.flag bit0 -> CurveMapping.flag bit4).
                bool needsLegacy = false;
                if (db != nullptr) {
                    BlendJsonAddInt(cmDoc, a, "blendFileVersion", db->blender_file_version);
                    if (db->has_blender_file_subversion) {
                        BlendJsonAddInt(cmDoc, a, "blendFileSubversion", db->blender_file_subversion);
                    }
                    const int ver = db->blender_file_version;
                    const int sub = db->has_blender_file_subversion ? db->blender_file_subversion : 0;
                    needsLegacy = (ver < 282) || (ver == 282 && sub < 2);
                    BlendJsonAddBool(cmDoc, a, "needsLegacyExtrapolateMigrate", needsLegacy);
                }
                // RNA extrapolate from DNA CurveMapping.flag CUMA_EXTEND_EXTRAPOLATE (1<<4).
                // Pre-282.2: also honour legacy CurveMap.flag bit0 when Present in dump.
                constexpr int kCumaExtendExtrapolate = 1 << 4;
                constexpr int kCumaExtendExtrapolateOld = 1;
                bool extrapolate = false;
                bool haveExtrapolate = false;
                if (cmDoc.HasMember("flag") && cmDoc["flag"].IsInt()) {
                    extrapolate = (cmDoc["flag"].GetInt() & kCumaExtendExtrapolate) != 0;
                    haveExtrapolate = true;
                }
                if (needsLegacy && cmDoc.HasMember("cm") && cmDoc["cm"].IsArray()) {
                    for (const auto &cm : cmDoc["cm"].GetArray()) {
                        if (cm.IsObject() && cm.HasMember("flag") && cm["flag"].IsInt() &&
                                (cm["flag"].GetInt() & kCumaExtendExtrapolateOld) != 0) {
                            extrapolate = true;
                            haveExtrapolate = true;
                            break;
                        }
                    }
                }
                if (haveExtrapolate) {
                    BlendJsonAddBool(cmDoc, a, "extrapolate", extrapolate);
                }
                node.AddMember("curveMapping", rapidjson::Value(cmDoc, a), a);
            } else {
                BlendJsonAddString(node, a, "curveMappingStatus", n->storageAddr == 0 ? "storageNull" : "unresolved");
            }
        }
        if (!n->nodeDnaJson.empty()) {
            rapidjson::Document ndDoc(&a);
            if (!ndDoc.Parse(n->nodeDnaJson.c_str()).HasParseError() && ndDoc.IsObject()) {
                node.AddMember("nodeDna", rapidjson::Value(ndDoc, a), a);
            }
        }
        if (!n->storageDumpJson.empty()) {
            rapidjson::Document sdDoc(&a);
            if (!sdDoc.Parse(n->storageDumpJson.c_str()).HasParseError() && sdDoc.IsObject()) {
                node.AddMember("storageDump", rapidjson::Value(sdDoc, a), a);
            }
        }
        if (!n->scriptJson.empty()) {
            rapidjson::Document scDoc(&a);
            if (!scDoc.Parse(n->scriptJson.c_str()).HasParseError() && scDoc.IsObject()) {
                if (conv != nullptr) {
                    // Same path handling as Image filepaths: host-relative, '/' separators.
                    const auto rewrite = [&](rapidjson::Value &obj) {
                        const auto fp = obj.IsObject() ? obj.FindMember("filepath") : obj.MemberEnd();
                        if (obj.IsObject() && fp != obj.MemberEnd() && fp->value.IsString() && fp->value.GetStringLength() > 0) {
                            const std::string p = BlendEmitExternalImagePath(*conv, fp->value.GetString());
                            fp->value.SetString(p.c_str(), static_cast<rapidjson::SizeType>(p.size()), scDoc.GetAllocator());
                        }
                    };
                    rewrite(scDoc);
                    const auto tx = scDoc.FindMember("text");
                    if (tx != scDoc.MemberEnd()) {
                        rewrite(tx->value);
                    }
                }
                // Host convenience (0al55): mirror DNA Text UTF-8 as script.source when Present.
                if (scDoc.FindMember("source") == scDoc.MemberEnd()) {
                    const auto tx = scDoc.FindMember("text");
                    if (tx != scDoc.MemberEnd() && tx->value.IsObject()) {
                        const auto src = tx->value.FindMember("source");
                        if (src != tx->value.MemberEnd() && src->value.IsString() && src->value.GetStringLength() > 0) {
                            scDoc.AddMember("source", rapidjson::Value(src->value, scDoc.GetAllocator()),
                                    scDoc.GetAllocator());
                        }
                    }
                }
                node.AddMember("script", rapidjson::Value(scDoc, a), a);
            }
        }
        {
            const auto pit = parentsOf.find(fn.name);
            if (pit != parentsOf.end() && !pit->second.empty()) {
                BlendJsonAddStringArray(node, a, "parents", pit->second);
            }
            const auto cit = childrenOf.find(fn.name);
            if (cit != childrenOf.end() && !cit->second.empty()) {
                BlendJsonAddStringArray(node, a, "children", cit->second);
            }
        }
        if (BlendNodeIsTexBrick(*n)) {
            BlendJsonAddString(node, a, "procedural", "TexBrick");
        } else if (BlendNodeIsRGBCurve(*n)) {
            BlendJsonAddString(node, a, "kind", "RGBCurve");
        } else if (n->idname[0] != '\0' && BlendDnaCStrEq(n->idname, "ShaderNodeVertexColor")) {
            BlendJsonAddString(node, a, "kind", "VertexColor");
        } else if (n->idname[0] != '\0' && BlendDnaCStrEq(n->idname, "ShaderNodeAttribute")) {
            BlendJsonAddString(node, a, "kind", "Attribute");
            if (n->storage && BlendElemConvertedHullIs(*(n->storage), "NodeShaderAttribute")) {
                const auto *attr = static_cast<const NodeShaderAttribute *>(n->storage.get());
                if (attr->name[0] != '\0') {
                    BlendJsonAddString(node, a, "attributeName", attr->name);
                }
            }
        } else if (n->idname[0] != '\0' && BlendDnaCStrEq(n->idname, "ShaderNodeObjectInfo")) {
            BlendJsonAddString(node, a, "kind", "ObjectInfo");
        } else if (BlendNodeIsColorRamp(*n)) {
            BlendJsonAddString(node, a, "procedural", "ColorRamp");
        } else if (BlendNodeIsTexNoise(*n)) {
            BlendJsonAddString(node, a, "procedural", "TexNoise");
        } else if (BlendNodeIsTexMusgrave(*n)) {
            BlendJsonAddString(node, a, "procedural", "TexMusgrave");
        } else if (BlendNodeIsMapping(*n)) {
            BlendJsonAddString(node, a, "kind", "Mapping");
        } else if (BlendNodeIsUVMap(*n)) {
            BlendJsonAddString(node, a, "kind", "UVMap");
        } else if (BlendNodeIsTexCoord(*n)) {
            BlendJsonAddString(node, a, "kind", "TexCoord");
        } else if (BlendNodeIsMixShader(*n)) {
            BlendJsonAddString(node, a, "kind", "MixShader");
        } else if (BlendNodeIsFresnel(*n)) {
            BlendJsonAddString(node, a, "kind", "Fresnel");
        } else if (BlendNodeIsPrincipled(*n)) {
            BlendJsonAddString(node, a, "kind", "Principled");
        } else if (BlendNodeIsGlass(*n)) {
            BlendJsonAddString(node, a, "kind", "Glass");
        } else if (BlendNodeIsGlossy(*n)) {
            BlendJsonAddString(node, a, "kind", "Glossy");
        } else if (BlendNodeIsDiffuse(*n)) {
            BlendJsonAddString(node, a, "kind", "Diffuse");
        } else if (BlendNodeIsHair(*n)) {
            BlendJsonAddString(node, a, "kind", "Hair");
        } else if (n->idname[0] != '\0' && BlendDnaCStrEq(n->idname, "ShaderNodeTexIES")) {
            BlendJsonAddString(node, a, "kind", "TexIES");
        } else if (n->idname[0] != '\0' && BlendDnaCStrEq(n->idname, "ShaderNodeShaderToRGB")) {
            BlendJsonAddString(node, a, "kind", "ShaderToRGB");
        } else if (n->idname[0] != '\0' && BlendDnaCStrEq(n->idname, "ShaderNodeEeveeSpecular")) {
            BlendJsonAddString(node, a, "kind", "EeveeSpecular");
        } else if (BlendNodeIsAnyShaderOutput(*n)) {
            BlendEmitOutputPresence(node, a, *n);
        } else if (BlendNodeIsAddShader(*n)) {
            BlendJsonAddString(node, a, "kind", "AddShader");
        } else if (BlendNodeIsEmission(*n)) {
            BlendJsonAddString(node, a, "kind", "Emission");
        } else if (BlendNodeIsMath(*n) || BlendNodeIsMapRange(*n)) {
            BlendEmitMathMapRangePresence(node, a, *n);
        } else if (BlendNodeIsMixColor(*n)) {
            BlendJsonAddString(node, a, "kind", "Mix");
            BlendEmitMixBlendPresence(node, a, *n);
        } else if (fn.groupStub) {
            BlendJsonAddString(node, a, "kind", "Group");
            if (fn.groupExpanded) {
                BlendJsonAddBool(node, a, "expanded", true);
            }
            if (!fn.groupTree.empty()) {
                BlendJsonAddString(node, a, "groupTree", fn.groupTree);
            }
        } else if (BlendNodeIsGroupInput(*n)) {
            BlendJsonAddString(node, a, "kind", "GroupInput");
            // R2 #5: leftover GroupInput after expand is HostEval (no Assimp Fac invent).
            BlendJsonAddString(node, a, "hostEval", "optional");
        } else if (BlendNodeIsGroupOutput(*n)) {
            BlendJsonAddString(node, a, "kind", "GroupOutput");
        }
        BlendEmitShaderCustomPresence(node, a, *n);

        const BlendNodeGraph *own = fn.graph != nullptr ? fn.graph : &g;
        rapidjson::Value inputs(rapidjson::kArrayType);
        bool haveLoc = false, haveRot = false, haveScl = false;
        BlendPtrVisit blendVisit36;
        for (std::shared_ptr<ElemBase> cur = n->inputs.first; cur && blendVisit36.enter(cur.get());) {
            const bNodeSocket *sock = BlendCastSocket(cur.get());
            if (sock == nullptr) {
                break;
            }
            const bool linked = own->FindLinkToSocket(*sock) != nullptr;
            float f = 0.f;
            float rgba[4] = { 0, 0, 0, 0 };
            float vec[3] = { 0, 0, 0 };
            int iv = 0;
            const bool gotF = !linked && BlendReadSocketFloat(*sock, f);
            const bool gotC = !linked && BlendReadSocketColor(*sock, rgba);
            const bool gotV = !linked && BlendReadSocketVector(*sock, vec);
            const bool gotI = !linked && BlendReadSocketInt(*sock, iv);
            bool gotBVal = false;
            float rotV[3] = { 0, 0, 0 };
            int menuV = 0;
            const char *strV = nullptr;
            const bool gotB = !linked && BlendReadSocketBool(*sock, gotBVal);
            const bool gotR = !linked && BlendReadSocketRotation(*sock, rotV);
            const bool gotM = !linked && BlendReadSocketMenu(*sock, menuV);
            const bool gotS = !linked && BlendReadSocketString(*sock, strV);
            (void)gotBVal;
            (void)rotV;
            (void)menuV;
            (void)strV;
            if (gotF || gotC || gotV || gotI || gotB || gotR || gotM || gotS || linked) {
                const char *sname = sock->identifier[0] != '\0' ? sock->identifier : sock->name;
                rapidjson::Value inp(rapidjson::kObjectType);
                BlendJsonAddString(inp, a, "name", sname);
                BlendJsonAddInt(inp, a, "type", sock->type);
                if (const char *tn = BlendSockDatatypeName(sock->type)) {
                    BlendJsonAddString(inp, a, "typeName", tn);
                }
                // eNodeSocketFlag as stored: SOCK_HIDDEN=2, SOCK_UNAVAIL=8, SOCK_MULTI_INPUT=2048.
                BlendJsonAddInt(inp, a, "flag", sock->flag);
                BlendJsonAddBool(inp, a, "unavailable", (sock->flag & 8) != 0);
                BlendJsonAddBool(inp, a, "hidden", (sock->flag & 2) != 0);
                BlendJsonAddBool(inp, a, "multiInput", (sock->flag & 2048) != 0);
                if (linked) {
                    BlendJsonAddBool(inp, a, "linked", true);
                    // R1: DNA socket default_value remains Present when linked.
                    BlendEmitSocketDefaultValue(inp, a, *sock, *n, db, true);
                    // R2 #5: Fac / value paths through GroupInput need HostEval.
                    if (BlendNodeIsGroupInput(*n) || BlendSockNameIs(*sock, "Fac")) {
                        BlendJsonAddString(inp, a, "hostEval", "optional");
                    }
                } else {
                    BlendEmitSocketDefaultValue(inp, a, *sock, *n, db, false);
                    if (gotV) {
                        if (BlendSockNameIsAny(*sock, { "Location" })) {
                            haveLoc = true;
                        } else if (BlendSockNameIsAny(*sock, { "Rotation" })) {
                            haveRot = true;
                        } else if (BlendSockNameIsAny(*sock, { "Scale" })) {
                            haveScl = true;
                        }
                    }
                }
                inputs.PushBack(inp, a);
            }
            cur = sock->next;
        }
        if (BlendNodeIsMapping(*n) && n->storage && n->storage->dna_type &&
                BlendElemConvertedHullIs(*(n->storage), "TexMapping")) {
            const auto *tm = static_cast<const TexMapping *>(n->storage.get());
            auto emitVec = [&](const char *name, const float v[3], bool &have) {
                if (have) {
                    return;
                }
                rapidjson::Value inp(rapidjson::kObjectType);
                BlendJsonAddString(inp, a, "name", name);
                BlendJsonAddFloat3(inp, a, "vector", v[0], v[1], v[2]);
                BlendJsonAddString(inp, a, "source", "TexMapping");
                inputs.PushBack(inp, a);
                have = true;
            };
            emitVec("Location", tm->loc, haveLoc);
            emitVec("Rotation", tm->rot, haveRot);
            emitVec("Scale", tm->size, haveScl);
        }
        {
            rapidjson::Value k("inputs", a);
            node.AddMember(k, inputs, a);
        }

        // Complete authored node editor data and every socket as stored (Host decides availability).
        if (n->hasFlag) {
            // eNode_Flag: NODE_HIDDEN = 1<<1, NODE_MUTED = 1<<9. Output nodes already carry
            // flag/isActiveOutput/target from BlendEmitOutputPresence.
            if (!node.HasMember("flag")) {
                BlendJsonAddInt(node, a, "flag", n->flag);
                BlendJsonAddBool(node, a, "isActiveOutput", (n->flag & kBlendNodeDoOutput) != 0);
            }
            BlendJsonAddBool(node, a, "mute", (n->flag & 512) != 0);
            BlendJsonAddBool(node, a, "hide", (n->flag & 2) != 0);
        }
        if (n->hasLabel && n->label[0] != '\0') {
            BlendJsonAddString(node, a, "label", n->label);
        }
        if (n->hasLocation) {
            BlendJsonAddFloat3(node, a, "location", n->location[0], n->location[1], 0.f);
        }
        if (n->hasSize) {
            BlendJsonAddDouble(node, a, "width", n->width);
            BlendJsonAddDouble(node, a, "height", n->height);
        }
        if (const bNode *par = BlendCastNode(n->parent.get())) {
            if (par->name[0] != '\0') {
                const size_t own = BlendStrnlen(n->name, sizeof(n->name));
                const std::string prefix = fn.name.size() >= own ? fn.name.substr(0, fn.name.size() - own) : std::string();
                BlendJsonAddString(node, a, "parentFrame", prefix + par->name);
            }
        }
        for (int dir = 0; dir < 2; ++dir) {
            rapidjson::Value socks(rapidjson::kArrayType);
            int sockIndex = 0;
            BlendPtrVisit blendVisit37;
            for (std::shared_ptr<ElemBase> cur = (dir == 0 ? n->inputs.first : n->outputs.first); cur && blendVisit37.enter(cur.get());) {
                const bNodeSocket *sock = BlendCastSocket(cur.get());
                if (sock == nullptr) {
                    break;
                }
                rapidjson::Value so(rapidjson::kObjectType);
                BlendJsonAddInt(so, a, "index", sockIndex++);
                BlendJsonAddString(so, a, "identifier", sock->identifier);
                BlendJsonAddString(so, a, "name", sock->name);
                BlendJsonAddInt(so, a, "type", sock->type);
                if (const char *tn = BlendSockDatatypeName(sock->type)) {
                    BlendJsonAddString(so, a, "typeName", tn);
                }
                BlendJsonAddInt(so, a, "flag", sock->flag);
                BlendJsonAddBool(so, a, "unavailable", (sock->flag & 8) != 0);
                BlendJsonAddBool(so, a, "hidden", (sock->flag & 2) != 0);
                BlendJsonAddBool(so, a, "multiInput", (sock->flag & 2048) != 0);
                bool isLinked = (dir == 0) ? own->FindLinkToSocket(*sock) != nullptr : false;
                if (dir == 1) {
                    for (const bNodeLink *l : own->links) {
                        if (l != nullptr && BlendCastSocket(l->fromsock.get()) == sock) {
                            isLinked = true;
                            break;
                        }
                    }
                }
                BlendJsonAddBool(so, a, "linked", isLinked);
                BlendEmitSocketDefaultValue(so, a, *sock, *n, db, false);
                socks.PushBack(so, a);
                cur = sock->next;
            }
            rapidjson::Value k(dir == 0 ? "inSockets" : "outSockets", a);
            node.AddMember(k, socks, a);
        }

        // RGB / Value nodes carry their constant in the output socket default_value.
        const bool constNode = (n->idname[0] != '\0' && (BlendDnaCStrEq(n->idname, "ShaderNodeRGB") ||
                                                                BlendDnaCStrEq(n->idname, "ShaderNodeValue"))) ||
                               n->type == kSH_NODE_RGB || n->type == kSH_NODE_VALUE;
        if (constNode) {
            rapidjson::Value outputs(rapidjson::kArrayType);
            BlendPtrVisit blendVisit38;
            for (std::shared_ptr<ElemBase> cur = n->outputs.first; cur && blendVisit38.enter(cur.get());) {
                const bNodeSocket *sock = BlendCastSocket(cur.get());
                if (sock == nullptr) {
                    break;
                }
                float f = 0.f;
                float rgba[4] = { 0, 0, 0, 0 };
                const bool gotC = BlendReadSocketColor(*sock, rgba);
                const bool gotF = !gotC && BlendReadSocketFloat(*sock, f);
                if (gotC || gotF) {
                    const char *sname = sock->identifier[0] != '\0' ? sock->identifier : sock->name;
                    rapidjson::Value out(rapidjson::kObjectType);
                    BlendJsonAddString(out, a, "name", sname);
                    if (gotC) {
                        BlendJsonAddFloat4(out, a, "rgba", rgba[0], rgba[1], rgba[2], rgba[3]);
                    } else {
                        BlendJsonAddDouble(out, a, "value", f);
                    }
                    outputs.PushBack(out, a);
                }
                cur = sock->next;
            }
            if (!outputs.Empty()) {
                rapidjson::Value k("outputs", a);
                node.AddMember(k, outputs, a);
            }
        }

        if (BlendNodeIsTexImage(*n) || BlendNodeIsTexEnvironment(*n)) {
            const Image *img = BlendNodeImage(*n);
            // imageAssigned=false: DNA bNode.id is null (authored without image);
            // true without "image": ID referenced but not resolvable (extraction gap).
            BlendJsonAddBool(node, a, "imageAssigned", n->idPtrSet);
            if (img != nullptr) {
                const char *disp = BlendImageDisplayPath(img);
                if (disp != nullptr && disp[0] != '\0') {
                    BlendJsonAddString(node, a, "image", disp);
                } else if (img->name[0] != '\0') {
                    const char *nm = img->name[0] != '\0' && img->name[1] != '\0' &&
                                                     (img->name[0] == 'I' && img->name[1] == 'M') ?
                                             img->name + 2 :
                                             img->name;
                    if (nm[0] != '\0') {
                        BlendJsonAddString(node, a, "image", nm);
                    }
                }
            }
        }

        if (n->storage) {
            BlendEmitNodeStorageJson(node, a, n->storage.get(), db, rootKind);
        }
        BlendEmitShaderRnaProperties(node, a, *n);
        BlendMergeShaderRnaProperties(node, a);
        nodes.PushBack(node, a);
    }
    {
        rapidjson::Value k("nodes", a);
        nj.AddMember(k, nodes, a);
    }

    rapidjson::Value links(rapidjson::kArrayType);
    for (const FlatLink &l : flatLinks) {
        if (l.from.empty() || l.to.empty()) {
            continue;
        }
        rapidjson::Value lk(rapidjson::kObjectType);
        BlendJsonAddString(lk, a, "from", l.from);
        BlendJsonAddString(lk, a, "to", l.to);
        if (!l.fromSock.empty()) {
            BlendJsonAddString(lk, a, "fromSock", l.fromSock);
        }
        if (!l.toSock.empty()) {
            BlendJsonAddString(lk, a, "toSock", l.toSock);
        }
        if (l.hasFlag) {
            // NODE_LINK_VALID = 1<<1, NODE_LINK_MUTED = 1<<4 (bridge links carry no flag).
            BlendJsonAddInt(lk, a, "flag", l.flag);
            BlendJsonAddBool(lk, a, "isValid", (l.flag & 2) != 0);
            BlendJsonAddBool(lk, a, "isMuted", (l.flag & 16) != 0);
        }
        links.PushBack(lk, a);
    }
    {
        rapidjson::Value k("links", a);
        nj.AddMember(k, links, a);
    }
    BlendAnnotateShaderNetworkWalk(nj);
    hostProc.AppendJsonArray(nj, a);
    return nj;
}

rapidjson::Document BlendBuildShaderNetworkJson(const Assimp::Blender::Material &mat,
        Assimp::Blender::ConversionData &conv, const BlendNodeGraph &g) {
    (void)mat;
    return BlendBuildShaderNetworkJson(g, BlendShaderNetRoot::Material, &conv.db, &conv);
}

rapidjson::Document BlendBuildShaderNetworkJson(const Assimp::Blender::Material &mat,
        Assimp::Blender::ConversionData &conv) {
    using namespace Assimp::Blender;
    if (!mat.nodetree) {
        return rapidjson::Document();
    }
    return BlendBuildShaderNetworkJson(mat, conv, BlendGraphCacheGet(conv, *mat.nodetree));
}

void BlendApplyFlatToMaterial(aiMaterial *mout, const BlendShaderFlat &flat,
        Assimp::Blender::ConversionData &conv_data, unsigned matIndex) {
    if (mout == nullptr || !flat.ok) {
        return;
    }
    if (flat.hasBaseColor) {
        aiColor4D base(flat.baseColor[0], flat.baseColor[1], flat.baseColor[2], flat.baseColor[3]);
        mout->AddProperty(&base, 1, AI_MATKEY_BASE_COLOR);
        aiColor3D diff(flat.baseColor[0], flat.baseColor[1], flat.baseColor[2]);
        mout->AddProperty(&diff, 1, AI_MATKEY_COLOR_DIFFUSE);
    }
    if (flat.hasMetallic) {
        mout->AddProperty(&flat.metallic, 1, AI_MATKEY_METALLIC_FACTOR);
    }
    if (flat.hasRoughness) {
        mout->AddProperty(&flat.roughness, 1, AI_MATKEY_ROUGHNESS_FACTOR);
        // R1: Host inventory may see DNA default while bakery HostEvals a linked graph.
        if (flat.mapRoughness) {
            const int linked = 1;
            mout->AddProperty(&linked, 1, "$mat.blend.roughnessMapped", 0, 0);
        }
    }
    if (flat.hasSpecular) {
        mout->AddProperty(&flat.specular, 1, AI_MATKEY_SPECULAR_FACTOR);
    }
    if (flat.hasIor) {
        mout->AddProperty(&flat.ior, 1, AI_MATKEY_REFRACTI);
    }
    if (flat.hasTransmission) {
        mout->AddProperty(&flat.transmission, 1, AI_MATKEY_TRANSMISSION_FACTOR);
    }
    if (flat.hasAlpha) {
        mout->AddProperty(&flat.alpha, 1, AI_MATKEY_OPACITY);
    }
    if (flat.hasCoatWeight) {
        mout->AddProperty(&flat.coatWeight, 1, AI_MATKEY_CLEARCOAT_FACTOR);
    }
    if (flat.hasCoatRoughness) {
        mout->AddProperty(&flat.coatRoughness, 1, AI_MATKEY_CLEARCOAT_ROUGHNESS_FACTOR);
    }
    if (flat.hasEmissionStrength) {
        mout->AddProperty(&flat.emissionStrength, 1, AI_MATKEY_EMISSIVE_INTENSITY);
    }
    // 0al57 Image-Emission Presence:
    // - emission map Present: never publish Ke=(0,0,0) (false Presence / kill-black).
    //   Linked unread Color -> glTF-aligned factor (1,1,1); Strength stays intensity.
    // - constant Color without map: Ke = color (* strength when intensity unread).
    if (flat.mapEmission) {
        aiColor3D emit(1.f, 1.f, 1.f);
        if (flat.hasEmissionColor) {
            const float sum = flat.emissionColor[0] + flat.emissionColor[1] + flat.emissionColor[2];
            if (sum > 1e-4f) {
                emit.r = flat.emissionColor[0];
                emit.g = flat.emissionColor[1];
                emit.b = flat.emissionColor[2];
            }
            // else keep (1,1,1) - unread/zero Color with map is not authored black.
        }
        mout->AddProperty(&emit, 1, AI_MATKEY_COLOR_EMISSIVE);
    } else if (flat.hasEmissionColor) {
        const float sum = flat.emissionColor[0] + flat.emissionColor[1] + flat.emissionColor[2];
        if (sum > 1e-4f && (!flat.hasEmissionStrength || flat.emissionStrength > 0.f)) {
            aiColor3D emit(flat.emissionColor[0], flat.emissionColor[1], flat.emissionColor[2]);
            if (flat.hasEmissionStrength) {
                emit.r *= flat.emissionStrength;
                emit.g *= flat.emissionStrength;
                emit.b *= flat.emissionStrength;
            }
            mout->AddProperty(&emit, 1, AI_MATKEY_COLOR_EMISSIVE);
        }
    }
    BlendAttachNodeImage(mout, flat.mapBaseColor, aiTextureType_BASE_COLOR, conv_data, matIndex, "baseColor");
    if (flat.mapBaseColor) {
        BlendAttachNodeImage(mout, flat.mapBaseColor, aiTextureType_DIFFUSE, conv_data, matIndex, "baseColor");
    }
    BlendAttachNodeImage(mout, flat.mapRoughness, aiTextureType_DIFFUSE_ROUGHNESS, conv_data, matIndex, "roughness");
    BlendAttachNodeImage(mout, flat.mapMetallic, aiTextureType_METALNESS, conv_data, matIndex, "metallic");
    BlendAttachNodeImage(mout, flat.mapNormal, aiTextureType_NORMALS, conv_data, matIndex, "normal");
    // Typed EMISSIVE (+ EMISSION_COLOR twin) for Viewer Looks; usage=emission for HostEval.
    BlendAttachNodeImage(mout, flat.mapEmission, aiTextureType_EMISSIVE, conv_data, matIndex, "emission");
    BlendAttachNodeImage(mout, flat.mapEmission, aiTextureType_EMISSION_COLOR, conv_data, matIndex, "emission");
}

static rapidjson::Value BlendMapJson(const BlendTexMap &map, const Assimp::Blender::ConversionData &conv,
        rapidjson::Document::AllocatorType &a) {
    if (!map.img) {
        return rapidjson::Value();
    }
    const char *disp = BlendImageDisplayPath(map.img);
    if (disp == nullptr || disp[0] == '\0') {
        return rapidjson::Value();
    }
    const std::string path = BlendEmitExternalImagePath(conv, disp);
    if (path.empty()) {
        return rapidjson::Value();
    }
    if (map.uvname[0] != '\0') {
        rapidjson::Value o(rapidjson::kObjectType);
        BlendJsonAddString(o, a, "image", path);
        BlendJsonAddString(o, a, "uv", map.uvname);
        return o;
    }
    rapidjson::Value s;
    s.SetString(path.c_str(), static_cast<rapidjson::SizeType>(path.size()), a);
    return s;
}

rapidjson::Document BlendBuildMaterialSidecarJson(const Assimp::Blender::Material &mat, const BlendShaderFlat &flat,
        Assimp::Blender::ConversionData &conv_data,
        const std::vector<BlendMapInventoryEntry> &inventory,
        const BlendNodeGraph *prebuiltGraph = nullptr) {
    rapidjson::Document mjson;
    mjson.SetObject();
    auto &a = mjson.GetAllocator();
    BlendJsonAddInt(mjson, a, "schemaVersion", 1);
    {
        rapidjson::Value source(rapidjson::kObjectType);
        BlendJsonAddString(source, a, "format", "blend");
        rapidjson::Value sk("source", a);
        mjson.AddMember(sk, source, a);
    }
    {
        rapidjson::Value sh(rapidjson::kObjectType);
        BlendJsonAddStringN(sh, a, "name", mat.id.name + 2, MaxNameLen - 2);
        if (mat.nodetree) {
            BlendJsonAddBool(sh, a, "use_nodes", true);
            BlendJsonAddString(sh, a, "engine", "CYCLES|EEVEE");
            if (flat.ok && flat.output != nullptr) {
                BlendJsonAddString(sh, a, "output", flat.output);
            }
            if (flat.mixedGraph) {
                BlendJsonAddBool(sh, a, "mixedGraph", true);
            }
            if (flat.addShader) {
                BlendJsonAddBool(sh, a, "addShader", true);
            }
        } else {
            BlendJsonAddBool(sh, a, "use_nodes", false);
            BlendJsonAddString(sh, a, "engine", "INTERNAL");
        }
        rapidjson::Value k("BLEND_shader", a);
        mjson.AddMember(k, sh, a);
    }
    {
        rapidjson::Document eng;
        eng.SetObject();
        BlendEmitEngineIdPropGroups(mat.id.properties.get(), eng, eng.GetAllocator());
        if (!eng.ObjectEmpty()) {
            BlendJsonMergeObject(mjson, a, eng);
        }
        // 0al65: emission_sampling int 0..4 (+ sample_as_light false -> NONE).
        BlendEmitMaterialCyclesWithVersioning(mjson, a, conv_data.db);
    }
    if (mat.hasBlendMethod) {
        const char *dnaName = nullptr;
        switch (static_cast<unsigned char>(mat.blend_method)) {
        case 0:
            dnaName = "OPAQUE";
            break;
        case 3:
            dnaName = "CLIP";
            break;
        case 4:
            dnaName = "HASHED";
            break;
        case 5:
            dnaName = "BLEND";
            break;
        default:
            break;
        }
        if (dnaName != nullptr) {
            rapidjson::Value alpha(rapidjson::kObjectType);
            BlendJsonAddString(alpha, a, "blendMethod", dnaName);
            if (mat.hasAlphaThreshold && BlendCStrEq(dnaName, "CLIP")) {
                BlendJsonAddDouble(alpha, a, "alphaThreshold", mat.alpha_threshold);
            }
            rapidjson::Value k("BLEND_alpha", a);
            mjson.AddMember(k, alpha, a);
        }
    }
    BlendEmitMaterialOutsideTreeSettings(mjson, a, mat);
    if (flat.HasAnyFactor()) {
        rapidjson::Value princ(rapidjson::kObjectType);
        if (flat.hasBaseColor) {
            BlendJsonAddFloat4(princ, a, "baseColor", flat.baseColor[0], flat.baseColor[1],
                    flat.baseColor[2], flat.baseColor[3]);
        }
        if (flat.hasMetallic) {
            BlendJsonAddDouble(princ, a, "metallic", flat.metallic);
        }
        if (flat.hasRoughness) {
            BlendJsonAddDouble(princ, a, "roughness", flat.roughness);
        }
        if (flat.hasSpecular) {
            BlendJsonAddDouble(princ, a, "specular", flat.specular);
        }
        if (flat.hasIor) {
            BlendJsonAddDouble(princ, a, "ior", flat.ior);
        }
        if (flat.hasTransmission) {
            BlendJsonAddDouble(princ, a, "transmission", flat.transmission);
        }
        if (flat.hasAlpha) {
            BlendJsonAddDouble(princ, a, "alpha", flat.alpha);
        }
        if (flat.hasEmissionColor) {
            BlendJsonAddFloat3(princ, a, "emissionColor", flat.emissionColor[0], flat.emissionColor[1],
                    flat.emissionColor[2]);
        }
        if (flat.hasEmissionStrength) {
            BlendJsonAddDouble(princ, a, "emissionStrength", flat.emissionStrength);
        }
        if (flat.hasCoatWeight) {
            BlendJsonAddDouble(princ, a, "coatWeight", flat.coatWeight);
        }
        if (flat.hasCoatRoughness) {
            BlendJsonAddDouble(princ, a, "coatRoughness", flat.coatRoughness);
        }
        if (flat.mapBaseColor || flat.mapRoughness || flat.mapMetallic || flat.mapNormal || flat.mapEmission) {
            rapidjson::Value maps(rapidjson::kObjectType);
            {
                rapidjson::Value k("baseColor", a);
                maps.AddMember(k, BlendMapJson(flat.mapBaseColor, conv_data, a), a);
            }
            {
                rapidjson::Value k("roughness", a);
                maps.AddMember(k, BlendMapJson(flat.mapRoughness, conv_data, a), a);
            }
            {
                rapidjson::Value k("metallic", a);
                maps.AddMember(k, BlendMapJson(flat.mapMetallic, conv_data, a), a);
            }
            {
                rapidjson::Value k("normal", a);
                maps.AddMember(k, BlendMapJson(flat.mapNormal, conv_data, a), a);
            }
            {
                rapidjson::Value k("emission", a);
                maps.AddMember(k, BlendMapJson(flat.mapEmission, conv_data, a), a);
            }
            rapidjson::Value mk("maps", a);
            princ.AddMember(mk, maps, a);
        }
        rapidjson::Value k("BLEND_shader_principled", a);
        mjson.AddMember(k, princ, a);
    }
    bool anyInv = false;
    for (const BlendMapInventoryEntry &e : inventory) {
        if (e.img != nullptr && !e.typed) {
            anyInv = true;
            break;
        }
    }
    if (anyInv) {
        rapidjson::Value inv(rapidjson::kArrayType);
        for (const BlendMapInventoryEntry &e : inventory) {
            if (e.img == nullptr || e.typed) {
                continue;
            }
            aiString embedName;
            int embedIndex = -1;
            const bool hasFile = BlendEnsureEmbeddedImage(e.img, conv_data, embedName, &embedIndex);
            rapidjson::Value ent(rapidjson::kObjectType);
            if (e.img->name[0] != '\0') {
                BlendJsonAddStringN(ent, a, "image", e.img->name + 2, MaxNameLen - 2);
            }
            if (e.node != nullptr && e.node->name[0] != '\0') {
                BlendJsonAddString(ent, a, "node", e.node->name);
            }
            BlendJsonAddBool(ent, a, "linked", e.linked);
            BlendJsonAddBool(ent, a, "hasEmbed", hasFile && embedIndex >= 0);
            BlendJsonAddBool(ent, a, "usageResolved", false);
            if (hasFile && embedIndex >= 0) {
                char emb[32];
                std::snprintf(emb, sizeof(emb), "*%d", embedIndex);
                BlendJsonAddString(ent, a, "embed", emb);
            } else if (hasFile && embedName.length > 0) {
                BlendJsonAddString(ent, a, "path", embedName.C_Str());
            }
            inv.PushBack(ent, a);
        }
        rapidjson::Value maps(rapidjson::kObjectType);
        {
            rapidjson::Value k("inventory", a);
            maps.AddMember(k, inv, a);
        }
        rapidjson::Value mk("maps", a);
        mjson.AddMember(mk, maps, a);
    }
    if (flat.hasVolumeColor || flat.hasVolumeDensity || flat.hasVolumeDensityDefault ||
            flat.hasVolumeDensityLinked || flat.hasVolumeDensityAttribute || flat.hasVolumeAnisotropy ||
            flat.hasVolumeAbsorptionColor || flat.hasVolumeEmissionColor || flat.hasVolumeEmissionStrength) {
        rapidjson::Value vol(rapidjson::kObjectType);
        BlendJsonAddString(vol, a, "output", "Principled Volume");
        if (flat.hasVolumeColor) {
            BlendJsonAddFloat4(vol, a, "color", flat.volumeColor[0], flat.volumeColor[1],
                    flat.volumeColor[2], flat.volumeColor[3]);
        }
        if (flat.hasVolumeDensity) {
            BlendJsonAddDouble(vol, a, "density", flat.volumeDensity);
        }
        if (flat.hasVolumeDensityLinked) {
            BlendJsonAddBool(vol, a, "densityLinked", true);
        }
        if (flat.hasVolumeDensityDefault) {
            BlendJsonAddDouble(vol, a, "densityDefault", flat.volumeDensityDefault);
        }
        if (flat.hasVolumeDensityAttribute) {
            BlendJsonAddString(vol, a, "densityAttribute", flat.volumeDensityAttribute);
        }
        if (flat.hasVolumeAnisotropy) {
            BlendJsonAddDouble(vol, a, "anisotropy", flat.volumeAnisotropy);
        }
        if (flat.hasVolumeAbsorptionColor) {
            BlendJsonAddFloat4(vol, a, "absorptionColor", flat.volumeAbsorptionColor[0],
                    flat.volumeAbsorptionColor[1], flat.volumeAbsorptionColor[2],
                    flat.volumeAbsorptionColor[3]);
        }
        if (flat.hasVolumeEmissionStrength) {
            BlendJsonAddDouble(vol, a, "emissionStrength", flat.volumeEmissionStrength);
        }
        if (flat.hasVolumeEmissionColor) {
            BlendJsonAddFloat4(vol, a, "emissionColor", flat.volumeEmissionColor[0],
                    flat.volumeEmissionColor[1], flat.volumeEmissionColor[2],
                    flat.volumeEmissionColor[3]);
        }
        rapidjson::Value k("BLEND_shader_volume", a);
        mjson.AddMember(k, vol, a);
    }
    {
        rapidjson::Document net = prebuiltGraph != nullptr ?
                                          BlendBuildShaderNetworkJson(mat, conv_data, *prebuiltGraph) :
                                          BlendBuildShaderNetworkJson(mat, conv_data);
        BlendJsonAddCopied(mjson, a, "BLEND_shader_network", net);
    }
    return mjson;
}

rapidjson::Document BuildBlendCustomDataLayersJson(const Assimp::Blender::Mesh *mesh) {
    using namespace Assimp::Blender;
    rapidjson::Document json = BlendJsonNewObject();
    auto &a = json.GetAllocator();
    BlendJsonAddInt(json, a, "schemaVersion", 1);
    {
        rapidjson::Value source(rapidjson::kObjectType);
        BlendJsonAddString(source, a, "format", "blend");
        BlendJsonAddMember(json, a, "source", std::move(source));
    }
    BlendJsonAddStringN(json, a, "meshName", mesh->id.name + 2, MaxNameLen - 2);
    rapidjson::Value layers(rapidjson::kArrayType);
    auto emitLayers = [&](const CustomData &cd, const char *domain) {
        for (const auto &layer : cd.layers) {
            if (!layer) {
                continue;
            }
            rapidjson::Value o(rapidjson::kObjectType);
            BlendJsonAddString(o, a, "domain", domain);
            BlendJsonAddInt(o, a, "type", layer->type);
            BlendJsonAddString(o, a, "name", layer->name);
            layers.PushBack(o, a);
        }
    };
    emitLayers(mesh->vdata, "vertex");
    emitLayers(mesh->ldata, "loop");
    BlendJsonAddMember(json, a, "customDataLayers", std::move(layers));
    return json;
}

static const char *BlendRigidShapeName(short shape) {
    using R = Assimp::Blender::RigidBodyOb;
    switch (shape) {
    case R::Shape_Box: return "box";
    case R::Shape_Sphere: return "sphere";
    case R::Shape_Capsule: return "capsule";
    case R::Shape_Cylinder: return "cylinder";
    case R::Shape_Cone: return "cone";
    case R::Shape_ConvexH: return "convex";
    case R::Shape_Trimesh: return "trimesh";
    case R::Shape_Compound: return "compound";
    default: return "box";
    }
}

/** Emit one mesh triangle soup into KHR_physics_collider_meshes (Presence only). */
static bool BlendAppendColliderMeshSoup(rapidjson::Value &meshesArr, rapidjson::Document::AllocatorType &a,
        int meshIdx, const char *name, const aiMesh *mesh) {
    if (mesh == nullptr || mesh->mVertices == nullptr || mesh->mNumVertices < 3 ||
            mesh->mFaces == nullptr || mesh->mNumFaces == 0) {
        return false;
    }
    rapidjson::Value positions(rapidjson::kArrayType);
    for (unsigned v = 0; v < mesh->mNumVertices; ++v) {
        const aiVector3D &p = mesh->mVertices[v];
        positions.PushBack(p.x, a);
        positions.PushBack(p.y, a);
        positions.PushBack(p.z, a);
    }
    rapidjson::Value indices(rapidjson::kArrayType);
    bool anyIdx = false;
    for (unsigned f = 0; f < mesh->mNumFaces; ++f) {
        const aiFace &face = mesh->mFaces[f];
        if (face.mNumIndices < 3 || face.mIndices == nullptr) {
            continue;
        }
        for (unsigned k = 1; k + 1 < face.mNumIndices; ++k) {
            indices.PushBack(face.mIndices[0], a);
            indices.PushBack(face.mIndices[k], a);
            indices.PushBack(face.mIndices[k + 1], a);
            anyIdx = true;
        }
    }
    if (!anyIdx) {
        return false;
    }
    rapidjson::Value o(rapidjson::kObjectType);
    BlendJsonAddInt(o, a, "index", meshIdx);
    BlendJsonAddString(o, a, "name", name ? name : "");
    BlendJsonAddMember(o, a, "positions", std::move(positions));
    BlendJsonAddMember(o, a, "indices", std::move(indices));
    meshesArr.PushBack(o, a);
    return true;
}

// Append mesh indices + material bind for fluid/smoke domain/flow visual meshes.
// R5: also Object.mat slot Presence when domain has no visual aiMesh (smoke volume).
static void BlendAppendNodeMeshMaterialBind(rapidjson::Value &obj, rapidjson::Document::AllocatorType &a,
        const aiNode *node, Assimp::Blender::ConversionData &conv,
        const Assimp::Blender::Object *objDna = nullptr) {
    std::vector<unsigned int> mats;
    if (node != nullptr && node->mNumMeshes > 0) {
        rapidjson::Value meshes(rapidjson::kArrayType);
        for (unsigned int i = 0; i < node->mNumMeshes; ++i) {
            meshes.PushBack(node->mMeshes[i], a);
        }
        BlendJsonAddMember(obj, a, "meshes", std::move(meshes));

        mats.reserve(node->mNumMeshes);
        for (unsigned int i = 0; i < node->mNumMeshes; ++i) {
            const unsigned int mi = node->mMeshes[i];
            if (mi >= conv.meshes->size()) {
                continue;
            }
            const aiMesh *mesh = conv.meshes[mi];
            if (mesh == nullptr || mesh->mMaterialIndex == static_cast<unsigned int>(-1)) {
                continue;
            }
            if (std::find(mats.begin(), mats.end(), mesh->mMaterialIndex) == mats.end()) {
                mats.push_back(mesh->mMaterialIndex);
            }
        }
    }
    // Fall back to DNA Object.mat slots (smoke/fluid domain often has no mesh).
    if (mats.empty() && objDna != nullptr && !objDna->mat.empty()) {
        for (size_t si = 0; si < objDna->mat.size(); ++si) {
            const auto &slot = objDna->mat[si];
            if (!slot) {
                continue;
            }
            for (size_t mi = 0; mi < conv.materials_raw.size(); ++mi) {
                if (conv.materials_raw[mi].get() == slot.get()) {
                    mats.push_back(static_cast<unsigned>(mi));
                    break;
                }
            }
        }
    }
    if (mats.empty()) {
        return;
    }
    BlendJsonAddUint(obj, a, "materialIndex", mats[0]);
    if (mats[0] < conv.materials_raw.size() && conv.materials_raw[mats[0]]) {
        BlendJsonAddStringN(obj, a, "materialName", conv.materials_raw[mats[0]]->id.name + 2, MaxNameLen - 2);
    }
    rapidjson::Value materials(rapidjson::kArrayType);
    for (size_t i = 0; i < mats.size(); ++i) {
        rapidjson::Value mo(rapidjson::kObjectType);
        BlendJsonAddUint(mo, a, "index", mats[i]);
        if (mats[i] < conv.materials_raw.size() && conv.materials_raw[mats[i]]) {
            BlendJsonAddStringN(mo, a, "name", conv.materials_raw[mats[i]]->id.name + 2, MaxNameLen - 2);
        }
        materials.PushBack(mo, a);
    }
    BlendJsonAddMember(obj, a, "materials", std::move(materials));
}

static void BlendPushPhysicsInv(std::vector<Assimp::Blender::ConversionData::PhysicsInvNode> &bag,
        const char *name, rapidjson::Document json) {
    Assimp::Blender::ConversionData::PhysicsInvNode entry;
    entry.name = name ? name : "";
    entry.json = std::move(json);
    bag.push_back(std::move(entry));
}

/**
 * DNA PointCache reference as authored (no decoding). `diskCache` + `path` tell the Host whether frames live
 * in external files (`path` is the DNA string, `//` = blend relative); otherwise frames are stored in the
 * .blend (`cachedFramesLen`). Flags are the DNA PTCACHE_* bits.
 */
static void BlendEmitPointCacheRef(rapidjson::Value &settings, rapidjson::Document::AllocatorType &a, const PointCache &pc,
        const Assimp::Blender::ConversionData *conv = nullptr, const char *matrixSpace = nullptr) {
    rapidjson::Value c(rapidjson::kObjectType);
    if (pc.hasFlag) {
        BlendJsonAddInt(c, a, "flag", pc.flag);
        BlendJsonAddBool(c, a, "baked", (pc.flag & (1 << 0)) != 0);
        BlendJsonAddBool(c, a, "outdated", (pc.flag & (1 << 1)) != 0);
        BlendJsonAddBool(c, a, "simulationValid", (pc.flag & (1 << 2)) != 0);
        BlendJsonAddBool(c, a, "diskCache", (pc.flag & (1 << 6)) != 0);
        BlendJsonAddBool(c, a, "framesSkipped", (pc.flag & (1 << 8)) != 0);
        BlendJsonAddBool(c, a, "external", (pc.flag & (1 << 9)) != 0);
        BlendJsonAddBool(c, a, "baking", (pc.flag & (1 << 3)) != 0);
        BlendJsonAddBool(c, a, "readInfo", (pc.flag & (1 << 10)) != 0);
        BlendJsonAddBool(c, a, "ignoreLibpath", (pc.flag & (1 << 11)) != 0);
    }
    if (pc.hasSimframe) {
        BlendJsonAddInt(c, a, "simframe", pc.simframe);
    }
    if (pc.hasLastExact) {
        BlendJsonAddInt(c, a, "lastExact", pc.last_exact);
    }
    if (pc.hasLastValid) {
        BlendJsonAddInt(c, a, "lastValid", pc.last_valid);
    }
    if (pc.hasStartframe) {
        BlendJsonAddInt(c, a, "startframe", pc.startframe);
    }
    if (pc.hasEndframe) {
        BlendJsonAddInt(c, a, "endframe", pc.endframe);
    }
    if (pc.hasStep) {
        BlendJsonAddInt(c, a, "step", pc.step);
    }
    if (pc.hasTotpoint) {
        BlendJsonAddInt(c, a, "totpoint", pc.totpoint);
    }
    if (pc.hasIndex) {
        BlendJsonAddInt(c, a, "index", pc.index);
    }
    if (pc.hasCompression) {
        BlendJsonAddInt(c, a, "compression", pc.compression);
    }
    if (pc.hasName && pc.name[0] != '\0') {
        BlendJsonAddString(c, a, "name", pc.name);
    }
    // R4: DNA path Presence + host-relative resolve (no .bphys decode).
    if (pc.hasPath && pc.path[0] != '\0') {
        BlendJsonAddString(c, a, "pathDna", pc.path);
        BlendJsonAddBool(c, a, "pathBlendRelative", pc.path[0] == '/' && pc.path[1] == '/');
        if (conv != nullptr) {
            const std::string resolved = BlendEmitExternalImagePath(*conv, pc.path);
            BlendJsonAddString(c, a, "path", resolved);
            BlendJsonAddString(c, a, "cachePath", resolved);
        } else {
            BlendJsonAddString(c, a, "path", pc.path);
            BlendJsonAddString(c, a, "cachePath", pc.path);
        }
        BlendJsonAddString(c, a, "cacheKind", "bphys");
    }
    if (pc.hasCachedFramesLen) {
        BlendJsonAddInt(c, a, "cachedFramesLen", pc.cached_frames_len);
    }
    if (pc.hasCachedFrames) {
        rapidjson::Value frames(rapidjson::kArrayType);
        for (int f : pc.cached_frames) {
            frames.PushBack(f, a);
        }
        BlendJsonAddMember(c, a, "cachedFrames", std::move(frames));
    }
    if (pc.prev_name[0] != '\0') {
        BlendJsonAddString(c, a, "prevName", pc.prev_name);
    }
    if (pc.info[0] != '\0') {
        BlendJsonAddString(c, a, "info", pc.info);
    }
    // R5: label Blender solver space (no coordinate invent).
    if (matrixSpace != nullptr && matrixSpace[0] != '\0') {
        BlendJsonAddString(c, a, "matrixSpace", matrixSpace);
    }
    BlendJsonAddMember(settings, a, "pointCache", std::move(c));
}

/** DNA ClothSimSettings / ClothCollSettings Presence (object Cloth modifier or ParticleSystem.clmd). */
/** 0al70: full DNA Settings Presence emitters (blender.git 2.x-5.x). */
static void BlendEmitSPHFluidSettings(rapidjson::Value &o, rapidjson::Document::AllocatorType &a,
        const Assimp::Blender::SPHFluidSettings &s) {
    using Assimp::Blender::BlendJsonAddBool;
    using Assimp::Blender::BlendJsonAddDouble;
    using Assimp::Blender::BlendJsonAddFloat3;
    using Assimp::Blender::BlendJsonAddInt;
    using Assimp::Blender::BlendJsonAddMember;
    using Assimp::Blender::BlendJsonAddString;
    const auto &p = s.present;
    if (p.count("radius") != 0) { BlendJsonAddDouble(o, a, "radius", s.radius); }
    if (p.count("spring_k") != 0) { BlendJsonAddDouble(o, a, "spring_k", s.spring_k); }
    if (p.count("rest_length") != 0) { BlendJsonAddDouble(o, a, "rest_length", s.rest_length); }
    if (p.count("plasticity_constant") != 0) { BlendJsonAddDouble(o, a, "plasticity_constant", s.plasticity_constant); }
    if (p.count("yield_ratio") != 0) { BlendJsonAddDouble(o, a, "yield_ratio", s.yield_ratio); }
    if (p.count("plasticity_balance") != 0) { BlendJsonAddDouble(o, a, "plasticity_balance", s.plasticity_balance); }
    if (p.count("yield_balance") != 0) { BlendJsonAddDouble(o, a, "yield_balance", s.yield_balance); }
    if (p.count("viscosity_omega") != 0) { BlendJsonAddDouble(o, a, "viscosity_omega", s.viscosity_omega); }
    if (p.count("viscosity_beta") != 0) { BlendJsonAddDouble(o, a, "viscosity_beta", s.viscosity_beta); }
    if (p.count("stiffness_k") != 0) { BlendJsonAddDouble(o, a, "stiffness_k", s.stiffness_k); }
    if (p.count("stiffness_knear") != 0) { BlendJsonAddDouble(o, a, "stiffness_knear", s.stiffness_knear); }
    if (p.count("rest_density") != 0) { BlendJsonAddDouble(o, a, "rest_density", s.rest_density); }
    if (p.count("buoyancy") != 0) { BlendJsonAddDouble(o, a, "buoyancy", s.buoyancy); }
    if (p.count("flag") != 0) { BlendJsonAddInt(o, a, "flag", static_cast<int>(s.flag)); }
    if (p.count("spring_frames") != 0) { BlendJsonAddInt(o, a, "spring_frames", static_cast<int>(s.spring_frames)); }
    if (p.count("solver") != 0) { BlendJsonAddInt(o, a, "solver", static_cast<int>(s.solver)); }
}
static void BlendEmitBoidSettings(rapidjson::Value &o, rapidjson::Document::AllocatorType &a,
        const Assimp::Blender::BoidSettings &s) {
    using Assimp::Blender::BlendJsonAddBool;
    using Assimp::Blender::BlendJsonAddDouble;
    using Assimp::Blender::BlendJsonAddFloat3;
    using Assimp::Blender::BlendJsonAddInt;
    using Assimp::Blender::BlendJsonAddMember;
    using Assimp::Blender::BlendJsonAddString;
    const auto &p = s.present;
    if (p.count("options") != 0) { BlendJsonAddInt(o, a, "options", static_cast<int>(s.options)); }
    if (p.count("last_state_id") != 0) { BlendJsonAddInt(o, a, "last_state_id", static_cast<int>(s.last_state_id)); }
    if (p.count("landing_smoothness") != 0) { BlendJsonAddDouble(o, a, "landing_smoothness", s.landing_smoothness); }
    if (p.count("height") != 0) { BlendJsonAddDouble(o, a, "height", s.height); }
    if (p.count("banking") != 0) { BlendJsonAddDouble(o, a, "banking", s.banking); }
    if (p.count("pitch") != 0) { BlendJsonAddDouble(o, a, "pitch", s.pitch); }
    if (p.count("health") != 0) { BlendJsonAddDouble(o, a, "health", s.health); }
    if (p.count("aggression") != 0) { BlendJsonAddDouble(o, a, "aggression", s.aggression); }
    if (p.count("strength") != 0) { BlendJsonAddDouble(o, a, "strength", s.strength); }
    if (p.count("accuracy") != 0) { BlendJsonAddDouble(o, a, "accuracy", s.accuracy); }
    if (p.count("range") != 0) { BlendJsonAddDouble(o, a, "range", s.range); }
    if (p.count("air_min_speed") != 0) { BlendJsonAddDouble(o, a, "air_min_speed", s.air_min_speed); }
    if (p.count("air_max_speed") != 0) { BlendJsonAddDouble(o, a, "air_max_speed", s.air_max_speed); }
    if (p.count("air_max_acc") != 0) { BlendJsonAddDouble(o, a, "air_max_acc", s.air_max_acc); }
    if (p.count("air_max_ave") != 0) { BlendJsonAddDouble(o, a, "air_max_ave", s.air_max_ave); }
    if (p.count("air_personal_space") != 0) { BlendJsonAddDouble(o, a, "air_personal_space", s.air_personal_space); }
    if (p.count("land_jump_speed") != 0) { BlendJsonAddDouble(o, a, "land_jump_speed", s.land_jump_speed); }
    if (p.count("land_max_speed") != 0) { BlendJsonAddDouble(o, a, "land_max_speed", s.land_max_speed); }
    if (p.count("land_max_acc") != 0) { BlendJsonAddDouble(o, a, "land_max_acc", s.land_max_acc); }
    if (p.count("land_max_ave") != 0) { BlendJsonAddDouble(o, a, "land_max_ave", s.land_max_ave); }
    if (p.count("land_personal_space") != 0) { BlendJsonAddDouble(o, a, "land_personal_space", s.land_personal_space); }
    if (p.count("land_stick_force") != 0) { BlendJsonAddDouble(o, a, "land_stick_force", s.land_stick_force); }
}
static void BlendEmitPhysicsSettings(rapidjson::Value &o, rapidjson::Document::AllocatorType &a,
        const Assimp::Blender::PhysicsSettings &s) {
    using Assimp::Blender::BlendJsonAddBool;
    using Assimp::Blender::BlendJsonAddDouble;
    using Assimp::Blender::BlendJsonAddFloat3;
    using Assimp::Blender::BlendJsonAddInt;
    using Assimp::Blender::BlendJsonAddMember;
    using Assimp::Blender::BlendJsonAddString;
    const auto &p = s.present;
    if (p.count("gravity") != 0) { BlendJsonAddFloat3(o, a, "gravity", s.gravity[0], s.gravity[1], s.gravity[2]); }
    if (p.count("flag") != 0) { BlendJsonAddInt(o, a, "flag", static_cast<int>(s.flag)); }
    if (p.count("quick_cache_step") != 0) { BlendJsonAddInt(o, a, "quick_cache_step", static_cast<int>(s.quick_cache_step)); }
}
static void BlendEmitCameraStereoSettings(rapidjson::Value &o, rapidjson::Document::AllocatorType &a,
        const Assimp::Blender::CameraStereoSettings &s) {
    using Assimp::Blender::BlendJsonAddBool;
    using Assimp::Blender::BlendJsonAddDouble;
    using Assimp::Blender::BlendJsonAddFloat3;
    using Assimp::Blender::BlendJsonAddInt;
    using Assimp::Blender::BlendJsonAddMember;
    using Assimp::Blender::BlendJsonAddString;
    const auto &p = s.present;
    if (p.count("interocular_distance") != 0) { BlendJsonAddDouble(o, a, "interocular_distance", s.interocular_distance); }
    if (p.count("convergence_distance") != 0) { BlendJsonAddDouble(o, a, "convergence_distance", s.convergence_distance); }
    if (p.count("convergence_mode") != 0) { BlendJsonAddInt(o, a, "convergence_mode", static_cast<int>(s.convergence_mode)); }
    if (p.count("pivot") != 0) { BlendJsonAddInt(o, a, "pivot", static_cast<int>(s.pivot)); }
    if (p.count("flag") != 0) { BlendJsonAddInt(o, a, "flag", static_cast<int>(s.flag)); }
    if (p.count("pole_merge_angle_from") != 0) { BlendJsonAddDouble(o, a, "pole_merge_angle_from", s.pole_merge_angle_from); }
    if (p.count("pole_merge_angle_to") != 0) { BlendJsonAddDouble(o, a, "pole_merge_angle_to", s.pole_merge_angle_to); }
}
static void BlendEmitColorManagedDisplaySettings(rapidjson::Value &o, rapidjson::Document::AllocatorType &a,
        const Assimp::Blender::ColorManagedDisplaySettings &s) {
    using Assimp::Blender::BlendJsonAddBool;
    using Assimp::Blender::BlendJsonAddDouble;
    using Assimp::Blender::BlendJsonAddFloat3;
    using Assimp::Blender::BlendJsonAddInt;
    using Assimp::Blender::BlendJsonAddMember;
    using Assimp::Blender::BlendJsonAddString;
    const auto &p = s.present;
    if (p.count("display_device") != 0 && s.display_device[0] != '\0') { BlendJsonAddString(o, a, "display_device", s.display_device); }
    if (p.count("emulation") != 0) { BlendJsonAddInt(o, a, "emulation", static_cast<int>(s.emulation)); }
}
static void BlendEmitColorManagedColorspaceSettings(rapidjson::Value &o, rapidjson::Document::AllocatorType &a,
        const Assimp::Blender::ColorManagedColorspaceSettings &s) {
    using Assimp::Blender::BlendJsonAddString;
    const auto &p = s.present;
    if (p.count("name") != 0 && s.name[0] != '\0') {
        BlendJsonAddString(o, a, "name", s.name);
    }
}
static void BlendEmitDynamicPaintBrushSettings(rapidjson::Value &o, rapidjson::Document::AllocatorType &a,
        const Assimp::Blender::DynamicPaintBrushSettings &s) {
    using Assimp::Blender::BlendJsonAddBool;
    using Assimp::Blender::BlendJsonAddDouble;
    using Assimp::Blender::BlendJsonAddFloat3;
    using Assimp::Blender::BlendJsonAddInt;
    using Assimp::Blender::BlendJsonAddMember;
    using Assimp::Blender::BlendJsonAddString;
    const auto &p = s.present;
    if (p.count("flags") != 0) { BlendJsonAddInt(o, a, "flags", static_cast<int>(s.flags)); }
    if (p.count("collision") != 0) { BlendJsonAddInt(o, a, "collision", static_cast<int>(s.collision)); }
    if (p.count("r") != 0) { BlendJsonAddDouble(o, a, "r", s.r); }
    if (p.count("g") != 0) { BlendJsonAddDouble(o, a, "g", s.g); }
    if (p.count("b") != 0) { BlendJsonAddDouble(o, a, "b", s.b); }
    if (p.count("alpha") != 0) { BlendJsonAddDouble(o, a, "alpha", s.alpha); }
    if (p.count("wetness") != 0) { BlendJsonAddDouble(o, a, "wetness", s.wetness); }
    if (p.count("particle_radius") != 0) { BlendJsonAddDouble(o, a, "particle_radius", s.particle_radius); }
    if (p.count("particle_smooth") != 0) { BlendJsonAddDouble(o, a, "particle_smooth", s.particle_smooth); }
    if (p.count("paint_distance") != 0) { BlendJsonAddDouble(o, a, "paint_distance", s.paint_distance); }
    if (p.count("proximity_falloff") != 0) { BlendJsonAddInt(o, a, "proximity_falloff", static_cast<int>(s.proximity_falloff)); }
    if (p.count("wave_type") != 0) { BlendJsonAddInt(o, a, "wave_type", static_cast<int>(s.wave_type)); }
    if (p.count("ray_dir") != 0) { BlendJsonAddInt(o, a, "ray_dir", static_cast<int>(s.ray_dir)); }
    if (p.count("wave_factor") != 0) { BlendJsonAddDouble(o, a, "wave_factor", s.wave_factor); }
    if (p.count("wave_clamp") != 0) { BlendJsonAddDouble(o, a, "wave_clamp", s.wave_clamp); }
    if (p.count("max_velocity") != 0) { BlendJsonAddDouble(o, a, "max_velocity", s.max_velocity); }
    if (p.count("smudge_strength") != 0) { BlendJsonAddDouble(o, a, "smudge_strength", s.smudge_strength); }
    if (p.count("psys") != 0 && !s.psysName.empty()) { BlendJsonAddString(o, a, "psys", s.psysName); }
    auto emitCoba = [&](const char *key, const Assimp::Blender::ColorBand &coba) {
        rapidjson::Value oC(rapidjson::kObjectType);
        BlendJsonAddInt(oC, a, "tot", static_cast<int>(coba.tot));
        BlendJsonAddInt(oC, a, "cur", static_cast<int>(coba.cur));
        BlendJsonAddInt(oC, a, "ipotype", static_cast<int>(coba.ipotype));
        BlendJsonAddInt(oC, a, "ipotype_hue", static_cast<int>(coba.ipotype_hue));
        BlendJsonAddInt(oC, a, "color_mode", static_cast<int>(coba.color_mode));
        const int tot = std::max(0, std::min(static_cast<int>(coba.tot), 32));
        rapidjson::Value data(rapidjson::kArrayType);
        for (int i = 0; i < tot; ++i) {
            const auto &e = coba.data[i];
            rapidjson::Value ent(rapidjson::kObjectType);
            BlendJsonAddDouble(ent, a, "r", e.r);
            BlendJsonAddDouble(ent, a, "g", e.g);
            BlendJsonAddDouble(ent, a, "b", e.b);
            BlendJsonAddDouble(ent, a, "a", e.a);
            BlendJsonAddDouble(ent, a, "pos", e.pos);
            data.PushBack(ent, a);
        }
        BlendJsonAddMember(oC, a, "data", std::move(data));
        BlendJsonAddMember(o, a, key, std::move(oC));
    };
    if (p.count("paint_ramp") != 0 && s.paint_ramp) {
        emitCoba("paint_ramp", *s.paint_ramp);
    }
    if (p.count("vel_ramp") != 0 && s.vel_ramp) {
        emitCoba("vel_ramp", *s.vel_ramp);
    }
}
static void BlendEmitDynamicPaintSurface(rapidjson::Value &o, rapidjson::Document::AllocatorType &a,
        const Assimp::Blender::DynamicPaintSurface &s) {
    using Assimp::Blender::BlendJsonAddDouble;
    using Assimp::Blender::BlendJsonAddFloat4;
    using Assimp::Blender::BlendJsonAddInt;
    using Assimp::Blender::BlendJsonAddMember;
    using Assimp::Blender::BlendJsonAddString;
    const auto &p = s.present;
    if (p.count("name") != 0 && s.name[0] != '\0') { BlendJsonAddString(o, a, "name", s.name); }
    if (p.count("format") != 0) { BlendJsonAddInt(o, a, "format", static_cast<int>(s.format)); }
    if (p.count("type") != 0) { BlendJsonAddInt(o, a, "type", static_cast<int>(s.type)); }
    if (p.count("disp_type") != 0) { BlendJsonAddInt(o, a, "disp_type", static_cast<int>(s.disp_type)); }
    if (p.count("image_fileformat") != 0) { BlendJsonAddInt(o, a, "image_fileformat", static_cast<int>(s.image_fileformat)); }
    if (p.count("effect_ui") != 0) { BlendJsonAddInt(o, a, "effect_ui", static_cast<int>(s.effect_ui)); }
    if (p.count("init_color_type") != 0) { BlendJsonAddInt(o, a, "init_color_type", static_cast<int>(s.init_color_type)); }
    if (p.count("flags") != 0) { BlendJsonAddInt(o, a, "flags", s.flags); }
    if (p.count("effect") != 0) { BlendJsonAddInt(o, a, "effect", s.effect); }
    if (p.count("image_resolution") != 0) { BlendJsonAddInt(o, a, "image_resolution", s.image_resolution); }
    if (p.count("substeps") != 0) { BlendJsonAddInt(o, a, "substeps", s.substeps); }
    if (p.count("start_frame") != 0) { BlendJsonAddInt(o, a, "start_frame", s.start_frame); }
    if (p.count("end_frame") != 0) { BlendJsonAddInt(o, a, "end_frame", s.end_frame); }
    if (p.count("init_color") != 0) {
        BlendJsonAddFloat4(o, a, "init_color", s.init_color[0], s.init_color[1], s.init_color[2], s.init_color[3]);
    }
    if (p.count("init_layername") != 0 && s.init_layername[0] != '\0') { BlendJsonAddString(o, a, "init_layername", s.init_layername); }
    if (p.count("dry_speed") != 0) { BlendJsonAddInt(o, a, "dry_speed", s.dry_speed); }
    if (p.count("diss_speed") != 0) { BlendJsonAddInt(o, a, "diss_speed", s.diss_speed); }
    if (p.count("color_dry_threshold") != 0) { BlendJsonAddDouble(o, a, "color_dry_threshold", s.color_dry_threshold); }
    if (p.count("depth_clamp") != 0) { BlendJsonAddDouble(o, a, "depth_clamp", s.depth_clamp); }
    if (p.count("disp_factor") != 0) { BlendJsonAddDouble(o, a, "disp_factor", s.disp_factor); }
    if (p.count("spread_speed") != 0) { BlendJsonAddDouble(o, a, "spread_speed", s.spread_speed); }
    if (p.count("color_spread_speed") != 0) { BlendJsonAddDouble(o, a, "color_spread_speed", s.color_spread_speed); }
    if (p.count("shrink_speed") != 0) { BlendJsonAddDouble(o, a, "shrink_speed", s.shrink_speed); }
    if (p.count("drip_vel") != 0) { BlendJsonAddDouble(o, a, "drip_vel", s.drip_vel); }
    if (p.count("drip_acc") != 0) { BlendJsonAddDouble(o, a, "drip_acc", s.drip_acc); }
    if (p.count("influence_scale") != 0) { BlendJsonAddDouble(o, a, "influence_scale", s.influence_scale); }
    if (p.count("radius_scale") != 0) { BlendJsonAddDouble(o, a, "radius_scale", s.radius_scale); }
    if (p.count("wave_damping") != 0) { BlendJsonAddDouble(o, a, "wave_damping", s.wave_damping); }
    if (p.count("wave_speed") != 0) { BlendJsonAddDouble(o, a, "wave_speed", s.wave_speed); }
    if (p.count("wave_timescale") != 0) { BlendJsonAddDouble(o, a, "wave_timescale", s.wave_timescale); }
    if (p.count("wave_spring") != 0) { BlendJsonAddDouble(o, a, "wave_spring", s.wave_spring); }
    if (p.count("wave_smoothness") != 0) { BlendJsonAddDouble(o, a, "wave_smoothness", s.wave_smoothness); }
    if (p.count("uvlayer_name") != 0 && s.uvlayer_name[0] != '\0') { BlendJsonAddString(o, a, "uvlayer_name", s.uvlayer_name); }
    if (p.count("image_output_path") != 0 && s.image_output_path[0] != '\0') { BlendJsonAddString(o, a, "image_output_path", s.image_output_path); }
    if (p.count("output_name") != 0 && s.output_name[0] != '\0') { BlendJsonAddString(o, a, "output_name", s.output_name); }
    if (p.count("output_name2") != 0 && s.output_name2[0] != '\0') { BlendJsonAddString(o, a, "output_name2", s.output_name2); }
    if (p.count("brush_group") != 0 && !s.brushGroupName.empty()) { BlendJsonAddString(o, a, "brush_group", s.brushGroupName); }
    if (s.pointcache) {
        BlendEmitPointCacheRef(o, a, *s.pointcache, nullptr, nullptr);
    }
}
static void BlendEmitDynamicPaintCanvasSettings(rapidjson::Value &o, rapidjson::Document::AllocatorType &a,
        const Assimp::Blender::DynamicPaintCanvasSettings &s) {
    using Assimp::Blender::BlendJsonAddBool;
    using Assimp::Blender::BlendJsonAddDouble;
    using Assimp::Blender::BlendJsonAddFloat3;
    using Assimp::Blender::BlendJsonAddInt;
    using Assimp::Blender::BlendJsonAddMember;
    using Assimp::Blender::BlendJsonAddString;
    const auto &p = s.present;
    if (p.count("active_sur") != 0) { BlendJsonAddInt(o, a, "active_sur", static_cast<int>(s.active_sur)); }
    if (p.count("flags") != 0) { BlendJsonAddInt(o, a, "flags", static_cast<int>(s.flags)); }
    if (p.count("error") != 0 && s.error[0] != '\0') { BlendJsonAddString(o, a, "error", s.error); }
    if (p.count("surfaces") != 0) {
        rapidjson::Value arr(rapidjson::kArrayType);
        for (const auto &surf : s.surfaces) {
            rapidjson::Value one(rapidjson::kObjectType);
            BlendEmitDynamicPaintSurface(one, a, surf);
            arr.PushBack(one, a);
        }
        BlendJsonAddMember(o, a, "surfaces", std::move(arr));
    }
}
static void BlendEmitFluidDomainSettings(rapidjson::Value &o, rapidjson::Document::AllocatorType &a,
        const Assimp::Blender::FluidDomainSettings &s) {
    if (s.present.count("cache_directory") != 0 && s.cache_directory[0] != '\0') { Assimp::Blender::BlendJsonAddString(o, a, "cache_directory", s.cache_directory); }
    if (s.present.count("cache_id") != 0 && s.cache_id[0] != '\0') { Assimp::Blender::BlendJsonAddString(o, a, "cache_id", s.cache_id); }
    if (s.present.count("error") != 0 && s.error[0] != '\0') { Assimp::Blender::BlendJsonAddString(o, a, "error", s.error); }
    using Assimp::Blender::BlendJsonAddBool;
    using Assimp::Blender::BlendJsonAddDouble;
    using Assimp::Blender::BlendJsonAddFloat3;
    using Assimp::Blender::BlendJsonAddInt;
    using Assimp::Blender::BlendJsonAddMember;
    using Assimp::Blender::BlendJsonAddString;
    const auto &p = s.present;
    if (p.count("p0") != 0) { BlendJsonAddFloat3(o, a, "p0", s.p0[0], s.p0[1], s.p0[2]); }
    if (p.count("p1") != 0) { BlendJsonAddFloat3(o, a, "p1", s.p1[0], s.p1[1], s.p1[2]); }
    if (p.count("dp0") != 0) { BlendJsonAddFloat3(o, a, "dp0", s.dp0[0], s.dp0[1], s.dp0[2]); }
    if (p.count("cell_size") != 0) { BlendJsonAddFloat3(o, a, "cell_size", s.cell_size[0], s.cell_size[1], s.cell_size[2]); }
    if (p.count("global_size") != 0) { BlendJsonAddFloat3(o, a, "global_size", s.global_size[0], s.global_size[1], s.global_size[2]); }
    if (p.count("prev_loc") != 0) { BlendJsonAddFloat3(o, a, "prev_loc", s.prev_loc[0], s.prev_loc[1], s.prev_loc[2]); }
    if (p.count("shift") != 0) {
        rapidjson::Value arr(rapidjson::kArrayType);
        for (int i = 0; i < 3; ++i) {
            arr.PushBack(s.shift[i], a);
        }
        BlendJsonAddMember(o, a, "shift", std::move(arr));
    }
    if (p.count("shift_f") != 0) { BlendJsonAddFloat3(o, a, "shift_f", s.shift_f[0], s.shift_f[1], s.shift_f[2]); }
    if (p.count("obj_shift_f") != 0) { BlendJsonAddFloat3(o, a, "obj_shift_f", s.obj_shift_f[0], s.obj_shift_f[1], s.obj_shift_f[2]); }
    if (p.count("imat") != 0) {
        rapidjson::Value mat(rapidjson::kArrayType);
        for (int r = 0; r < 4; ++r) {
            rapidjson::Value row(rapidjson::kArrayType);
            for (int c = 0; c < 4; ++c) row.PushBack(s.imat[r][c], a);
            mat.PushBack(row, a);
        }
        BlendJsonAddMember(o, a, "imat", std::move(mat));
    }
    if (p.count("obmat") != 0) {
        rapidjson::Value mat(rapidjson::kArrayType);
        for (int r = 0; r < 4; ++r) {
            rapidjson::Value row(rapidjson::kArrayType);
            for (int c = 0; c < 4; ++c) row.PushBack(s.obmat[r][c], a);
            mat.PushBack(row, a);
        }
        BlendJsonAddMember(o, a, "obmat", std::move(mat));
    }
    if (p.count("fluidmat") != 0) {
        rapidjson::Value mat(rapidjson::kArrayType);
        for (int r = 0; r < 4; ++r) {
            rapidjson::Value row(rapidjson::kArrayType);
            for (int c = 0; c < 4; ++c) row.PushBack(s.fluidmat[r][c], a);
            mat.PushBack(row, a);
        }
        BlendJsonAddMember(o, a, "fluidmat", std::move(mat));
    }
    if (p.count("fluidmat_wt") != 0) {
        rapidjson::Value mat(rapidjson::kArrayType);
        for (int r = 0; r < 4; ++r) {
            rapidjson::Value row(rapidjson::kArrayType);
            for (int c = 0; c < 4; ++c) row.PushBack(s.fluidmat_wt[r][c], a);
            mat.PushBack(row, a);
        }
        BlendJsonAddMember(o, a, "fluidmat_wt", std::move(mat));
    }
    if (p.count("base_res") != 0) {
        rapidjson::Value arr(rapidjson::kArrayType);
        for (int i = 0; i < 3; ++i) {
            arr.PushBack(s.base_res[i], a);
        }
        BlendJsonAddMember(o, a, "base_res", std::move(arr));
    }
    if (p.count("res_min") != 0) {
        rapidjson::Value arr(rapidjson::kArrayType);
        for (int i = 0; i < 3; ++i) {
            arr.PushBack(s.res_min[i], a);
        }
        BlendJsonAddMember(o, a, "res_min", std::move(arr));
    }
    if (p.count("res_max") != 0) {
        rapidjson::Value arr(rapidjson::kArrayType);
        for (int i = 0; i < 3; ++i) {
            arr.PushBack(s.res_max[i], a);
        }
        BlendJsonAddMember(o, a, "res_max", std::move(arr));
    }
    if (p.count("res") != 0) {
        rapidjson::Value arr(rapidjson::kArrayType);
        for (int i = 0; i < 3; ++i) {
            arr.PushBack(s.res[i], a);
        }
        BlendJsonAddMember(o, a, "res", std::move(arr));
    }
    if (p.count("total_cells") != 0) { BlendJsonAddInt(o, a, "total_cells", static_cast<int>(s.total_cells)); }
    if (p.count("dx") != 0) { BlendJsonAddDouble(o, a, "dx", s.dx); }
    if (p.count("scale") != 0) { BlendJsonAddDouble(o, a, "scale", s.scale); }
    if (p.count("boundary_width") != 0) { BlendJsonAddInt(o, a, "boundary_width", static_cast<int>(s.boundary_width)); }
    if (p.count("gravity_final") != 0) { BlendJsonAddFloat3(o, a, "gravity_final", s.gravity_final[0], s.gravity_final[1], s.gravity_final[2]); }
    if (p.count("adapt_margin") != 0) { BlendJsonAddInt(o, a, "adapt_margin", static_cast<int>(s.adapt_margin)); }
    if (p.count("adapt_res") != 0) { BlendJsonAddInt(o, a, "adapt_res", static_cast<int>(s.adapt_res)); }
    if (p.count("adapt_threshold") != 0) { BlendJsonAddDouble(o, a, "adapt_threshold", s.adapt_threshold); }
    if (p.count("maxres") != 0) { BlendJsonAddInt(o, a, "maxres", static_cast<int>(s.maxres)); }
    if (p.count("solver_res") != 0) { BlendJsonAddInt(o, a, "solver_res", static_cast<int>(s.solver_res)); }
    if (p.count("border_collisions") != 0) { BlendJsonAddInt(o, a, "border_collisions", static_cast<int>(s.border_collisions)); }
    if (p.count("flags") != 0) { BlendJsonAddInt(o, a, "flags", static_cast<int>(s.flags)); }
    if (p.count("gravity") != 0) { BlendJsonAddFloat3(o, a, "gravity", s.gravity[0], s.gravity[1], s.gravity[2]); }
    if (p.count("active_fields") != 0) { BlendJsonAddInt(o, a, "active_fields", static_cast<int>(s.active_fields)); }
    if (p.count("type") != 0) { BlendJsonAddInt(o, a, "type", static_cast<int>(s.type)); }
    if (p.count("alpha") != 0) { BlendJsonAddDouble(o, a, "alpha", s.alpha); }
    if (p.count("beta") != 0) { BlendJsonAddDouble(o, a, "beta", s.beta); }
    if (p.count("diss_speed") != 0) { BlendJsonAddInt(o, a, "diss_speed", static_cast<int>(s.diss_speed)); }
    if (p.count("vorticity") != 0) { BlendJsonAddDouble(o, a, "vorticity", s.vorticity); }
    if (p.count("active_color") != 0) { BlendJsonAddFloat3(o, a, "active_color", s.active_color[0], s.active_color[1], s.active_color[2]); }
    if (p.count("highres_sampling") != 0) { BlendJsonAddInt(o, a, "highres_sampling", static_cast<int>(s.highres_sampling)); }
    if (p.count("burning_rate") != 0) { BlendJsonAddDouble(o, a, "burning_rate", s.burning_rate); }
    if (p.count("flame_smoke") != 0) { BlendJsonAddDouble(o, a, "flame_smoke", s.flame_smoke); }
    if (p.count("flame_vorticity") != 0) { BlendJsonAddDouble(o, a, "flame_vorticity", s.flame_vorticity); }
    if (p.count("flame_ignition") != 0) { BlendJsonAddDouble(o, a, "flame_ignition", s.flame_ignition); }
    if (p.count("flame_max_temp") != 0) { BlendJsonAddDouble(o, a, "flame_max_temp", s.flame_max_temp); }
    if (p.count("flame_smoke_color") != 0) { BlendJsonAddFloat3(o, a, "flame_smoke_color", s.flame_smoke_color[0], s.flame_smoke_color[1], s.flame_smoke_color[2]); }
    if (p.count("noise_strength") != 0) { BlendJsonAddDouble(o, a, "noise_strength", s.noise_strength); }
    if (p.count("noise_pos_scale") != 0) { BlendJsonAddDouble(o, a, "noise_pos_scale", s.noise_pos_scale); }
    if (p.count("noise_time_anim") != 0) { BlendJsonAddDouble(o, a, "noise_time_anim", s.noise_time_anim); }
    if (p.count("res_noise") != 0) {
        rapidjson::Value arr(rapidjson::kArrayType);
        for (int i = 0; i < 3; ++i) {
            arr.PushBack(s.res_noise[i], a);
        }
        BlendJsonAddMember(o, a, "res_noise", std::move(arr));
    }
    if (p.count("noise_scale") != 0) { BlendJsonAddInt(o, a, "noise_scale", static_cast<int>(s.noise_scale)); }
    if (p.count("particle_randomness") != 0) { BlendJsonAddDouble(o, a, "particle_randomness", s.particle_randomness); }
    if (p.count("particle_number") != 0) { BlendJsonAddInt(o, a, "particle_number", static_cast<int>(s.particle_number)); }
    if (p.count("particle_minimum") != 0) { BlendJsonAddInt(o, a, "particle_minimum", static_cast<int>(s.particle_minimum)); }
    if (p.count("particle_maximum") != 0) { BlendJsonAddInt(o, a, "particle_maximum", static_cast<int>(s.particle_maximum)); }
    if (p.count("particle_radius") != 0) { BlendJsonAddDouble(o, a, "particle_radius", s.particle_radius); }
    if (p.count("particle_band_width") != 0) { BlendJsonAddDouble(o, a, "particle_band_width", s.particle_band_width); }
    if (p.count("fractions_threshold") != 0) { BlendJsonAddDouble(o, a, "fractions_threshold", s.fractions_threshold); }
    if (p.count("fractions_distance") != 0) { BlendJsonAddDouble(o, a, "fractions_distance", s.fractions_distance); }
    if (p.count("flip_ratio") != 0) { BlendJsonAddDouble(o, a, "flip_ratio", s.flip_ratio); }
    if (p.count("sys_particle_maximum") != 0) { BlendJsonAddInt(o, a, "sys_particle_maximum", static_cast<int>(s.sys_particle_maximum)); }
    if (p.count("simulation_method") != 0) { BlendJsonAddInt(o, a, "simulation_method", static_cast<int>(s.simulation_method)); }
    if (p.count("viscosity_value") != 0) { BlendJsonAddDouble(o, a, "viscosity_value", s.viscosity_value); }
    if (p.count("surface_tension") != 0) { BlendJsonAddDouble(o, a, "surface_tension", s.surface_tension); }
    if (p.count("viscosity_base") != 0) { BlendJsonAddDouble(o, a, "viscosity_base", s.viscosity_base); }
    if (p.count("viscosity_exponent") != 0) { BlendJsonAddInt(o, a, "viscosity_exponent", static_cast<int>(s.viscosity_exponent)); }
    if (p.count("mesh_concave_upper") != 0) { BlendJsonAddDouble(o, a, "mesh_concave_upper", s.mesh_concave_upper); }
    if (p.count("mesh_concave_lower") != 0) { BlendJsonAddDouble(o, a, "mesh_concave_lower", s.mesh_concave_lower); }
    if (p.count("mesh_particle_radius") != 0) { BlendJsonAddDouble(o, a, "mesh_particle_radius", s.mesh_particle_radius); }
    if (p.count("mesh_smoothen_pos") != 0) { BlendJsonAddInt(o, a, "mesh_smoothen_pos", static_cast<int>(s.mesh_smoothen_pos)); }
    if (p.count("mesh_smoothen_neg") != 0) { BlendJsonAddInt(o, a, "mesh_smoothen_neg", static_cast<int>(s.mesh_smoothen_neg)); }
    if (p.count("mesh_scale") != 0) { BlendJsonAddInt(o, a, "mesh_scale", static_cast<int>(s.mesh_scale)); }
    if (p.count("mesh_generator") != 0) { BlendJsonAddInt(o, a, "mesh_generator", static_cast<int>(s.mesh_generator)); }
    if (p.count("particle_type") != 0) { BlendJsonAddInt(o, a, "particle_type", static_cast<int>(s.particle_type)); }
    if (p.count("particle_scale") != 0) { BlendJsonAddInt(o, a, "particle_scale", static_cast<int>(s.particle_scale)); }
    if (p.count("sndparticle_tau_min_wc") != 0) { BlendJsonAddDouble(o, a, "sndparticle_tau_min_wc", s.sndparticle_tau_min_wc); }
    if (p.count("sndparticle_tau_max_wc") != 0) { BlendJsonAddDouble(o, a, "sndparticle_tau_max_wc", s.sndparticle_tau_max_wc); }
    if (p.count("sndparticle_tau_min_ta") != 0) { BlendJsonAddDouble(o, a, "sndparticle_tau_min_ta", s.sndparticle_tau_min_ta); }
    if (p.count("sndparticle_tau_max_ta") != 0) { BlendJsonAddDouble(o, a, "sndparticle_tau_max_ta", s.sndparticle_tau_max_ta); }
    if (p.count("sndparticle_tau_min_k") != 0) { BlendJsonAddDouble(o, a, "sndparticle_tau_min_k", s.sndparticle_tau_min_k); }
    if (p.count("sndparticle_tau_max_k") != 0) { BlendJsonAddDouble(o, a, "sndparticle_tau_max_k", s.sndparticle_tau_max_k); }
    if (p.count("sndparticle_k_wc") != 0) { BlendJsonAddInt(o, a, "sndparticle_k_wc", static_cast<int>(s.sndparticle_k_wc)); }
    if (p.count("sndparticle_k_ta") != 0) { BlendJsonAddInt(o, a, "sndparticle_k_ta", static_cast<int>(s.sndparticle_k_ta)); }
    if (p.count("sndparticle_k_b") != 0) { BlendJsonAddDouble(o, a, "sndparticle_k_b", s.sndparticle_k_b); }
    if (p.count("sndparticle_k_d") != 0) { BlendJsonAddDouble(o, a, "sndparticle_k_d", s.sndparticle_k_d); }
    if (p.count("sndparticle_l_min") != 0) { BlendJsonAddDouble(o, a, "sndparticle_l_min", s.sndparticle_l_min); }
    if (p.count("sndparticle_l_max") != 0) { BlendJsonAddDouble(o, a, "sndparticle_l_max", s.sndparticle_l_max); }
    if (p.count("sndparticle_potential_radius") != 0) { BlendJsonAddInt(o, a, "sndparticle_potential_radius", static_cast<int>(s.sndparticle_potential_radius)); }
    if (p.count("sndparticle_update_radius") != 0) { BlendJsonAddInt(o, a, "sndparticle_update_radius", static_cast<int>(s.sndparticle_update_radius)); }
    if (p.count("sndparticle_boundary") != 0) { BlendJsonAddInt(o, a, "sndparticle_boundary", static_cast<int>(s.sndparticle_boundary)); }
    if (p.count("sndparticle_combined_export") != 0) { BlendJsonAddInt(o, a, "sndparticle_combined_export", static_cast<int>(s.sndparticle_combined_export)); }
    if (p.count("guide_alpha") != 0) { BlendJsonAddDouble(o, a, "guide_alpha", s.guide_alpha); }
    if (p.count("guide_beta") != 0) { BlendJsonAddInt(o, a, "guide_beta", static_cast<int>(s.guide_beta)); }
    if (p.count("guide_vel_factor") != 0) { BlendJsonAddDouble(o, a, "guide_vel_factor", s.guide_vel_factor); }
    if (p.count("guide_res") != 0) {
        rapidjson::Value arr(rapidjson::kArrayType);
        for (int i = 0; i < 3; ++i) {
            arr.PushBack(s.guide_res[i], a);
        }
        BlendJsonAddMember(o, a, "guide_res", std::move(arr));
    }
    if (p.count("guide_source") != 0) { BlendJsonAddInt(o, a, "guide_source", static_cast<int>(s.guide_source)); }
    if (p.count("cache_frame_start") != 0) { BlendJsonAddInt(o, a, "cache_frame_start", static_cast<int>(s.cache_frame_start)); }
    if (p.count("cache_frame_end") != 0) { BlendJsonAddInt(o, a, "cache_frame_end", static_cast<int>(s.cache_frame_end)); }
    if (p.count("cache_frame_pause_data") != 0) { BlendJsonAddInt(o, a, "cache_frame_pause_data", static_cast<int>(s.cache_frame_pause_data)); }
    if (p.count("cache_frame_pause_noise") != 0) { BlendJsonAddInt(o, a, "cache_frame_pause_noise", static_cast<int>(s.cache_frame_pause_noise)); }
    if (p.count("cache_frame_pause_mesh") != 0) { BlendJsonAddInt(o, a, "cache_frame_pause_mesh", static_cast<int>(s.cache_frame_pause_mesh)); }
    if (p.count("cache_frame_pause_particles") != 0) { BlendJsonAddInt(o, a, "cache_frame_pause_particles", static_cast<int>(s.cache_frame_pause_particles)); }
    if (p.count("cache_frame_pause_guide") != 0) { BlendJsonAddInt(o, a, "cache_frame_pause_guide", static_cast<int>(s.cache_frame_pause_guide)); }
    if (p.count("cache_frame_offset") != 0) { BlendJsonAddInt(o, a, "cache_frame_offset", static_cast<int>(s.cache_frame_offset)); }
    if (p.count("cache_flag") != 0) { BlendJsonAddInt(o, a, "cache_flag", static_cast<int>(s.cache_flag)); }
    if (p.count("cache_mesh_format") != 0) { BlendJsonAddInt(o, a, "cache_mesh_format", static_cast<int>(s.cache_mesh_format)); }
    if (p.count("cache_data_format") != 0) { BlendJsonAddInt(o, a, "cache_data_format", static_cast<int>(s.cache_data_format)); }
    if (p.count("cache_particle_format") != 0) { BlendJsonAddInt(o, a, "cache_particle_format", static_cast<int>(s.cache_particle_format)); }
    if (p.count("cache_noise_format") != 0) { BlendJsonAddInt(o, a, "cache_noise_format", static_cast<int>(s.cache_noise_format)); }
    if (p.count("error") != 0 && s.error[0] != '\0') { BlendJsonAddString(o, a, "error", s.error); }
    if (p.count("cache_type") != 0) { BlendJsonAddInt(o, a, "cache_type", static_cast<int>(s.cache_type)); }
    if (p.count("cache_id") != 0 && s.cache_id[0] != '\0') { BlendJsonAddString(o, a, "cache_id", s.cache_id); }
    if (p.count("dt") != 0) { BlendJsonAddDouble(o, a, "dt", s.dt); }
    if (p.count("time_total") != 0) { BlendJsonAddDouble(o, a, "time_total", s.time_total); }
    if (p.count("time_per_frame") != 0) { BlendJsonAddDouble(o, a, "time_per_frame", s.time_per_frame); }
    if (p.count("frame_length") != 0) { BlendJsonAddDouble(o, a, "frame_length", s.frame_length); }
    if (p.count("time_scale") != 0) { BlendJsonAddDouble(o, a, "time_scale", s.time_scale); }
    if (p.count("cfl_condition") != 0) { BlendJsonAddDouble(o, a, "cfl_condition", s.cfl_condition); }
    if (p.count("timesteps_minimum") != 0) { BlendJsonAddInt(o, a, "timesteps_minimum", static_cast<int>(s.timesteps_minimum)); }
    if (p.count("timesteps_maximum") != 0) { BlendJsonAddInt(o, a, "timesteps_maximum", static_cast<int>(s.timesteps_maximum)); }
    if (p.count("slice_per_voxel") != 0) { BlendJsonAddDouble(o, a, "slice_per_voxel", s.slice_per_voxel); }
    if (p.count("slice_depth") != 0) { BlendJsonAddDouble(o, a, "slice_depth", s.slice_depth); }
    if (p.count("display_thickness") != 0) { BlendJsonAddDouble(o, a, "display_thickness", s.display_thickness); }
    if (p.count("grid_scale") != 0) { BlendJsonAddDouble(o, a, "grid_scale", s.grid_scale); }
    if (p.count("vector_scale") != 0) { BlendJsonAddDouble(o, a, "vector_scale", s.vector_scale); }
    if (p.count("gridlines_lower_bound") != 0) { BlendJsonAddDouble(o, a, "gridlines_lower_bound", s.gridlines_lower_bound); }
    if (p.count("gridlines_upper_bound") != 0) { BlendJsonAddDouble(o, a, "gridlines_upper_bound", s.gridlines_upper_bound); }
    if (p.count("gridlines_range_color") != 0) {
        rapidjson::Value arr(rapidjson::kArrayType);
        for (int i = 0; i < 4; ++i) {
            arr.PushBack(s.gridlines_range_color[i], a);
        }
        BlendJsonAddMember(o, a, "gridlines_range_color", std::move(arr));
    }
    if (p.count("axis_slice_method") != 0) { BlendJsonAddInt(o, a, "axis_slice_method", static_cast<int>(s.axis_slice_method)); }
    if (p.count("slice_axis") != 0) { BlendJsonAddInt(o, a, "slice_axis", static_cast<int>(s.slice_axis)); }
    if (p.count("show_gridlines") != 0) { BlendJsonAddInt(o, a, "show_gridlines", static_cast<int>(s.show_gridlines)); }
    if (p.count("draw_velocity") != 0) { BlendJsonAddInt(o, a, "draw_velocity", static_cast<int>(s.draw_velocity)); }
    if (p.count("vector_draw_type") != 0) { BlendJsonAddInt(o, a, "vector_draw_type", static_cast<int>(s.vector_draw_type)); }
    if (p.count("vector_field") != 0) { BlendJsonAddInt(o, a, "vector_field", static_cast<int>(s.vector_field)); }
    if (p.count("vector_scale_with_magnitude") != 0) { BlendJsonAddInt(o, a, "vector_scale_with_magnitude", static_cast<int>(s.vector_scale_with_magnitude)); }
    if (p.count("vector_draw_mac_components") != 0) { BlendJsonAddInt(o, a, "vector_draw_mac_components", static_cast<int>(s.vector_draw_mac_components)); }
    if (p.count("use_coba") != 0) { BlendJsonAddInt(o, a, "use_coba", static_cast<int>(s.use_coba)); }
    if (p.count("coba_field") != 0) { BlendJsonAddInt(o, a, "coba_field", static_cast<int>(s.coba_field)); }
    if (p.count("interp_method") != 0) { BlendJsonAddInt(o, a, "interp_method", static_cast<int>(s.interp_method)); }
    if (p.count("gridlines_color_field") != 0) { BlendJsonAddInt(o, a, "gridlines_color_field", static_cast<int>(s.gridlines_color_field)); }
    if (p.count("gridlines_cell_filter") != 0) { BlendJsonAddInt(o, a, "gridlines_cell_filter", static_cast<int>(s.gridlines_cell_filter)); }
    if (p.count("velocity_scale") != 0) { BlendJsonAddDouble(o, a, "velocity_scale", s.velocity_scale); }
    if (p.count("openvdb_compression") != 0) { BlendJsonAddInt(o, a, "openvdb_compression", static_cast<int>(s.openvdb_compression)); }
    if (p.count("clipping") != 0) { BlendJsonAddDouble(o, a, "clipping", s.clipping); }
    if (p.count("openvdb_data_depth") != 0) { BlendJsonAddInt(o, a, "openvdb_data_depth", static_cast<int>(s.openvdb_data_depth)); }
    if (p.count("viewsettings") != 0) { BlendJsonAddInt(o, a, "viewsettings", static_cast<int>(s.viewsettings)); }
    if (p.count("cache_comp") != 0) { BlendJsonAddInt(o, a, "cache_comp", static_cast<int>(s.cache_comp)); }
    if (p.count("cache_high_comp") != 0) { BlendJsonAddInt(o, a, "cache_high_comp", static_cast<int>(s.cache_high_comp)); }
    if (p.count("cache_file_format") != 0) { BlendJsonAddInt(o, a, "cache_file_format", static_cast<int>(s.cache_file_format)); }
}
static void BlendEmitFluidFlowSettings(rapidjson::Value &o, rapidjson::Document::AllocatorType &a,
        const Assimp::Blender::FluidFlowSettings &s) {
    if (s.present.count("uvlayer_name") != 0 && s.uvlayer_name[0] != '\0') { Assimp::Blender::BlendJsonAddString(o, a, "uvlayer_name", s.uvlayer_name); }
    using Assimp::Blender::BlendJsonAddBool;
    using Assimp::Blender::BlendJsonAddDouble;
    using Assimp::Blender::BlendJsonAddFloat3;
    using Assimp::Blender::BlendJsonAddInt;
    using Assimp::Blender::BlendJsonAddMember;
    using Assimp::Blender::BlendJsonAddString;
    const auto &p = s.present;
    if (p.count("numverts") != 0) { BlendJsonAddInt(o, a, "numverts", static_cast<int>(s.numverts)); }
    if (p.count("vel_multi") != 0) { BlendJsonAddDouble(o, a, "vel_multi", s.vel_multi); }
    if (p.count("vel_normal") != 0) { BlendJsonAddDouble(o, a, "vel_normal", s.vel_normal); }
    if (p.count("vel_random") != 0) { BlendJsonAddDouble(o, a, "vel_random", s.vel_random); }
    if (p.count("vel_coord") != 0) { BlendJsonAddFloat3(o, a, "vel_coord", s.vel_coord[0], s.vel_coord[1], s.vel_coord[2]); }
    if (p.count("density") != 0) { BlendJsonAddDouble(o, a, "density", s.density); }
    if (p.count("color") != 0) { BlendJsonAddFloat3(o, a, "color", s.color[0], s.color[1], s.color[2]); }
    if (p.count("fuel_amount") != 0) { BlendJsonAddDouble(o, a, "fuel_amount", s.fuel_amount); }
    if (p.count("temperature") != 0) { BlendJsonAddDouble(o, a, "temperature", s.temperature); }
    if (p.count("volume_density") != 0) { BlendJsonAddDouble(o, a, "volume_density", s.volume_density); }
    if (p.count("surface_distance") != 0) { BlendJsonAddDouble(o, a, "surface_distance", s.surface_distance); }
    if (p.count("particle_size") != 0) { BlendJsonAddDouble(o, a, "particle_size", s.particle_size); }
    if (p.count("subframes") != 0) { BlendJsonAddInt(o, a, "subframes", static_cast<int>(s.subframes)); }
    if (p.count("texture_size") != 0) { BlendJsonAddDouble(o, a, "texture_size", s.texture_size); }
    if (p.count("texture_offset") != 0) { BlendJsonAddDouble(o, a, "texture_offset", s.texture_offset); }
    if (p.count("vgroup_density") != 0) { BlendJsonAddInt(o, a, "vgroup_density", static_cast<int>(s.vgroup_density)); }
    if (p.count("type") != 0) { BlendJsonAddInt(o, a, "type", static_cast<int>(s.type)); }
    if (p.count("behavior") != 0) { BlendJsonAddInt(o, a, "behavior", static_cast<int>(s.behavior)); }
    if (p.count("source") != 0) { BlendJsonAddInt(o, a, "source", static_cast<int>(s.source)); }
    if (p.count("texture_type") != 0) { BlendJsonAddInt(o, a, "texture_type", static_cast<int>(s.texture_type)); }
    if (p.count("flags") != 0) { BlendJsonAddInt(o, a, "flags", static_cast<int>(s.flags)); }
}
static void BlendEmitFluidEffectorSettings(rapidjson::Value &o, rapidjson::Document::AllocatorType &a,
        const Assimp::Blender::FluidEffectorSettings &s) {
    using Assimp::Blender::BlendJsonAddBool;
    using Assimp::Blender::BlendJsonAddDouble;
    using Assimp::Blender::BlendJsonAddFloat3;
    using Assimp::Blender::BlendJsonAddInt;
    using Assimp::Blender::BlendJsonAddMember;
    using Assimp::Blender::BlendJsonAddString;
    const auto &p = s.present;
    if (p.count("numverts") != 0) { BlendJsonAddInt(o, a, "numverts", static_cast<int>(s.numverts)); }
    if (p.count("surface_distance") != 0) { BlendJsonAddDouble(o, a, "surface_distance", s.surface_distance); }
    if (p.count("flags") != 0) { BlendJsonAddInt(o, a, "flags", static_cast<int>(s.flags)); }
    if (p.count("subframes") != 0) { BlendJsonAddInt(o, a, "subframes", static_cast<int>(s.subframes)); }
    if (p.count("type") != 0) { BlendJsonAddInt(o, a, "type", static_cast<int>(s.type)); }
    if (p.count("vel_multi") != 0) { BlendJsonAddDouble(o, a, "vel_multi", s.vel_multi); }
    if (p.count("guide_mode") != 0) { BlendJsonAddInt(o, a, "guide_mode", static_cast<int>(s.guide_mode)); }
}
static void BlendEmitFluidsimSettings(rapidjson::Value &o, rapidjson::Document::AllocatorType &a,
        const Assimp::Blender::FluidsimSettings &s) {
    using Assimp::Blender::BlendJsonAddBool;
    using Assimp::Blender::BlendJsonAddDouble;
    using Assimp::Blender::BlendJsonAddFloat3;
    using Assimp::Blender::BlendJsonAddInt;
    using Assimp::Blender::BlendJsonAddMember;
    using Assimp::Blender::BlendJsonAddString;
    const auto &p = s.present;
    if (p.count("threads") != 0) { BlendJsonAddInt(o, a, "threads", static_cast<int>(s.threads)); }
    if (p.count("type") != 0) { BlendJsonAddInt(o, a, "type", static_cast<int>(s.type)); }
    if (p.count("show_advancedoptions") != 0) { BlendJsonAddInt(o, a, "show_advancedoptions", static_cast<int>(s.show_advancedoptions)); }
    if (p.count("resolutionxyz") != 0) { BlendJsonAddInt(o, a, "resolutionxyz", static_cast<int>(s.resolutionxyz)); }
    if (p.count("previewresxyz") != 0) { BlendJsonAddInt(o, a, "previewresxyz", static_cast<int>(s.previewresxyz)); }
    if (p.count("realsize") != 0) { BlendJsonAddDouble(o, a, "realsize", s.realsize); }
    if (p.count("guiDisplayMode") != 0) { BlendJsonAddInt(o, a, "guiDisplayMode", static_cast<int>(s.guiDisplayMode)); }
    if (p.count("renderDisplayMode") != 0) { BlendJsonAddInt(o, a, "renderDisplayMode", static_cast<int>(s.renderDisplayMode)); }
    if (p.count("viscosityValue") != 0) { BlendJsonAddDouble(o, a, "viscosityValue", s.viscosityValue); }
    if (p.count("viscosityMode") != 0) { BlendJsonAddInt(o, a, "viscosityMode", static_cast<int>(s.viscosityMode)); }
    if (p.count("viscosityExponent") != 0) { BlendJsonAddInt(o, a, "viscosityExponent", static_cast<int>(s.viscosityExponent)); }
    if (p.count("grav") != 0) { BlendJsonAddFloat3(o, a, "grav", s.grav[0], s.grav[1], s.grav[2]); }
    if (p.count("animStart") != 0) { BlendJsonAddDouble(o, a, "animStart", s.animStart); }
    if (p.count("animEnd") != 0) { BlendJsonAddDouble(o, a, "animEnd", s.animEnd); }
    if (p.count("bakeStart") != 0) { BlendJsonAddInt(o, a, "bakeStart", static_cast<int>(s.bakeStart)); }
    if (p.count("bakeEnd") != 0) { BlendJsonAddInt(o, a, "bakeEnd", static_cast<int>(s.bakeEnd)); }
    if (p.count("frameOffset") != 0) { BlendJsonAddInt(o, a, "frameOffset", static_cast<int>(s.frameOffset)); }
    if (p.count("gstar") != 0) { BlendJsonAddDouble(o, a, "gstar", s.gstar); }
    if (p.count("maxRefine") != 0) { BlendJsonAddInt(o, a, "maxRefine", static_cast<int>(s.maxRefine)); }
    if (p.count("iniVelx") != 0) { BlendJsonAddDouble(o, a, "iniVelx", s.iniVelx); }
    if (p.count("iniVely") != 0) { BlendJsonAddDouble(o, a, "iniVely", s.iniVely); }
    if (p.count("iniVelz") != 0) { BlendJsonAddDouble(o, a, "iniVelz", s.iniVelz); }
    if (p.count("surfdataPath") != 0 && s.surfdataPath[0] != '\0') { BlendJsonAddString(o, a, "surfdataPath", s.surfdataPath); }
    if (p.count("bbStart") != 0) { BlendJsonAddFloat3(o, a, "bbStart", s.bbStart[0], s.bbStart[1], s.bbStart[2]); }
    if (p.count("bbSize") != 0) { BlendJsonAddFloat3(o, a, "bbSize", s.bbSize[0], s.bbSize[1], s.bbSize[2]); }
    if (p.count("typeFlags") != 0) { BlendJsonAddInt(o, a, "typeFlags", static_cast<int>(s.typeFlags)); }
    if (p.count("domainNovecgen") != 0) { BlendJsonAddInt(o, a, "domainNovecgen", static_cast<int>(s.domainNovecgen)); }
    if (p.count("volumeInitType") != 0) { BlendJsonAddInt(o, a, "volumeInitType", static_cast<int>(s.volumeInitType)); }
    if (p.count("partSlipValue") != 0) { BlendJsonAddDouble(o, a, "partSlipValue", s.partSlipValue); }
    if (p.count("generateTracers") != 0) { BlendJsonAddInt(o, a, "generateTracers", static_cast<int>(s.generateTracers)); }
    if (p.count("generateParticles") != 0) { BlendJsonAddDouble(o, a, "generateParticles", s.generateParticles); }
    if (p.count("surfaceSmoothing") != 0) { BlendJsonAddDouble(o, a, "surfaceSmoothing", s.surfaceSmoothing); }
    if (p.count("surfaceSubdivs") != 0) { BlendJsonAddInt(o, a, "surfaceSubdivs", static_cast<int>(s.surfaceSubdivs)); }
    if (p.count("flag") != 0) { BlendJsonAddInt(o, a, "flag", static_cast<int>(s.flag)); }
    if (p.count("particleInfSize") != 0) { BlendJsonAddDouble(o, a, "particleInfSize", s.particleInfSize); }
    if (p.count("particleInfAlpha") != 0) { BlendJsonAddDouble(o, a, "particleInfAlpha", s.particleInfAlpha); }
    if (p.count("farFieldSize") != 0) { BlendJsonAddDouble(o, a, "farFieldSize", s.farFieldSize); }
    if (p.count("totvert") != 0) { BlendJsonAddInt(o, a, "totvert", static_cast<int>(s.totvert)); }
    if (p.count("cpsTimeStart") != 0) { BlendJsonAddDouble(o, a, "cpsTimeStart", s.cpsTimeStart); }
    if (p.count("cpsTimeEnd") != 0) { BlendJsonAddDouble(o, a, "cpsTimeEnd", s.cpsTimeEnd); }
    if (p.count("cpsQuality") != 0) { BlendJsonAddDouble(o, a, "cpsQuality", s.cpsQuality); }
    if (p.count("attractforceStrength") != 0) { BlendJsonAddDouble(o, a, "attractforceStrength", s.attractforceStrength); }
    if (p.count("attractforceRadius") != 0) { BlendJsonAddDouble(o, a, "attractforceRadius", s.attractforceRadius); }
    if (p.count("velocityforceStrength") != 0) { BlendJsonAddDouble(o, a, "velocityforceStrength", s.velocityforceStrength); }
    if (p.count("velocityforceRadius") != 0) { BlendJsonAddDouble(o, a, "velocityforceRadius", s.velocityforceRadius); }
    if (p.count("lastgoodframe") != 0) { BlendJsonAddInt(o, a, "lastgoodframe", static_cast<int>(s.lastgoodframe)); }
    if (p.count("animRate") != 0) { BlendJsonAddDouble(o, a, "animRate", s.animRate); }
}
static void BlendEmitUnitSettings(rapidjson::Value &o, rapidjson::Document::AllocatorType &a,
        const Assimp::Blender::UnitSettings &s) {
    using Assimp::Blender::BlendJsonAddBool;
    using Assimp::Blender::BlendJsonAddDouble;
    using Assimp::Blender::BlendJsonAddFloat3;
    using Assimp::Blender::BlendJsonAddInt;
    using Assimp::Blender::BlendJsonAddMember;
    using Assimp::Blender::BlendJsonAddString;
    const auto &p = s.present;
    if (p.count("scale_length") != 0) { BlendJsonAddDouble(o, a, "scale_length", s.scale_length); }
    if (p.count("system") != 0) { BlendJsonAddInt(o, a, "system", static_cast<int>(s.system)); }
    if (p.count("system_rotation") != 0) { BlendJsonAddInt(o, a, "system_rotation", static_cast<int>(s.system_rotation)); }
    if (p.count("flag") != 0) { BlendJsonAddInt(o, a, "flag", static_cast<int>(s.flag)); }
    if (p.count("length_unit") != 0) { BlendJsonAddInt(o, a, "length_unit", static_cast<int>(s.length_unit)); }
    if (p.count("mass_unit") != 0) { BlendJsonAddInt(o, a, "mass_unit", static_cast<int>(s.mass_unit)); }
    if (p.count("time_unit") != 0) { BlendJsonAddInt(o, a, "time_unit", static_cast<int>(s.time_unit)); }
    if (p.count("temperature_unit") != 0) { BlendJsonAddInt(o, a, "temperature_unit", static_cast<int>(s.temperature_unit)); }
}
static void BlendEmitCameraDOFSettings(rapidjson::Value &o, rapidjson::Document::AllocatorType &a,
        const Assimp::Blender::CameraDOFSettings &s) {
    using Assimp::Blender::BlendJsonAddBool;
    using Assimp::Blender::BlendJsonAddDouble;
    using Assimp::Blender::BlendJsonAddFloat3;
    using Assimp::Blender::BlendJsonAddInt;
    using Assimp::Blender::BlendJsonAddMember;
    using Assimp::Blender::BlendJsonAddString;
    const auto &p = s.present;
    if (p.count("focus_subtarget") != 0 && s.focus_subtarget[0] != '\0') { BlendJsonAddString(o, a, "focus_subtarget", s.focus_subtarget); }
    if (p.count("focus_distance") != 0) { BlendJsonAddDouble(o, a, "focus_distance", s.focus_distance); }
    if (p.count("aperture_fstop") != 0) { BlendJsonAddDouble(o, a, "aperture_fstop", s.aperture_fstop); }
    if (p.count("aperture_rotation") != 0) { BlendJsonAddDouble(o, a, "aperture_rotation", s.aperture_rotation); }
    if (p.count("aperture_ratio") != 0) { BlendJsonAddDouble(o, a, "aperture_ratio", s.aperture_ratio); }
    if (p.count("aperture_blades") != 0) { BlendJsonAddInt(o, a, "aperture_blades", static_cast<int>(s.aperture_blades)); }
    if (p.count("flag") != 0) {
        BlendJsonAddInt(o, a, "flag", static_cast<int>(s.flag));
        BlendJsonAddBool(o, a, "use_dof", (s.flag & CameraDOFSettings::Flag_Enabled) != 0);
    }
}
static void BlendEmitClothSimSettings(rapidjson::Value &o, rapidjson::Document::AllocatorType &a,
        const Assimp::Blender::ClothSimSettings &s) {
    using Assimp::Blender::BlendJsonAddBool;
    using Assimp::Blender::BlendJsonAddDouble;
    using Assimp::Blender::BlendJsonAddFloat3;
    using Assimp::Blender::BlendJsonAddInt;
    using Assimp::Blender::BlendJsonAddMember;
    using Assimp::Blender::BlendJsonAddString;
    const auto &p = s.present;
    if (p.count("mingoal") != 0) { BlendJsonAddDouble(o, a, "mingoal", s.mingoal); }
    if (p.count("Cdis") != 0) { BlendJsonAddDouble(o, a, "Cdis", s.Cdis); }
    if (p.count("Cvi") != 0) { BlendJsonAddDouble(o, a, "Cvi", s.Cvi); }
    if (p.count("gravity") != 0) { BlendJsonAddFloat3(o, a, "gravity", s.gravity[0], s.gravity[1], s.gravity[2]); }
    if (p.count("dt") != 0) { BlendJsonAddDouble(o, a, "dt", s.dt); }
    if (p.count("mass") != 0) { BlendJsonAddDouble(o, a, "mass", s.mass); }
    if (p.count("structural") != 0) { BlendJsonAddDouble(o, a, "structural", s.structural); }
    if (p.count("shear") != 0) { BlendJsonAddDouble(o, a, "shear", s.shear); }
    if (p.count("bending") != 0) { BlendJsonAddDouble(o, a, "bending", s.bending); }
    if (p.count("max_bend") != 0) { BlendJsonAddDouble(o, a, "max_bend", s.max_bend); }
    if (p.count("max_struct") != 0) { BlendJsonAddDouble(o, a, "max_struct", s.max_struct); }
    if (p.count("max_shear") != 0) { BlendJsonAddDouble(o, a, "max_shear", s.max_shear); }
    if (p.count("max_sewing") != 0) { BlendJsonAddDouble(o, a, "max_sewing", s.max_sewing); }
    if (p.count("avg_spring_len") != 0) { BlendJsonAddDouble(o, a, "avg_spring_len", s.avg_spring_len); }
    if (p.count("timescale") != 0) { BlendJsonAddDouble(o, a, "timescale", s.timescale); }
    if (p.count("time_scale") != 0) { BlendJsonAddDouble(o, a, "time_scale", s.time_scale); }
    if (p.count("maxgoal") != 0) { BlendJsonAddDouble(o, a, "maxgoal", s.maxgoal); }
    if (p.count("eff_force_scale") != 0) { BlendJsonAddDouble(o, a, "eff_force_scale", s.eff_force_scale); }
    if (p.count("eff_wind_scale") != 0) { BlendJsonAddDouble(o, a, "eff_wind_scale", s.eff_wind_scale); }
    if (p.count("sim_time_old") != 0) { BlendJsonAddDouble(o, a, "sim_time_old", s.sim_time_old); }
    if (p.count("defgoal") != 0) { BlendJsonAddDouble(o, a, "defgoal", s.defgoal); }
    if (p.count("goalspring") != 0) { BlendJsonAddDouble(o, a, "goalspring", s.goalspring); }
    if (p.count("goalfrict") != 0) { BlendJsonAddDouble(o, a, "goalfrict", s.goalfrict); }
    if (p.count("velocity_smooth") != 0) { BlendJsonAddDouble(o, a, "velocity_smooth", s.velocity_smooth); }
    if (p.count("density_target") != 0) { BlendJsonAddDouble(o, a, "density_target", s.density_target); }
    if (p.count("density_strength") != 0) { BlendJsonAddDouble(o, a, "density_strength", s.density_strength); }
    if (p.count("collider_friction") != 0) { BlendJsonAddDouble(o, a, "collider_friction", s.collider_friction); }
    if (p.count("vel_damping") != 0) { BlendJsonAddDouble(o, a, "vel_damping", s.vel_damping); }
    if (p.count("shrink_min") != 0) { BlendJsonAddDouble(o, a, "shrink_min", s.shrink_min); }
    if (p.count("shrink_max") != 0) { BlendJsonAddDouble(o, a, "shrink_max", s.shrink_max); }
    if (p.count("uniform_pressure_force") != 0) { BlendJsonAddDouble(o, a, "uniform_pressure_force", s.uniform_pressure_force); }
    if (p.count("target_volume") != 0) { BlendJsonAddDouble(o, a, "target_volume", s.target_volume); }
    if (p.count("pressure_factor") != 0) { BlendJsonAddDouble(o, a, "pressure_factor", s.pressure_factor); }
    if (p.count("fluid_density") != 0) { BlendJsonAddDouble(o, a, "fluid_density", s.fluid_density); }
    if (p.count("vgroup_pressure") != 0) { BlendJsonAddInt(o, a, "vgroup_pressure", static_cast<int>(s.vgroup_pressure)); }
    if (p.count("bending_damping") != 0) { BlendJsonAddDouble(o, a, "bending_damping", s.bending_damping); }
    if (p.count("voxel_cell_size") != 0) { BlendJsonAddDouble(o, a, "voxel_cell_size", s.voxel_cell_size); }
    if (p.count("stepsPerFrame") != 0) { BlendJsonAddInt(o, a, "stepsPerFrame", static_cast<int>(s.stepsPerFrame)); }
    if (p.count("flags") != 0) { BlendJsonAddInt(o, a, "flags", static_cast<int>(s.flags)); }
    if (p.count("preroll") != 0) { BlendJsonAddInt(o, a, "preroll", static_cast<int>(s.preroll)); }
    if (p.count("maxspringlen") != 0) { BlendJsonAddInt(o, a, "maxspringlen", static_cast<int>(s.maxspringlen)); }
    if (p.count("solver_type") != 0) { BlendJsonAddInt(o, a, "solver_type", static_cast<int>(s.solver_type)); }
    if (p.count("vgroup_bend") != 0) { BlendJsonAddInt(o, a, "vgroup_bend", static_cast<int>(s.vgroup_bend)); }
    if (p.count("vgroup_mass") != 0) { BlendJsonAddInt(o, a, "vgroup_mass", static_cast<int>(s.vgroup_mass)); }
    if (p.count("vgroup_struct") != 0) { BlendJsonAddInt(o, a, "vgroup_struct", static_cast<int>(s.vgroup_struct)); }
    if (p.count("vgroup_shrink") != 0) { BlendJsonAddInt(o, a, "vgroup_shrink", static_cast<int>(s.vgroup_shrink)); }
    if (p.count("shapekey_rest") != 0) { BlendJsonAddInt(o, a, "shapekey_rest", static_cast<int>(s.shapekey_rest)); }
    if (p.count("presets") != 0) { BlendJsonAddInt(o, a, "presets", static_cast<int>(s.presets)); }
    if (p.count("reset") != 0) { BlendJsonAddInt(o, a, "reset", static_cast<int>(s.reset)); }
    if (p.count("bending_model") != 0) { BlendJsonAddInt(o, a, "bending_model", static_cast<int>(s.bending_model)); }
    if (p.count("vgroup_shear") != 0) { BlendJsonAddInt(o, a, "vgroup_shear", static_cast<int>(s.vgroup_shear)); }
    if (p.count("tension") != 0) { BlendJsonAddDouble(o, a, "tension", s.tension); }
    if (p.count("compression") != 0) { BlendJsonAddDouble(o, a, "compression", s.compression); }
    if (p.count("max_tension") != 0) { BlendJsonAddDouble(o, a, "max_tension", s.max_tension); }
    if (p.count("max_compression") != 0) { BlendJsonAddDouble(o, a, "max_compression", s.max_compression); }
    if (p.count("tension_damp") != 0) { BlendJsonAddDouble(o, a, "tension_damp", s.tension_damp); }
    if (p.count("compression_damp") != 0) { BlendJsonAddDouble(o, a, "compression_damp", s.compression_damp); }
    if (p.count("shear_damp") != 0) { BlendJsonAddDouble(o, a, "shear_damp", s.shear_damp); }
    if (p.count("internal_spring_max_length") != 0) { BlendJsonAddDouble(o, a, "internal_spring_max_length", s.internal_spring_max_length); }
    if (p.count("internal_spring_max_diversion") != 0) { BlendJsonAddDouble(o, a, "internal_spring_max_diversion", s.internal_spring_max_diversion); }
    if (p.count("vgroup_intern") != 0) { BlendJsonAddInt(o, a, "vgroup_intern", static_cast<int>(s.vgroup_intern)); }
    if (p.count("internal_tension") != 0) { BlendJsonAddDouble(o, a, "internal_tension", s.internal_tension); }
    if (p.count("internal_compression") != 0) { BlendJsonAddDouble(o, a, "internal_compression", s.internal_compression); }
    if (p.count("max_internal_tension") != 0) { BlendJsonAddDouble(o, a, "max_internal_tension", s.max_internal_tension); }
    if (p.count("max_internal_compression") != 0) { BlendJsonAddDouble(o, a, "max_internal_compression", s.max_internal_compression); }
    if (p.count("effector_weights") != 0 && s.effector_weights) {
        const Assimp::Blender::EffectorWeights &ew = *s.effector_weights;
        rapidjson::Value ewJson(rapidjson::kObjectType);
        if (ew.present.count("weight") != 0) {
            rapidjson::Value warr(rapidjson::kArrayType);
            for (float w : ew.weight) {
                warr.PushBack(w, a);
            }
            BlendJsonAddMember(ewJson, a, "weight", std::move(warr));
            BlendJsonAddDouble(ewJson, a, "all", ew.weight[0]);
        }
        if (ew.present.count("global_gravity") != 0) {
            BlendJsonAddDouble(ewJson, a, "global_gravity", ew.global_gravity);
        }
        if (ew.present.count("flag") != 0) {
            BlendJsonAddInt(ewJson, a, "flag", static_cast<int>(ew.flag));
        }
        if (!ewJson.ObjectEmpty()) {
            BlendJsonAddMember(o, a, "effector_weights", std::move(ewJson));
        }
    }
}
static void BlendEmitClothCollSettings(rapidjson::Value &o, rapidjson::Document::AllocatorType &a,
        const Assimp::Blender::ClothCollSettings &s) {
    using Assimp::Blender::BlendJsonAddBool;
    using Assimp::Blender::BlendJsonAddDouble;
    using Assimp::Blender::BlendJsonAddFloat3;
    using Assimp::Blender::BlendJsonAddInt;
    using Assimp::Blender::BlendJsonAddMember;
    using Assimp::Blender::BlendJsonAddString;
    const auto &p = s.present;
    if (p.count("epsilon") != 0) { BlendJsonAddDouble(o, a, "epsilon", s.epsilon); }
    if (p.count("self_friction") != 0) { BlendJsonAddDouble(o, a, "self_friction", s.self_friction); }
    if (p.count("friction") != 0) { BlendJsonAddDouble(o, a, "friction", s.friction); }
    if (p.count("damping") != 0) { BlendJsonAddDouble(o, a, "damping", s.damping); }
    if (p.count("selfepsilon") != 0) { BlendJsonAddDouble(o, a, "selfepsilon", s.selfepsilon); }
    if (p.count("repel_force") != 0) { BlendJsonAddDouble(o, a, "repel_force", s.repel_force); }
    if (p.count("distance_repel") != 0) { BlendJsonAddDouble(o, a, "distance_repel", s.distance_repel); }
    if (p.count("flags") != 0) { BlendJsonAddInt(o, a, "flags", static_cast<int>(s.flags)); }
    if (p.count("self_loop_count") != 0) { BlendJsonAddInt(o, a, "self_loop_count", static_cast<int>(s.self_loop_count)); }
    if (p.count("loop_count") != 0) { BlendJsonAddInt(o, a, "loop_count", static_cast<int>(s.loop_count)); }
    if (p.count("vgroup_selfcol") != 0) { BlendJsonAddInt(o, a, "vgroup_selfcol", static_cast<int>(s.vgroup_selfcol)); }
    if (p.count("vgroup_objcol") != 0) { BlendJsonAddInt(o, a, "vgroup_objcol", static_cast<int>(s.vgroup_objcol)); }
    if (p.count("clamp") != 0) { BlendJsonAddDouble(o, a, "clamp", s.clamp); }
    if (p.count("self_clamp") != 0) { BlendJsonAddDouble(o, a, "self_clamp", s.self_clamp); }
    if (p.count("group") != 0 && !s.groupName.empty()) { BlendJsonAddString(o, a, "group", s.groupName); }
}

static void BlendEmitClothModifierPresence(rapidjson::Value &settings, rapidjson::Document::AllocatorType &a,
        const Assimp::Blender::ClothModifierData &cloth,
        const Assimp::Blender::ConversionData *conv = nullptr) {
    using Assimp::Blender::BlendJsonAddMember;
    if (cloth.sim_parms) {
        rapidjson::Value sim(rapidjson::kObjectType);
        BlendEmitClothSimSettings(sim, a, *cloth.sim_parms);
        if (sim.MemberCount() > 0) {
            BlendJsonAddMember(settings, a, "sim_parms", std::move(sim));
        }
    }
    if (cloth.coll_parms) {
        rapidjson::Value coll(rapidjson::kObjectType);
        BlendEmitClothCollSettings(coll, a, *cloth.coll_parms);
        if (coll.MemberCount() > 0) {
            BlendJsonAddMember(settings, a, "coll_parms", std::move(coll));
        }
    }
    if (cloth.point_cache) {
        BlendEmitPointCacheRef(settings, a, *cloth.point_cache, conv, "cloth");
    }
}

/** Collect sculpt Cloth brushes (Brush.sculpt_tool) into BLEND_physics_cloth Presence. */
static void BlendCollectClothBrushPresence(Assimp::Blender::ConversionData &conv,
        const Assimp::Blender::Scene *scene) {
    using namespace Assimp::Blender;
    const auto it = conv.db.dna.indices.find("Brush");
    if (it == conv.db.dna.indices.end()) {
        return;
    }
    const Structure &ss = conv.db.dna.structures[it->second];
    DNA::FactoryPair builders = conv.db.dna.GetBlobToStructureConverter(ss, conv.db);
    if (!builders.first || !builders.second) {
        return;
    }

    auto deformKind = [](int t) -> const char * {
        switch (t) {
        case Brush::ClothDeform_Drag: return "drag";
        case Brush::ClothDeform_Push: return "push";
        case Brush::ClothDeform_Grab: return "grab";
        case Brush::ClothDeform_PinchPoint: return "pinch_point";
        case Brush::ClothDeform_PinchPerpendicular: return "pinch_perpendicular";
        case Brush::ClothDeform_Inflate: return "inflate";
        case Brush::ClothDeform_Expand: return "expand";
        case Brush::ClothDeform_SnakeHook: return "snake_hook";
        default: return nullptr;
        }
    };
    auto falloffKind = [](int t) -> const char * {
        switch (t) {
        case Brush::ClothFalloff_Radial: return "radial";
        case Brush::ClothFalloff_Plane: return "plane";
        default: return nullptr;
        }
    };
    auto areaKind = [](int t) -> const char * {
        switch (t) {
        case Brush::ClothArea_Local: return "local";
        case Brush::ClothArea_Global: return "global";
        case Brush::ClothArea_Dynamic: return "dynamic";
        default: return nullptr;
        }
    };
    auto boundaryDeformKind = [](int t) -> const char * {
        switch (t) {
        case Brush::BoundaryDeform_Bend: return "bend";
        case Brush::BoundaryDeform_Expand: return "expand";
        case Brush::BoundaryDeform_Inflate: return "inflate";
        case Brush::BoundaryDeform_Grab: return "grab";
        case Brush::BoundaryDeform_Twist: return "twist";
        case Brush::BoundaryDeform_Smooth: return "smooth";
        default: return nullptr;
        }
    };
    auto boundaryFalloffKind = [](int t) -> const char * {
        switch (t) {
        case Brush::BoundaryFalloff_Constant: return "constant";
        case Brush::BoundaryFalloff_Radius: return "radius";
        case Brush::BoundaryFalloff_Loop: return "loop";
        case Brush::BoundaryFalloff_LoopInvert: return "loop_invert";
        default: return nullptr;
        }
    };

    for (const FileBlockHead &bl : conv.db.entries) {
        if (bl.dna_index != it->second) {
            continue;
        }
        std::shared_ptr<Brush> brush;
        conv.db.cache(brush).get(ss, brush, bl.address, 0);
        if (!brush) {
            const auto pold = conv.db.reader->GetCurrentPos();
            const Pointer prevScope = conv.db.active_id_scope;
            conv.db.reader->SetCurrentPos(bl.start);
            conv.db.active_id_scope = bl.address;
            std::shared_ptr<ElemBase> base = (ss.*builders.first)();
            brush = std::static_pointer_cast<Brush>(base);
            conv.db.cache(brush).set(ss, brush, bl.address, 0);
            (ss.*builders.second)(base, conv.db);
            BlendElemBindConvertedHull(*base, ss.name.c_str(), ss.name.c_str());
            conv.db.active_id_scope = prevScope;
            conv.db.reader->SetCurrentPos(pold);
        }
        if (!brush || !brush->hasSculptTool) {
            continue;
        }
        const int tool = static_cast<unsigned char>(brush->sculpt_tool);
        // DNA eBrushSculptType: SCULPT_BRUSH_TYPE_CLOTH=26, BOUNDARY=30.
        const bool isClothTool = (tool == Brush::Sculpt_Cloth);
        const bool isBoundaryCloth = (tool == Brush::Sculpt_Boundary);
        if (!isClothTool && !isBoundaryCloth) {
            continue;
        }

        const char *bname = brush->id.name[2] != '\0' ? brush->id.name + 2 : brush->id.name;
        rapidjson::Document cj = BlendJsonNewObject();
        auto &ca = cj.GetAllocator();
        BlendJsonAddString(cj, ca, "name", bname);
        BlendJsonAddString(cj, ca, "type", "cloth");
        rapidjson::Value settings(rapidjson::kObjectType);
        BlendJsonAddString(settings, ca, "source", "Brush");
        BlendJsonAddInt(settings, ca, "sculpt_tool", tool);
        BlendJsonAddString(settings, ca, "sculpt_tool_kind", isClothTool ? "cloth" : "boundary");
        if (brush->size != 0) {
            BlendJsonAddInt(settings, ca, "size", brush->size);
        }
        BlendJsonAddDouble(settings, ca, "alpha", brush->alpha);
        if (brush->hasFlag2) {
            BlendJsonAddInt(settings, ca, "flag2", brush->flag2);
            BlendJsonAddBool(settings, ca, "cloth_pin_simulation_boundary",
                    (brush->flag2 & Brush::Flag2_ClothPinSimulationBoundary) != 0);
            BlendJsonAddBool(settings, ca, "cloth_use_collision",
                    (brush->flag2 & Brush::Flag2_ClothUseCollision) != 0);
        }
        if (brush->hasBoundaryDeform) {
            BlendJsonAddInt(settings, ca, "boundary_deform_type", brush->boundary_deform_type);
            if (const char *bk = boundaryDeformKind(brush->boundary_deform_type)) {
                BlendJsonAddString(settings, ca, "boundary_deform_kind", bk);
            }
            BlendJsonAddInt(settings, ca, "boundary_falloff_type", brush->boundary_falloff_type);
            if (const char *bf = boundaryFalloffKind(brush->boundary_falloff_type)) {
                BlendJsonAddString(settings, ca, "boundary_falloff_kind", bf);
            }
            BlendJsonAddDouble(settings, ca, "boundary_offset", brush->boundary_offset);
        }
        if (brush->hasClothParms) {
            BlendJsonAddInt(settings, ca, "cloth_deform_type", brush->cloth_deform_type);
            if (const char *dk = deformKind(brush->cloth_deform_type)) {
                BlendJsonAddString(settings, ca, "cloth_deform_kind", dk);
            }
            BlendJsonAddInt(settings, ca, "cloth_force_falloff_type", brush->cloth_force_falloff_type);
            if (const char *fk = falloffKind(brush->cloth_force_falloff_type)) {
                BlendJsonAddString(settings, ca, "cloth_force_falloff_kind", fk);
            }
            BlendJsonAddInt(settings, ca, "cloth_simulation_area_type", brush->cloth_simulation_area_type);
            if (const char *ak = areaKind(brush->cloth_simulation_area_type)) {
                BlendJsonAddString(settings, ca, "cloth_simulation_area_kind", ak);
            }
            BlendJsonAddDouble(settings, ca, "cloth_mass", brush->cloth_mass);
            BlendJsonAddDouble(settings, ca, "cloth_damping", brush->cloth_damping);
            BlendJsonAddDouble(settings, ca, "cloth_sim_limit", brush->cloth_sim_limit);
            BlendJsonAddDouble(settings, ca, "cloth_sim_falloff", brush->cloth_sim_falloff);
            BlendJsonAddDouble(settings, ca, "cloth_constraint_softbody_strength",
                    brush->cloth_constraint_softbody_strength);
        }
        BlendJsonAddMember(cj, ca, "settings", std::move(settings));
        BlendPushPhysicsInv(conv.physicsClothNodes, bname, std::move(cj));
    }

    // Scene sculpt gravity Presence (DNA_scene_types.h Sculpt).
    if (scene && scene->toolsettings && scene->toolsettings->sculpt) {
        const Sculpt &sc = *scene->toolsettings->sculpt;
        if (!sc.hasGravityFactor && !sc.gravity_object) {
            return;
        }
        rapidjson::Document gj = BlendJsonNewObject();
        auto &ga = gj.GetAllocator();
        BlendJsonAddString(gj, ga, "name", "Sculpt");
        BlendJsonAddString(gj, ga, "type", "cloth");
        rapidjson::Value settings(rapidjson::kObjectType);
        BlendJsonAddString(settings, ga, "source", "Sculpt");
        if (sc.hasGravityFactor) {
            BlendJsonAddDouble(settings, ga, "gravity_factor", sc.gravity_factor);
        }
        if (sc.gravity_object) {
            const char *gon = sc.gravity_object->id.name[2] != '\0' ?
                                      sc.gravity_object->id.name + 2 :
                                      sc.gravity_object->id.name;
            BlendJsonAddString(settings, ga, "gravity_object", gon);
        }
        BlendJsonAddMember(gj, ga, "settings", std::move(settings));
        BlendPushPhysicsInv(conv.physicsClothNodes, "Sculpt", std::move(gj));
    }
}

// Pre-order DFS indices - same order as Host flattenSceneNodes / skinNodes.
static void BlendBuildHierarchyIndexMap(const aiNode *node, std::unordered_map<std::string, int> &out, int &next) {
    if (node == nullptr) {
        return;
    }
    const int self = next++;
    const char *nm = node->mName.C_Str();
    if (out.find(nm) == out.end()) {
        out.emplace(nm, self);
    }
    for (unsigned int i = 0; i < node->mNumChildren; ++i) {
        BlendBuildHierarchyIndexMap(node->mChildren[i], out, next);
    }
}

static void BlendMemCacheFromDump(rapidjson::Value &out, rapidjson::Document::AllocatorType &a, const rapidjson::Value &pc);

/**
 * PointCache reference from the generic DNA dump (same keys as BlendEmitPointCacheRef) for domains whose
 * typed hull does not carry the PointCache list (legacy Smoke domain, Fluid domain, RigidBodyWorld).
 */
static void BlendPointCacheRefFromDump(rapidjson::Value &out, rapidjson::Document::AllocatorType &a, const rapidjson::Value &pc) {
    auto intOf = [&](const char *k, int &v) {
        if (pc.HasMember(k) && pc[k].IsInt()) {
            v = pc[k].GetInt();
            return true;
        }
        return false;
    };
    int v = 0;
    if (intOf("flag", v)) {
        BlendJsonAddInt(out, a, "flag", v);
        BlendJsonAddBool(out, a, "baked", (v & (1 << 0)) != 0);
        BlendJsonAddBool(out, a, "outdated", (v & (1 << 1)) != 0);
        BlendJsonAddBool(out, a, "simulationValid", (v & (1 << 2)) != 0);
        BlendJsonAddBool(out, a, "diskCache", (v & (1 << 6)) != 0);
        BlendJsonAddBool(out, a, "framesSkipped", (v & (1 << 8)) != 0);
        BlendJsonAddBool(out, a, "external", (v & (1 << 9)) != 0);
        BlendJsonAddBool(out, a, "baking", (v & (1 << 3)) != 0);
        BlendJsonAddBool(out, a, "readInfo", (v & (1 << 10)) != 0);
        BlendJsonAddBool(out, a, "ignoreLibpath", (v & (1 << 11)) != 0);
    }
    static const char *const kInts[] = { "startframe", "endframe", "step", "totpoint", "index", "compression", "simframe" };
    for (const char *k : kInts) {
        if (intOf(k, v)) {
            BlendJsonAddInt(out, a, k, v);
        }
    }
    if (pc.HasMember("name") && pc["name"].IsString() && pc["name"].GetStringLength() > 0) {
        BlendJsonAddString(out, a, "name", pc["name"].GetString());
    }
    if (pc.HasMember("path") && pc["path"].IsString() && pc["path"].GetStringLength() > 0) {
        const char *path = pc["path"].GetString();
        BlendJsonAddString(out, a, "pathDna", path);
        BlendJsonAddBool(out, a, "pathBlendRelative", path[0] == '/' && path[1] == '/');
        BlendJsonAddString(out, a, "path", path);
        BlendJsonAddString(out, a, "cachePath", path);
        BlendJsonAddString(out, a, "cacheKind", "bphys");
    }
    if (intOf("cached_frames_len", v)) {
        BlendJsonAddInt(out, a, "cachedFramesLen", v);
    }
    if (intOf("last_exact", v)) {
        BlendJsonAddInt(out, a, "lastExact", v);
    }
    if (intOf("last_valid", v)) {
        BlendJsonAddInt(out, a, "lastValid", v);
    }
    if (pc.HasMember("cached_frames") && pc["cached_frames"].IsArray()) {
        rapidjson::Value frames(rapidjson::kArrayType);
        for (const auto &f : pc["cached_frames"].GetArray()) {
            if (f.IsInt()) {
                frames.PushBack(f.GetInt(), a);
            }
        }
        BlendJsonAddMember(out, a, "cachedFrames", std::move(frames));
    }
    if (pc.HasMember("prev_name") && pc["prev_name"].IsString() && pc["prev_name"].GetStringLength() > 0) {
        BlendJsonAddString(out, a, "prevName", pc["prev_name"].GetString());
    }
    if (pc.HasMember("info") && pc["info"].IsString() && pc["info"].GetStringLength() > 0) {
        BlendJsonAddString(out, a, "info", pc["info"].GetString());
    }
    BlendMemCacheFromDump(out, a, pc);
}

/**
 * In-blend PointCache frames (PTCacheMem) from the DNA dump: header fields as authored plus indices into the
 * physics sidecar buffers (`aiPhysicsSidecar::mBuffers`) that hold the raw arrays. `dataTypes` bits are the
 * DNA BPHYS_DATA_* bits; the `buffers` keys name the array of each set bit. Nothing is decoded or resampled.
 */
static void BlendMemCacheFromDump(rapidjson::Value &out, rapidjson::Document::AllocatorType &a, const rapidjson::Value &pc) {
    if (!pc.HasMember("mem_cache") || !pc["mem_cache"].IsArray() || pc["mem_cache"].Empty()) {
        return;
    }
    auto intOf = [](const rapidjson::Value &o, const char *k, int def) {
        return o.HasMember(k) && o[k].IsInt() ? o[k].GetInt() : def;
    };
    rapidjson::Value frames(rapidjson::kArrayType);
    for (const rapidjson::Value &m : pc["mem_cache"].GetArray()) {
        if (!m.IsObject()) {
            continue;
        }
        rapidjson::Value f(rapidjson::kObjectType);
        BlendJsonAddInt(f, a, "frame", intOf(m, "frame", 0));
        BlendJsonAddInt(f, a, "totpoint", intOf(m, "totpoint", 0));
        BlendJsonAddInt(f, a, "dataTypes", intOf(m, "data_types", 0));
        BlendJsonAddInt(f, a, "flag", intOf(m, "flag", 0));
        if (m.HasMember("data") && m["data"].IsObject()) {
            rapidjson::Value b(rapidjson::kObjectType);
            for (auto it = m["data"].MemberBegin(); it != m["data"].MemberEnd(); ++it) {
                if (it->value.IsInt()) {
                    BlendJsonAddInt(b, a, it->name.GetString(), it->value.GetInt());
                }
            }
            BlendJsonAddMember(f, a, "buffers", std::move(b));
        }
        if (m.HasMember("dataUnresolved") && m["dataUnresolved"].IsArray()) {
            rapidjson::Value u(m["dataUnresolved"], a);
            BlendJsonAddMember(f, a, "dataUnresolved", std::move(u));
        }
        if (m.HasMember("extradata") && m["extradata"].IsArray() && !m["extradata"].Empty()) {
            rapidjson::Value ex(rapidjson::kArrayType);
            for (const rapidjson::Value &x : m["extradata"].GetArray()) {
                if (!x.IsObject()) {
                    continue;
                }
                rapidjson::Value e(rapidjson::kObjectType);
                BlendJsonAddInt(e, a, "type", intOf(x, "type", 0));
                BlendJsonAddInt(e, a, "totdata", intOf(x, "totdata", 0));
                if (x.HasMember("dataBuffer") && x["dataBuffer"].IsInt()) {
                    BlendJsonAddInt(e, a, "buffer", x["dataBuffer"].GetInt());
                } else {
                    BlendJsonAddString(e, a, "dataStatus", "unresolved");
                }
                ex.PushBack(e, a);
            }
            BlendJsonAddMember(f, a, "extra", std::move(ex));
        }
        frames.PushBack(f, a);
    }
    rapidjson::Value mc(rapidjson::kObjectType);
    BlendJsonAddMember(mc, a, "frames", std::move(frames));
    // R5: solver-local label (Host must not invent a space; Presence of solver class).
    if (!out.HasMember("matrixSpace")) {
        BlendJsonAddString(out, a, "matrixSpace", "solverLocal");
    }
    BlendJsonAddMember(out, a, "memCache", std::move(mc));
}

/** Collect PointCache objects of @p v (an object or an array/nested arrays of objects). */
static void BlendCollectDumpedPointCaches(const rapidjson::Value &v, std::vector<const rapidjson::Value *> &out) {
    if (v.IsObject()) {
        out.push_back(&v);
    } else if (v.IsArray()) {
        for (const rapidjson::Value &e : v.GetArray()) {
            BlendCollectDumpedPointCaches(e, out);
        }
    }
}

/**
 * Smoke / Fluid domains carry `ptcaches` (Fluid: one list per cache slot), the Rigid Body world carries
 * `pointcache`/`ptcaches` (Scene.rigidbody_world, newer files under `shared`). Emitted as authored, no decoding.
 */
static void BlendAttachDumpedPointCaches(Assimp::Blender::ConversionData &conv) {
    if (!conv.blendSceneDna.IsObject() || !conv.blendSceneDna.HasMember("ids")) {
        return;
    }
    const rapidjson::Value &ids = conv.blendSceneDna["ids"];
    auto attach = [&](std::vector<Assimp::Blender::ConversionData::PhysicsInvNode> &nodes) {
        if (!ids.HasMember("OB") || !ids["OB"].IsObject()) {
            return;
        }
        for (auto &node : nodes) {
            if (!node.json.IsObject() || !ids["OB"].HasMember(node.name.c_str())) {
                continue;
            }
            const rapidjson::Value &ob = ids["OB"][node.name.c_str()];
            if (!ob.IsObject() || !ob.HasMember("modifiers") || !ob["modifiers"].IsArray()) {
                continue;
            }
            for (const rapidjson::Value &m : ob["modifiers"].GetArray()) {
                if (!m.IsObject() || !m.HasMember("domain") || !m["domain"].IsObject() || !m["domain"].HasMember("ptcaches")) {
                    continue;
                }
                std::vector<const rapidjson::Value *> caches;
                BlendCollectDumpedPointCaches(m["domain"]["ptcaches"], caches);
                if (caches.empty()) {
                    continue;
                }
                auto &na = node.json.GetAllocator();
                if (!node.json.HasMember("settings") || !node.json["settings"].IsObject()) {
                    node.json.RemoveMember("settings");
                    node.json.AddMember("settings", rapidjson::Value(rapidjson::kObjectType), na);
                }
                rapidjson::Value arr(rapidjson::kArrayType);
                for (const rapidjson::Value *pc : caches) {
                    rapidjson::Value c(rapidjson::kObjectType);
                    BlendPointCacheRefFromDump(c, na, *pc);
                    arr.PushBack(c, na);
                }
                node.json["settings"].AddMember("pointCaches", arr, na);
                break;
            }
        }
    };
    attach(conv.physicsSmokeNodes);
    attach(conv.physicsFluidNodes);

    // Rigid Body world: the cache belongs to the world, not to a single body.
    if (conv.physicsRigidNodes.empty() || !ids.HasMember("SC") || !ids["SC"].IsObject()) {
        return;
    }
    for (auto it = ids["SC"].MemberBegin(); it != ids["SC"].MemberEnd(); ++it) {
        if (!it->value.IsObject() || !it->value.HasMember("rigidbody_world") || !it->value["rigidbody_world"].IsObject()) {
            continue;
        }
        const rapidjson::Value &rbw = it->value["rigidbody_world"];
        const rapidjson::Value *holder = &rbw;
        if (rbw.HasMember("shared") && rbw["shared"].IsObject() &&
                (rbw["shared"].HasMember("pointcache") || rbw["shared"].HasMember("ptcaches"))) {
            holder = &rbw["shared"];
        }
        std::vector<const rapidjson::Value *> caches;
        if (holder->HasMember("pointcache")) {
            BlendCollectDumpedPointCaches((*holder)["pointcache"], caches);
        } else if (holder->HasMember("ptcaches")) {
            BlendCollectDumpedPointCaches((*holder)["ptcaches"], caches);
        }
        if (caches.empty()) {
            continue;
        }
        conv.rigidWorldPointCache.SetObject();
        auto &wa = conv.rigidWorldPointCache.GetAllocator();
        BlendJsonAddString(conv.rigidWorldPointCache, wa, "source", "Scene.rigidbody_world");
        BlendJsonAddString(conv.rigidWorldPointCache, wa, "scene", it->name.GetString());
        if (rbw.HasMember("group") && rbw["group"].IsString()) {
            BlendJsonAddString(conv.rigidWorldPointCache, wa, "group", rbw["group"].GetString());
        }
        rapidjson::Value c(rapidjson::kObjectType);
        BlendPointCacheRefFromDump(c, wa, *caches.front());
        conv.rigidWorldPointCache.AddMember("pointCache", c, wa);
        break;
    }
}

/**
 * Cross-cutting 2: every in-blend per-frame cache states the authored timing it was recorded under
 * (RenderData frs_sec / frs_sec_base, sfra / efra) so the Host can map cache frames to seconds.
 */
static void BlendStampMemCacheTiming(rapidjson::Value &v, rapidjson::Document::AllocatorType &a, const rapidjson::Value &r) {
    if (v.IsArray()) {
        for (rapidjson::Value &e : v.GetArray()) {
            BlendStampMemCacheTiming(e, a, r);
        }
        return;
    }
    if (!v.IsObject()) {
        return;
    }
    if (v.HasMember("memCache") && v["memCache"].IsObject() && !v["memCache"].HasMember("timing")) {
        rapidjson::Value t(rapidjson::kObjectType);
        for (const char *k : { "frs_sec", "frs_sec_base", "sfra", "efra" }) {
            if (r.HasMember(k) && r[k].IsNumber()) {
                rapidjson::Value c(r[k], a);
                const char *name = BlendCStrEq(k, "frs_sec") ? "fps" : BlendCStrEq(k, "frs_sec_base") ? "fpsBase" :
                                                               BlendCStrEq(k, "sfra")                 ? "frameStart" :
                                                                                                                  "frameEnd";
                BlendJsonAddMember(t, a, name, std::move(c));
            }
        }
        BlendJsonAddMember(v["memCache"], a, "timing", std::move(t));
    }
    for (auto it = v.MemberBegin(); it != v.MemberEnd(); ++it) {
        if (it->value.IsObject() || it->value.IsArray()) {
            BlendStampMemCacheTiming(it->value, a, r);
        }
    }
}

/**
 * Soft body / Cloth / Particle caches are typed (BlendEmitPointCacheRef); their in-blend frame arrays come from
 * the DNA dump of the owning object.
 */
static void BlendAttachTypedMemCaches(Assimp::Blender::ConversionData &conv) {
    if (!conv.blendSceneDna.IsObject() || !conv.blendSceneDna.HasMember("ids") || !conv.blendSceneDna["ids"].HasMember("OB")) {
        return;
    }
    const rapidjson::Value &obs = conv.blendSceneDna["ids"]["OB"];
    if (!obs.IsObject()) {
        return;
    }
    auto target = [](Assimp::Blender::ConversionData::PhysicsInvNode &node) -> rapidjson::Value * {
        if (!node.json.IsObject() || !node.json.HasMember("settings") || !node.json["settings"].IsObject() ||
                !node.json["settings"].HasMember("pointCache") || !node.json["settings"]["pointCache"].IsObject()) {
            return nullptr;
        }
        return &node.json["settings"]["pointCache"];
    };
    auto findCache = [](const rapidjson::Value &holder, const char *key) -> const rapidjson::Value * {
        if (!holder.IsObject()) {
            return nullptr;
        }
        const rapidjson::Value *h = &holder;
        if (!h->HasMember(key) && h->HasMember("shared") && (*h)["shared"].IsObject()) {
            h = &(*h)["shared"];
        }
        return h->HasMember(key) && (*h)[key].IsObject() ? &(*h)[key] : nullptr;
    };
    for (auto &node : conv.physicsSoftNodes) {
        rapidjson::Value *t = target(node);
        if (t == nullptr || !obs.HasMember(node.name.c_str()) || !obs[node.name.c_str()].IsObject() ||
                !obs[node.name.c_str()].HasMember("soft")) {
            continue;
        }
        if (const rapidjson::Value *pc = findCache(obs[node.name.c_str()]["soft"], "pointcache")) {
            BlendMemCacheFromDump(*t, node.json.GetAllocator(), *pc);
        }
    }
    for (auto &node : conv.physicsClothNodes) {
        rapidjson::Value *t = target(node);
        if (t == nullptr || !obs.HasMember(node.name.c_str()) || !obs[node.name.c_str()].IsObject() ||
                !obs[node.name.c_str()].HasMember("modifiers") || !obs[node.name.c_str()]["modifiers"].IsArray()) {
            continue;
        }
        for (const rapidjson::Value &m : obs[node.name.c_str()]["modifiers"].GetArray()) {
            if (m.IsObject() && m.HasMember("_dna") && std::strcmp(m["_dna"].GetString(), "ClothModifierData") == 0) {
                if (const rapidjson::Value *pc = findCache(m, "point_cache")) {
                    BlendMemCacheFromDump(*t, node.json.GetAllocator(), *pc);
                }
                break;
            }
        }
    }
    for (auto &node : conv.physicsParticleNodes) {
        rapidjson::Value *t = target(node);
        if (t == nullptr || !node.json.HasMember("system") || !node.json["system"].IsString() ||
                !obs.HasMember(node.name.c_str()) || !obs[node.name.c_str()].IsObject() ||
                !obs[node.name.c_str()].HasMember("particlesystem") || !obs[node.name.c_str()]["particlesystem"].IsArray()) {
            continue;
        }
        for (const rapidjson::Value &ps : obs[node.name.c_str()]["particlesystem"].GetArray()) {
            if (ps.IsObject() && ps.HasMember("name") && ps["name"].IsString() &&
                    std::strcmp(ps["name"].GetString(), node.json["system"].GetString()) == 0) {
                if (const rapidjson::Value *pc = findCache(ps, "pointcache")) {
                    BlendMemCacheFromDump(*t, node.json.GetAllocator(), *pc);
                }
                break;
            }
        }
    }
    // First scene with render settings (single-scene files are the norm; multi-scene keeps the first).
    if (conv.blendSceneDna["ids"].HasMember("SC") && conv.blendSceneDna["ids"]["SC"].IsObject()) {
        for (auto it = conv.blendSceneDna["ids"]["SC"].MemberBegin(); it != conv.blendSceneDna["ids"]["SC"].MemberEnd(); ++it) {
            if (!it->value.IsObject() || !it->value.HasMember("r") || !it->value["r"].IsObject()) {
                continue;
            }
            for (auto *bag : { &conv.physicsSoftNodes, &conv.physicsClothNodes, &conv.physicsParticleNodes, &conv.physicsSmokeNodes, &conv.physicsFluidNodes }) {
                for (auto &node : *bag) {
                    BlendStampMemCacheTiming(node.json, node.json.GetAllocator(), it->value["r"]);
                }
            }
            if (conv.rigidWorldPointCache.IsObject()) {
                BlendStampMemCacheTiming(conv.rigidWorldPointCache, conv.rigidWorldPointCache.GetAllocator(), it->value["r"]);
            }
            break;
        }
    }
}

/**
 * 0al35 cross-cutting contract: every physics inventory node reports `status` (complete / partial / unresolved)
 * and `unread[]` ({field, reason}) for data that exists in or next to the .blend but is not decoded
 * (external or in-blend cache frame payloads). Authored values are never defaulted. A node that already
 * carries its own `status` keeps it.
 */
static void BlendEmitPhysicsNodeStatus(rapidjson::Value &o, rapidjson::Document::AllocatorType &a, int hierarchyIndex) {
    if (o.HasMember("status")) {
        return;
    }
    rapidjson::Value unread(rapidjson::kArrayType);
    auto add = [&](const char *field, const char *reason) {
        rapidjson::Value e(rapidjson::kObjectType);
        BlendJsonAddString(e, a, "field", field);
        BlendJsonAddString(e, a, "reason", reason);
        unread.PushBack(e, a);
    };
    // Sculpt cloth brush nodes are datablock Presence (index -1 by design), not hierarchy-bound.
    if (o.HasMember("pointCache") && o["pointCache"].IsObject()) {
        const rapidjson::Value &pc = o["pointCache"];
        const bool disk = pc.HasMember("diskCache") && pc["diskCache"].IsBool() && pc["diskCache"].GetBool();
        const bool hasFrames = pc.HasMember("cachedFramesLen") && pc["cachedFramesLen"].IsInt() && pc["cachedFramesLen"].GetInt() > 0;
        if (disk) {
            add("pointCache.frames", "external_bphys_files_not_read");
        } else if (hasFrames && !pc.HasMember("memCache")) {
            add("pointCache.frames", "in_blend_cache_payload_not_decoded");
        }
    }
    const bool sculptBrush = o.HasMember("settings") && o["settings"].IsObject() && o["settings"].HasMember("source") &&
                             o["settings"]["source"].IsString() && std::strcmp(o["settings"]["source"].GetString(), "Sculpt") == 0;
    const bool unresolved = hierarchyIndex < 0 && !sculptBrush;
    if (unresolved) {
        add("index", "node_not_in_emitted_hierarchy");
    }
    if (o.HasMember("settings") && o["settings"].IsObject()) {
        const rapidjson::Value &st = o["settings"];
        if (st.HasMember("pointCache") && st["pointCache"].IsObject()) {
            const rapidjson::Value &pc = st["pointCache"];
            const bool disk = pc.HasMember("diskCache") && pc["diskCache"].IsBool() && pc["diskCache"].GetBool();
            const bool hasFrames = pc.HasMember("cachedFramesLen") && pc["cachedFramesLen"].IsInt() && pc["cachedFramesLen"].GetInt() > 0;
            if (disk) {
                add("settings.pointCache.frames", "external_bphys_files_not_read");
            } else if (hasFrames && !pc.HasMember("memCache")) {
                add("settings.pointCache.frames", "in_blend_cache_payload_not_decoded");
            }
        }
        if (st.HasMember("pointCaches") && st["pointCaches"].IsArray()) {
            for (const rapidjson::Value &pc : st["pointCaches"].GetArray()) {
                const bool disk = pc.IsObject() && pc.HasMember("diskCache") && pc["diskCache"].IsBool() && pc["diskCache"].GetBool();
                const bool hasFrames = pc.IsObject() && pc.HasMember("cachedFramesLen") && pc["cachedFramesLen"].IsInt() && pc["cachedFramesLen"].GetInt() > 0;
                if (disk) {
                    add("settings.pointCaches.frames", "external_bphys_files_not_read");
                } else if (hasFrames && !pc.HasMember("memCache")) {
                    add("settings.pointCaches.frames", "in_blend_cache_payload_not_decoded");
                }
            }
        }
        if (st.HasMember("cache") && st["cache"].IsObject()) {
            add("settings.cache.frames", "external_cache_files_not_read");
        }
        if (st.HasMember("cachePath")) {
            add("settings.cachePath", "external_cache_file_not_read");
        }
    }
    BlendJsonAddString(o, a, "status", unresolved ? "unresolved" : (unread.Empty() ? "complete" : "partial"));
    if (!unread.Empty()) {
        BlendJsonAddMember(o, a, "unread", std::move(unread));
    }
}

static void BlendEmitPhysicsInvBag(rapidjson::Value &pjson, rapidjson::Document::AllocatorType &a,
        const char *key,
        const std::vector<Assimp::Blender::ConversionData::PhysicsInvNode> &nodes,
        const std::unordered_map<std::string, int> &nameToIndex) {
    if (nodes.empty() || key == nullptr) {
        return;
    }
    rapidjson::Value bag(rapidjson::kObjectType);
    rapidjson::Value arr(rapidjson::kArrayType);
    for (const auto &node : nodes) {
        int idx = -1;
        const auto it = nameToIndex.find(node.name);
        if (it != nameToIndex.end()) {
            idx = it->second;
        }
        rapidjson::Value o(rapidjson::kObjectType);
        BlendJsonAddInt(o, a, "index", idx);
        if (BlendJsonHasContent(node.json) && node.json.IsObject()) {
            BlendJsonMergeObject(o, a, node.json);
        }
        BlendEmitPhysicsNodeStatus(o, a, idx);
        arr.PushBack(o, a);
    }
    {
        rapidjson::Value nk("nodes", a);
        bag.AddMember(nk, arr, a);
    }
    rapidjson::Value k(key, a);
    pjson.AddMember(k, bag, a);
}

static void BlendAppendLimit(rapidjson::Value &limits, rapidjson::Document::AllocatorType &a,
        const char *axesKey, int axis, float mn, float mx) {
    rapidjson::Value o(rapidjson::kObjectType);
    rapidjson::Value axes(rapidjson::kArrayType);
    axes.PushBack(axis, a);
    BlendJsonAddMember(o, a, axesKey, std::move(axes));
    BlendJsonAddDouble(o, a, "min", mn);
    BlendJsonAddDouble(o, a, "max", mx);
    limits.PushBack(o, a);
}

static void BlendEmitKhrPhysics(rapidjson::Value &pjson, rapidjson::Document::AllocatorType &a,
        Assimp::Blender::ConversionData &conv, const std::unordered_map<std::string, int> &nameToIndex,
        const aiScene *scene) {
    using namespace Assimp::Blender;
    if (conv.khrBodies.empty() && conv.khrJoints.empty()) {
        return;
    }

    // Unique col_groups masks -> collisionFilters (System_N = bit N).
    std::vector<int> filterMasks;
    for (const auto &b : conv.khrBodies) {
        if (std::find(filterMasks.begin(), filterMasks.end(), b.colGroups) == filterMasks.end()) {
            filterMasks.push_back(b.colGroups);
        }
    }
    rapidjson::Value filters(rapidjson::kArrayType);
    for (size_t fi = 0; fi < filterMasks.size(); ++fi) {
        rapidjson::Value filter(rapidjson::kObjectType);
        rapidjson::Value collisionSystems(rapidjson::kArrayType);
        rapidjson::Value collideWith(rapidjson::kArrayType);
        for (int bit = 0; bit < 20; ++bit) {
            if ((filterMasks[fi] & (1 << bit)) == 0) {
                continue;
            }
            char sys[24];
            std::snprintf(sys, sizeof(sys), "System_%d", bit);
            BlendJsonPushString(collisionSystems, a, sys);
            BlendJsonPushString(collideWith, a, sys);
        }
        BlendJsonAddMember(filter, a, "collisionSystems", std::move(collisionSystems));
        BlendJsonAddMember(filter, a, "collideWithSystems", std::move(collideWith));
        filters.PushBack(filter, a);
    }

    rapidjson::Value joints(rapidjson::kArrayType);
    rapidjson::Value jointNodes(rapidjson::kArrayType);
    int emittedJointDefs = 0;
    for (const ConversionData::KhrJointPending &jp : conv.khrJoints) {
        if ((jp.flag & RigidBodyCon::Flag_Enabled) == 0) {
            continue;
        }
        rapidjson::Value limits(rapidjson::kArrayType);
        if (jp.flag & RigidBodyCon::Flag_UseLimitLinX) {
            BlendAppendLimit(limits, a, "linearAxes", 0, jp.limit_lin_x_lower, jp.limit_lin_x_upper);
        }
        if (jp.flag & RigidBodyCon::Flag_UseLimitLinY) {
            BlendAppendLimit(limits, a, "linearAxes", 1, jp.limit_lin_y_lower, jp.limit_lin_y_upper);
        }
        if (jp.flag & RigidBodyCon::Flag_UseLimitLinZ) {
            BlendAppendLimit(limits, a, "linearAxes", 2, jp.limit_lin_z_lower, jp.limit_lin_z_upper);
        }
        if (jp.flag & RigidBodyCon::Flag_UseLimitAngX) {
            BlendAppendLimit(limits, a, "angularAxes", 0, jp.limit_ang_x_lower, jp.limit_ang_x_upper);
        }
        if (jp.flag & RigidBodyCon::Flag_UseLimitAngY) {
            BlendAppendLimit(limits, a, "angularAxes", 1, jp.limit_ang_y_lower, jp.limit_ang_y_upper);
        }
        if (jp.flag & RigidBodyCon::Flag_UseLimitAngZ) {
            BlendAppendLimit(limits, a, "angularAxes", 2, jp.limit_ang_z_lower, jp.limit_ang_z_upper);
        }

        rapidjson::Value drives(rapidjson::kArrayType);
        auto appendSpringDrive = [&](const char *type, int axis, float stiffness, float damping) {
            rapidjson::Value d(rapidjson::kObjectType);
            BlendJsonAddString(d, a, "type", type);
            BlendJsonAddString(d, a, "mode", "force");
            BlendJsonAddInt(d, a, "axis", axis);
            BlendJsonAddDouble(d, a, "positionTarget", 0);
            BlendJsonAddDouble(d, a, "velocityTarget", 0);
            BlendJsonAddDouble(d, a, "stiffness", stiffness);
            BlendJsonAddDouble(d, a, "damping", damping);
            drives.PushBack(d, a);
        };
        if (jp.flag & RigidBodyCon::Flag_UseSpringX) {
            appendSpringDrive("linear", 0, jp.spring_stiffness_x, jp.spring_damping_x);
        }
        if (jp.flag & RigidBodyCon::Flag_UseSpringY) {
            appendSpringDrive("linear", 1, jp.spring_stiffness_y, jp.spring_damping_y);
        }
        if (jp.flag & RigidBodyCon::Flag_UseSpringZ) {
            appendSpringDrive("linear", 2, jp.spring_stiffness_z, jp.spring_damping_z);
        }
        if (jp.flag & RigidBodyCon::Flag_UseSpringAngX) {
            appendSpringDrive("angular", 0, jp.spring_stiffness_ang_x, jp.spring_damping_ang_x);
        }
        if (jp.flag & RigidBodyCon::Flag_UseSpringAngY) {
            appendSpringDrive("angular", 1, jp.spring_stiffness_ang_y, jp.spring_damping_ang_y);
        }
        if (jp.flag & RigidBodyCon::Flag_UseSpringAngZ) {
            appendSpringDrive("angular", 2, jp.spring_stiffness_ang_z, jp.spring_damping_ang_z);
        }
        if (jp.flag & RigidBodyCon::Flag_UseMotorLin) {
            rapidjson::Value d(rapidjson::kObjectType);
            BlendJsonAddString(d, a, "type", "linear");
            BlendJsonAddString(d, a, "mode", "force");
            BlendJsonAddInt(d, a, "axis", 0);
            BlendJsonAddDouble(d, a, "velocityTarget", jp.motor_lin_target_velocity);
            BlendJsonAddDouble(d, a, "maxForce", jp.motor_lin_max_impulse);
            drives.PushBack(d, a);
        }
        if (jp.flag & RigidBodyCon::Flag_UseMotorAng) {
            rapidjson::Value d(rapidjson::kObjectType);
            BlendJsonAddString(d, a, "type", "angular");
            BlendJsonAddString(d, a, "mode", "force");
            BlendJsonAddInt(d, a, "axis", 0);
            BlendJsonAddDouble(d, a, "velocityTarget", jp.motor_ang_target_velocity);
            BlendJsonAddDouble(d, a, "maxForce", jp.motor_ang_max_impulse);
            drives.PushBack(d, a);
        }

        const int defIdx = emittedJointDefs++;
        const char *jointTypeName = "generic";
        switch (jp.type) {
        case RigidBodyCon::Type_Point: jointTypeName = "point"; break;
        case RigidBodyCon::Type_Hinge: jointTypeName = "hinge"; break;
        case RigidBodyCon::Type_Slider: jointTypeName = "slider"; break;
        case RigidBodyCon::Type_6Dof: jointTypeName = "generic"; break;
        case RigidBodyCon::Type_6DofSpring: jointTypeName = "generic"; break;
        case RigidBodyCon::Type_Fixed: jointTypeName = "fixed"; break;
        case RigidBodyCon::Type_Piston: jointTypeName = "slider"; break;
        case RigidBodyCon::Type_Motor: jointTypeName = "generic"; break;
        default: break;
        }
        if (jp.type == RigidBodyCon::Type_Hinge && limits.Empty()) {
            BlendAppendLimit(limits, a, "linearAxes", 0, 0.f, 0.f);
            BlendAppendLimit(limits, a, "linearAxes", 1, 0.f, 0.f);
            BlendAppendLimit(limits, a, "linearAxes", 2, 0.f, 0.f);
            BlendAppendLimit(limits, a, "angularAxes", 1, 0.f, 0.f);
            BlendAppendLimit(limits, a, "angularAxes", 2, 0.f, 0.f);
        }
        rapidjson::Value joint(rapidjson::kObjectType);
        BlendJsonAddMember(joint, a, "limits", std::move(limits));
        BlendJsonAddMember(joint, a, "drives", std::move(drives));
        BlendJsonAddInt(joint, a, "constraintType", jp.type);
        BlendJsonAddString(joint, a, "jointType", jointTypeName);
        BlendJsonAddDouble(joint, a, "breakingThreshold", jp.breaking_threshold);
        joints.PushBack(joint, a);

        int selfIdx = -1;
        int connectedIdx = -1;
        const auto itSelf = nameToIndex.find(jp.constraintName);
        if (itSelf != nameToIndex.end()) {
            selfIdx = itSelf->second;
        }
        const auto itB = nameToIndex.find(jp.ob2Name);
        if (itB != nameToIndex.end()) {
            connectedIdx = itB->second;
        }
        if (selfIdx < 0 || connectedIdx < 0 || connectedIdx == selfIdx) {
            continue;
        }
        const bool enableCol = (jp.flag & RigidBodyCon::Flag_DisableCollisions) == 0;
        rapidjson::Value jnode(rapidjson::kObjectType);
        BlendJsonAddInt(jnode, a, "index", selfIdx);
        BlendJsonAddString(jnode, a, "name", jp.constraintName);
        rapidjson::Value khr(rapidjson::kObjectType);
        rapidjson::Value jattach(rapidjson::kObjectType);
        BlendJsonAddInt(jattach, a, "connectedNode", connectedIdx);
        BlendJsonAddInt(jattach, a, "joint", defIdx);
        BlendJsonAddBool(jattach, a, "enableCollision", enableCol);
        BlendJsonAddMember(khr, a, "joint", std::move(jattach));
        BlendJsonAddMember(jnode, a, "KHR_physics_rigid_bodies", std::move(khr));
        jointNodes.PushBack(jnode, a);
    }

    rapidjson::Value nodes(rapidjson::kArrayType);
    rapidjson::Value colliderMeshes(rapidjson::kArrayType);
    std::set<int> emittedColliderMeshes;
    for (const auto &b : conv.khrBodies) {
        int idx = -1;
        const auto it = nameToIndex.find(b.name);
        if (it != nameToIndex.end()) {
            idx = it->second;
        }
        int filterIdx = -1;
        for (size_t fi = 0; fi < filterMasks.size(); ++fi) {
            if (filterMasks[fi] == b.colGroups) {
                filterIdx = static_cast<int>(fi);
                break;
            }
        }
        rapidjson::Value node(rapidjson::kObjectType);
        BlendJsonAddInt(node, a, "index", idx);
        BlendJsonAddString(node, a, "name", b.name);
        rapidjson::Value khr(rapidjson::kObjectType);
        if (b.isTrigger) {
            rapidjson::Value trigger(rapidjson::kObjectType);
            rapidjson::Value geometry(rapidjson::kObjectType);
            if (b.meshIdx >= 0) {
                BlendJsonAddInt(geometry, a, "mesh", b.meshIdx);
            } else {
                BlendJsonAddInt(geometry, a, "shape", b.shapeIdx);
            }
            BlendJsonAddMember(trigger, a, "geometry", std::move(geometry));
            if (filterIdx >= 0) {
                BlendJsonAddInt(trigger, a, "collisionFilter", filterIdx);
            }
            BlendJsonAddMember(khr, a, "trigger", std::move(trigger));
        } else {
            if (!b.motionType.empty()) {
                rapidjson::Value motion(rapidjson::kObjectType);
                BlendJsonAddString(motion, a, "type", b.motionType);
                BlendJsonAddDouble(motion, a, "mass", b.mass);
                BlendJsonAddMember(khr, a, "motion", std::move(motion));
            }
            rapidjson::Value collider(rapidjson::kObjectType);
            rapidjson::Value geometry(rapidjson::kObjectType);
            if (b.meshIdx >= 0) {
                BlendJsonAddBool(geometry, a, "convexHull", b.convexHull);
                BlendJsonAddInt(geometry, a, "mesh", b.meshIdx);
            } else {
                BlendJsonAddInt(geometry, a, "shape", b.shapeIdx);
            }
            BlendJsonAddMember(collider, a, "geometry", std::move(geometry));
            BlendJsonAddInt(collider, a, "physicsMaterial", b.matIdx);
            if (filterIdx >= 0) {
                BlendJsonAddInt(collider, a, "collisionFilter", filterIdx);
            }
            BlendJsonAddMember(khr, a, "collider", std::move(collider));
        }
        BlendJsonAddMember(node, a, "KHR_physics_rigid_bodies", std::move(khr));
        nodes.PushBack(node, a);

        if (b.meshIdx >= 0 && emittedColliderMeshes.insert(b.meshIdx).second && scene != nullptr &&
                b.meshIdx < static_cast<int>(scene->mNumMeshes) && scene->mMeshes != nullptr) {
            const aiMesh *am = scene->mMeshes[static_cast<unsigned int>(b.meshIdx)];
            BlendAppendColliderMeshSoup(colliderMeshes, a, b.meshIdx, b.name.c_str(), am);
        }
    }
    for (rapidjson::SizeType ji = 0; ji < jointNodes.Size(); ++ji) {
        nodes.PushBack(jointNodes[ji], a);
    }

    if (BlendJsonHasContent(conv.khrShapes)) {
        rapidjson::Value shapesExt(rapidjson::kObjectType);
        BlendJsonAddCopied(shapesExt, a, "shapes", conv.khrShapes);
        BlendJsonAddMember(pjson, a, "KHR_implicit_shapes", std::move(shapesExt));
    }
    {
        rapidjson::Value rb(rapidjson::kObjectType);
        BlendJsonAddCopied(rb, a, "physicsMaterials", conv.khrMaterials);
        BlendJsonAddMember(rb, a, "collisionFilters", std::move(filters));
        BlendJsonAddMember(rb, a, "physicsJoints", std::move(joints));
        BlendJsonAddMember(pjson, a, "KHR_physics_rigid_bodies", std::move(rb));
    }
    BlendJsonAddMember(pjson, a, "nodes", std::move(nodes));
    if (BlendJsonHasContent(colliderMeshes)) {
        rapidjson::Value cm(rapidjson::kObjectType);
        BlendJsonAddMember(cm, a, "meshes", std::move(colliderMeshes));
        BlendJsonAddMember(pjson, a, "KHR_physics_collider_meshes", std::move(cm));
    }
}

/** DNA Particle MTex mapto bits (eParticleTextureInfluence) - not material MAP_*. */
enum BlendParticleMapto : int {
    BlendPamap_Time = 1 << 0,
    BlendPamap_Life = 1 << 1,
    BlendPamap_Dens = 1 << 2,
    BlendPamap_Size = 1 << 3,
    BlendPamap_Length = 1 << 4,
    BlendPamap_IVel = 1 << 5,
    BlendPamap_Field = 1 << 6,
    BlendPamap_Clump = 1 << 7,
    BlendPamap_KinkFreq = 1 << 8,
    BlendPamap_Rough = 1 << 9,
    BlendPamap_Gravity = 1 << 10,
    BlendPamap_Damp = 1 << 11,
    BlendPamap_KinkAmp = 1 << 12,
    BlendPamap_Twist = 1 << 13,
};

/** DNA eMTex_TexCo - TEXCO_UV bit (makesdna DNA_material_types.h). */
enum BlendMTexTexCo : int {
    BlendTexco_UV = 1 << 4,
};

/** Build comma-separated PAMAP labels from DNA mapto bits (key=value meta; no JSON). */
static std::string BlendParticleInfluenceLabels(int mapBits) {
    std::string out;
    auto add = [&](int bit, const char *name) {
        if ((mapBits & bit) == 0) {
            return;
        }
        if (!out.empty()) {
            out += ',';
        }
        out += name;
    };
    add(BlendPamap_Time, "time");
    add(BlendPamap_Life, "life");
    add(BlendPamap_Dens, "density");
    add(BlendPamap_Size, "size");
    add(BlendPamap_Length, "length");
    add(BlendPamap_IVel, "ivel");
    add(BlendPamap_Field, "field");
    add(BlendPamap_Clump, "clump");
    add(BlendPamap_KinkFreq, "kinkFreq");
    add(BlendPamap_Rough, "rough");
    add(BlendPamap_Gravity, "gravity");
    add(BlendPamap_Damp, "damp");
    add(BlendPamap_KinkAmp, "kinkAmp");
    add(BlendPamap_Twist, "twist");
    return out;
}

/** $tex.blend.usage labels for ParticleSettings MTex (inventory parity with body mats). */
static std::string BlendParticleUsageLabels(int mapBits) {
    std::string out;
    auto add = [&](int bit, const char *name) {
        if ((mapBits & bit) == 0) {
            return;
        }
        if (!out.empty()) {
            out += ',';
        }
        out += name;
    };
    add(BlendPamap_Time, "particleTime");
    add(BlendPamap_Life, "particleLife");
    add(BlendPamap_Dens, "particleDensity");
    add(BlendPamap_Size, "particleSize");
    add(BlendPamap_Length, "particleLength");
    add(BlendPamap_IVel, "particleIVel");
    add(BlendPamap_Field, "particleField");
    add(BlendPamap_Clump, "particleClump");
    add(BlendPamap_KinkFreq, "particleKinkFreq");
    add(BlendPamap_Rough, "particleRough");
    add(BlendPamap_Gravity, "particleGravity");
    add(BlendPamap_Damp, "particleDamp");
    add(BlendPamap_KinkAmp, "particleKinkAmp");
    add(BlendPamap_Twist, "particleTwist");
    return out;
}

/**
 * 0al4: DNA ParticleSettings.mtex[] -> typed aiMaterial ($tex.file + key=value meta).
 * Sidecar textures[] decommissioned - Host binds via typedMaterial / meta.
 */
static void BlendEmitParticleTypedMTexMaterials(Assimp::Blender::ConversionData &conv) {
    using namespace Assimp::Blender;
    for (const ParticleSettings *part : conv.pendingParticleMtex) {
        if (part == nullptr || part->id.name[2] == '\0') {
            continue;
        }
        const std::string settingsName = BlendBoundedString(part->id.name + 2, MaxNameLen - 2);
        // Dedupe by material name (shared ParticleSettings across systems).
        bool already = false;
        for (const aiMaterial *existing : conv.materials.get()) {
            if (existing == nullptr) {
                continue;
            }
            aiString en;
            if (existing->Get(AI_MATKEY_NAME, en) == AI_SUCCESS &&
                    std::strcmp(en.C_Str(), settingsName.c_str()) == 0) {
                already = true;
                break;
            }
        }
        if (already) {
            continue;
        }

        for (size_t i = 0; i < sizeof(conv.next_texture) / sizeof(conv.next_texture[0]); ++i) {
            conv.next_texture[i] = 0;
        }

        aiMaterial *mout = new aiMaterial();
        aiString matName(settingsName);
        mout->AddProperty(&matName, AI_MATKEY_NAME);
        {
            // Presence marker: this mat carries Particle MTex maps (not Looks BASE/NORMAL).
            const int isPs = 1;
            mout->AddProperty(&isPs, 1, "$mat.blend.particleSettings", 0, 0);
            aiString psName(settingsName);
            mout->AddProperty(&psName, "$mat.blend.particleSettingsName", 0, 0);
        }

        const aiTextureType texType = aiTextureType_UNKNOWN;
        unsigned emitted = 0;
        for (size_t ti = 0; ti < sizeof(part->mtex) / sizeof(part->mtex[0]); ++ti) {
            if (!part->mtex[ti] || !part->mtex[ti]->tex || !part->mtex[ti]->tex->ima) {
                continue;
            }
            const MTex &mtx = *part->mtex[ti];
            const Image *img = mtx.tex->ima.get();
            aiString embedName;
            if (!BlendEnsureEmbeddedImage(img, conv, embedName)) {
                continue;
            }
            const unsigned slot = conv.next_texture[texType]++;
            mout->AddProperty(&embedName, AI_MATKEY_TEXTURE(texType, slot));

            const int mapBits = static_cast<int>(mtx.mapto);
            const std::string influences = BlendParticleInfluenceLabels(mapBits);
            const std::string usageLabels = BlendParticleUsageLabels(mapBits);
            // UNKNOWN typed slot: usage + mapto so Host can parse density/length/... later.
            // usage uses particle* labels; particleInfluence keeps short DNA names.
            const char *usageLabel = usageLabels.empty() ? "particle" : usageLabels.c_str();
            BlendEmitTexUsageMeta(mout, texType, slot, usageLabel, mapBits, true, mtx.uvname);
            BlendEmitUvTransformFromMTex(mout, texType, slot, mtx);
            {
                const int dnaSlot = static_cast<int>(ti);
                mout->AddProperty(&dnaSlot, 1, "$tex.blend.mtexSlot", texType, slot);
            }
            if (!influences.empty()) {
                aiString inf(influences);
                mout->AddProperty(&inf, "$tex.blend.particleInfluence", texType, slot);
            }
            if (mtx.hasPadensfac) {
                mout->AddProperty(&mtx.padensfac, 1, "$tex.blend.densityFac", texType, slot);
            }
            if (mtx.hasBlendtype) {
                const int bt = static_cast<int>(mtx.blendtype);
                mout->AddProperty(&bt, 1, "$tex.blend.blendtype", texType, slot);
            }
            if (mtx.hasDefVar) {
                mout->AddProperty(&mtx.def_var, 1, "$tex.blend.defVar", texType, slot);
            }
            if (mtx.hasLengthfac) {
                mout->AddProperty(&mtx.lengthfac, 1, "$tex.blend.lengthFac", texType, slot);
            }
            if (mtx.hasTimefac) {
                mout->AddProperty(&mtx.timefac, 1, "$tex.blend.timeFac", texType, slot);
            }
            if (mtx.hasLifefac) {
                mout->AddProperty(&mtx.lifefac, 1, "$tex.blend.lifeFac", texType, slot);
            }
            if (mtx.hasSizefac) {
                mout->AddProperty(&mtx.sizefac, 1, "$tex.blend.sizeFac", texType, slot);
            }
            // UVWSRC when DNA TEXCO_UV (named uvname or default/render UV after active_rnd).
            // BlendFindUvIndex returns -1 if unresolved - never invent UV0 when missing.
            {
                bool resolveUv = false;
                if (mtx.hasTexco) {
                    resolveUv = (mtx.texco & BlendTexco_UV) != 0;
                } else if (mtx.uvname[0] != '\0') {
                    // Older DNA without texco: named UV still means UV mapping.
                    resolveUv = true;
                }
                if (resolveUv) {
                    const int uvIndex = BlendFindUvIndex(conv, 0u, mtx.uvname);
                    BlendEmitUvWsrc(mout, texType, slot, uvIndex);
                }
            }
            ++emitted;
        }
        if (emitted == 0) {
            delete mout;
            continue;
        }
        conv.materials->push_back(mout);
        conv.materialSidecarJson.emplace_back();
    }
    conv.pendingParticleMtex.clear();
}

static const char *BlendParticleVgSlotName(int slot) {
    using Assimp::Blender::ParticleSystem;
    switch (slot) {
    case ParticleSystem::VG_Density: return "density";
    case ParticleSystem::VG_Vel: return "velocity";
    case ParticleSystem::VG_Length: return "length";
    case ParticleSystem::VG_Clump: return "clump";
    case ParticleSystem::VG_Kink: return "kink";
    case ParticleSystem::VG_Rough1: return "rough1";
    case ParticleSystem::VG_Rough2: return "rough2";
    case ParticleSystem::VG_RoughE: return "rough_end";
    case ParticleSystem::VG_Size: return "size";
    case ParticleSystem::VG_Tan: return "tangent";
    case ParticleSystem::VG_Rot: return "rotation";
    case ParticleSystem::VG_Effector: return "effector";
    case ParticleSystem::VG_Twist: return "twist";
    default: return nullptr;
    }
}

/** Resolve deform-group names: Mesh.vertex_group_names preferred, else Object.defbase. */
static void BlendCollectDeformGroupNames(const Assimp::Blender::Object *obj,
        const Assimp::Blender::Mesh *mesh, std::vector<std::string> &out) {
    out.clear();
    auto walk = [&out](const Assimp::Blender::ListBase &lb) {
        BlendPtrVisit groups;
        for (const Assimp::Blender::bDeformGroup *dg =
                        static_cast<const Assimp::Blender::bDeformGroup *>(lb.first.get());
                dg != nullptr && groups.enter(dg);
                dg = static_cast<const Assimp::Blender::bDeformGroup *>(dg->next.get())) {
            out.emplace_back(dg->name[0] ? dg->name : "");
        }
    };
    if (mesh != nullptr && mesh->vertex_group_names.first) {
        walk(mesh->vertex_group_names);
    }
    if (out.empty() && obj != nullptr && obj->defbase.first) {
        walk(obj->defbase);
    }
}

static float BlendVertDeformWeight(const Assimp::Blender::Mesh &mesh, int vertIdx, int defNr) {
    if (vertIdx < 0 || static_cast<size_t>(vertIdx) >= mesh.dvert.size() || defNr < 0) {
        return 0.f;
    }
    const Assimp::Blender::MDeformVert &dv = mesh.dvert[static_cast<size_t>(vertIdx)];
    for (size_t i = 0; i < dv.dw.size(); ++i) {
        if (dv.dw[i].def_nr == defNr) {
            return dv.dw[i].weight;
        }
    }
    return 0.f;
}

/**
 * 0al67: continuous per-vert dens weights from DNA MDeformVert (PSYS_VG_DENSITY).
 * Size = emitter Mesh.mvert count; verts without a weight entry are 0 (DNA absent).
 * Omit caller-side when dens VG unread - do not invent an all-zero array without VG.
 */
static bool BlendDensByVertFromVgroup(const Assimp::Blender::Mesh &mesh, int defNr, bool invert,
        std::vector<float> &densByVert) {
    densByVert.clear();
    if (defNr < 0 || mesh.mvert.empty() || mesh.dvert.empty()) {
        return false;
    }
    densByVert.resize(mesh.mvert.size(), 0.f);
    for (size_t vi = 0; vi < mesh.mvert.size(); ++vi) {
        float w = 0.f;
        if (vi < mesh.dvert.size()) {
            w = BlendVertDeformWeight(mesh, static_cast<int>(vi), defNr);
        }
        if (invert) {
            w = 1.f - w;
        }
        densByVert[vi] = w;
    }
    return true;
}

/** Area-average poly/face density weight from DNA dvert (Presence; no invent). */
static bool BlendFaceDensityFromVgroup(const Assimp::Blender::Mesh &mesh, int defNr, bool invert,
        std::vector<int> &faceMask, std::vector<float> &faceDensity) {
    faceMask.clear();
    faceDensity.clear();
    if (defNr < 0 || mesh.dvert.empty()) {
        return false;
    }
    auto pushFace = [&](int faceIdx, const int *vids, int nvid) {
        if (nvid <= 0) {
            return;
        }
        float sum = 0.f;
        for (int i = 0; i < nvid; ++i) {
            float w = BlendVertDeformWeight(mesh, vids[i], defNr);
            if (invert) {
                w = 1.f - w;
            }
            sum += w;
        }
        const float avg = sum / static_cast<float>(nvid);
        if (avg > 0.f) {
            faceMask.push_back(faceIdx);
            faceDensity.push_back(avg);
        }
    };
    if (!mesh.mpoly.empty() && !mesh.mloop.empty()) {
        for (size_t pi = 0; pi < mesh.mpoly.size(); ++pi) {
            const Assimp::Blender::MPoly &p = mesh.mpoly[pi];
            if (p.totloop < 3 || p.loopstart < 0) {
                continue;
            }
            std::vector<int> vids;
            vids.reserve(static_cast<size_t>(p.totloop));
            for (int li = 0; li < p.totloop; ++li) {
                const size_t lidx = static_cast<size_t>(p.loopstart + li);
                if (lidx >= mesh.mloop.size()) {
                    vids.clear();
                    break;
                }
                vids.push_back(mesh.mloop[lidx].v);
            }
            if (!vids.empty()) {
                pushFace(static_cast<int>(pi), vids.data(), static_cast<int>(vids.size()));
            }
        }
    } else if (!mesh.mface.empty()) {
        for (size_t fi = 0; fi < mesh.mface.size(); ++fi) {
            const Assimp::Blender::MFace &f = mesh.mface[fi];
            int vids[4] = { f.v1, f.v2, f.v3, f.v4 };
            const int n = (f.v4 != 0) ? 4 : 3;
            pushFace(static_cast<int>(fi), vids, n);
        }
    } else {
        return false;
    }
    return !faceMask.empty();
}

/** DNA mesh-local average face normal (Presence for 0ak eye shells; no invent flip). */
static bool BlendMeshRestAvgNormal(const Assimp::Blender::Mesh &mesh, float out[3]) {
    out[0] = out[1] = out[2] = 0.f;
    size_t count = 0;
    auto accum = [&](float ax, float ay, float az, float bx, float by, float bz, float cx, float cy, float cz) {
        const float abx = bx - ax, aby = by - ay, abz = bz - az;
        const float acx = cx - ax, acy = cy - ay, acz = cz - az;
        float nx = aby * acz - abz * acy;
        float ny = abz * acx - abx * acz;
        float nz = abx * acy - aby * acx;
        const float len = std::sqrt(nx * nx + ny * ny + nz * nz);
        if (len <= 1e-20f) {
            return;
        }
        out[0] += nx / len;
        out[1] += ny / len;
        out[2] += nz / len;
        ++count;
    };
    auto vert = [&](int i, float &x, float &y, float &z) -> bool {
        if (i < 0 || static_cast<size_t>(i) >= mesh.mvert.size()) {
            return false;
        }
        x = mesh.mvert[static_cast<size_t>(i)].co[0];
        y = mesh.mvert[static_cast<size_t>(i)].co[1];
        z = mesh.mvert[static_cast<size_t>(i)].co[2];
        return true;
    };
    if (!mesh.mpoly.empty() && !mesh.mloop.empty()) {
        for (const Assimp::Blender::MPoly &p : mesh.mpoly) {
            if (p.totloop < 3 || p.loopstart < 0) {
                continue;
            }
            float x0, y0, z0, x1, y1, z1, x2, y2, z2;
            const size_t l0 = static_cast<size_t>(p.loopstart);
            if (l0 + 2 >= mesh.mloop.size()) {
                continue;
            }
            if (!vert(mesh.mloop[l0].v, x0, y0, z0) || !vert(mesh.mloop[l0 + 1].v, x1, y1, z1) ||
                    !vert(mesh.mloop[l0 + 2].v, x2, y2, z2)) {
                continue;
            }
            accum(x0, y0, z0, x1, y1, z1, x2, y2, z2);
        }
    } else {
        for (const Assimp::Blender::MFace &f : mesh.mface) {
            float x0, y0, z0, x1, y1, z1, x2, y2, z2;
            if (!vert(f.v1, x0, y0, z0) || !vert(f.v2, x1, y1, z1) || !vert(f.v3, x2, y2, z2)) {
                continue;
            }
            accum(x0, y0, z0, x1, y1, z1, x2, y2, z2);
        }
    }
    if (count == 0) {
        return false;
    }
    out[0] /= static_cast<float>(count);
    out[1] /= static_cast<float>(count);
    out[2] /= static_cast<float>(count);
    const float len = std::sqrt(out[0] * out[0] + out[1] * out[1] + out[2] * out[2]);
    if (len <= 1e-20f) {
        return false;
    }
    out[0] /= len;
    out[1] /= len;
    out[2] /= len;
    return true;
}

/**
 * NodesModifierData Presence: stored IDProperty payload + socket labels from node_group.inputs.
 * No name-score for solver kind; 0ap convenience keys are DNA socket labels only.
 */
static void BlendAppendNodesModifierPresence(rapidjson::Value &settings,
        rapidjson::Document::AllocatorType &a, const Assimp::Blender::NodesModifierData &nmd) {
    using Assimp::Blender::bNodeSocket;
    using Assimp::Blender::bNodeTree;
    using Assimp::Blender::ElemBase;
    using Assimp::Blender::IDProperty;

    if (nmd.node_group && nmd.node_group->id.name[0] != '\0') {
        BlendJsonAddStringN(settings, a, "node_group", nmd.node_group->id.name + 2, MaxNameLen - 2);
    }
    if (nmd.present.count("flag") != 0) {
        BlendJsonAddInt(settings, a, "flag", static_cast<int>(static_cast<unsigned char>(nmd.flag)));
    }
    if (nmd.present.count("bake_target") != 0) {
        BlendJsonAddInt(settings, a, "bake_target", static_cast<int>(nmd.bake_target));
    }
    if (nmd.present.count("settings_legacy") != 0) {
        BlendJsonAddString(settings, a, "settingsField", "settings_legacy");
    } else if (nmd.present.count("settings") != 0) {
        BlendJsonAddString(settings, a, "settingsField", "settings");
    }

    const IDProperty *root = nmd.settings.properties.get();
    if (root == nullptr) {
        return;
    }
    {
        rapidjson::Value props;
        if (root->type == IDProperty::Type_Group) {
            if (BlendIdPropGroupToObject(root, props, a) && props.IsObject() && props.MemberCount() > 0) {
                BlendJsonAddMember(settings, a, "properties", std::move(props));
            }
        } else if (root->name[0] != '\0') {
            rapidjson::Value one(rapidjson::kObjectType);
            rapidjson::Value childVal;
            if (BlendIdPropToRapidJson(root, childVal, a)) {
                rapidjson::Value k(root->name, a);
                one.AddMember(k, childVal, a);
                BlendJsonAddMember(settings, a, "properties", std::move(one));
            }
        }
    }
    const ElemBase *childFirst = nullptr;
    if (root->type == IDProperty::Type_Group) {
        childFirst = root->data.group.first.get();
    } else if (BlendDnaCStrStartsWith(root->name, "Input_") ||
               BlendDnaCStrStartsWith(root->name, "Socket_")) {
        childFirst = root;
    }
    if (childFirst == nullptr) {
        return;
    }

    // identifier (Input_N / Socket_N) -> socket display name from DNA (no invent).
    std::unordered_map<std::string, std::string> idToLabel;
    if (nmd.node_group) {
        const bNodeTree &tree = *nmd.node_group;
        auto addSock = [&](const bNodeSocket *sock) {
            if (sock != nullptr && sock->identifier[0] != '\0' && sock->name[0] != '\0') {
                idToLabel[sock->identifier] = sock->name;
            }
        };
        BlendPtrVisit socks;
        for (const ElemBase *e = tree.inputs.first.get(); e != nullptr && socks.enter(e);) {
            const bNodeSocket *sock = BlendCastSocket(e);
            if (sock == nullptr) {
                break;
            }
            addSock(sock);
            e = sock->next.get();
        }
        BlendPtrVisit nodes;
        for (const ElemBase *ne = tree.nodes.first.get(); ne != nullptr && nodes.enter(ne);) {
            const bNode *node = BlendCastNode(ne);
            if (node == nullptr) {
                break;
            }
            if (BlendNodeIsGroupInput(*node)) {
                BlendPtrVisit outs;
                for (const ElemBase *se = node->outputs.first.get(); se != nullptr && outs.enter(se);) {
                    const bNodeSocket *sock = BlendCastSocket(se);
                    if (sock == nullptr) {
                        break;
                    }
                    addSock(sock);
                    se = sock->next.get();
                }
            }
            ne = node->next.get();
        }
    }

    struct NamedVal {
        std::string label;
        const IDProperty *prop;
    };
    std::vector<NamedVal> vals;
    BlendPtrVisit props;
    for (const ElemBase *e = childFirst; e != nullptr && props.enter(e);) {
        const IDProperty *prop = static_cast<const IDProperty *>(e);
        const char *ident = prop->name;
        if (ident[0] == '\0' || BlendDnaCStrContains(prop->name, "_use_attribute") ||
                BlendDnaCStrContains(prop->name, "_attribute_name")) {
            e = prop->next.get();
            continue;
        }
        NamedVal nv;
        auto it = idToLabel.find(ident);
        nv.label = (it != idToLabel.end()) ? it->second : std::string(ident);
        nv.prop = prop;
        vals.push_back(std::move(nv));
        e = prop->next.get();
    }
    if (vals.empty()) {
        return;
    }

    bool haveAttract = false;
    float attractStrength = 0.f;
    bool haveGravity = false;
    float gravity[3] = { 0.f, 0.f, 0.f };
    bool havePhysNewtonian = false;
    bool haveTotpart = false;
    int totpart = 0;
    bool haveEmissionDensity = false;
    float emissionDensity = 0.f;
    bool haveLifetime = false;
    int lifetime = 0;

    rapidjson::Value inputs(rapidjson::kObjectType);
    for (const NamedVal &nv : vals) {
        const IDProperty &p = *nv.prop;
        const std::string &key = nv.label;
        rapidjson::Value val;
        if (p.type == IDProperty::Type_Int) {
            val.SetInt(p.data.val);
            if (key == "Count" || key == "Amount" || key == "Number") {
                haveTotpart = true;
                totpart = p.data.val;
            }
            if (key == "Lifetime") {
                haveLifetime = true;
                lifetime = p.data.val;
            }
        } else if (p.type == IDProperty::Type_Float) {
            float f = 0.f;
            std::memcpy(&f, &p.data.val, sizeof(float));
            val.SetFloat(f);
            if (key == "Attraction Strength") {
                haveAttract = true;
                attractStrength = f;
            }
            if (key == "Emission Density") {
                haveEmissionDensity = true;
                emissionDensity = f;
            }
            if (key == "Count" || key == "Amount" || key == "Number") {
                haveTotpart = true;
                totpart = static_cast<int>(f);
            }
            if (key == "Lifetime") {
                haveLifetime = true;
                lifetime = static_cast<int>(f);
            }
        } else if (p.type == IDProperty::Type_Array) {
            if (!p.hasArray) {
                val.SetNull();
            } else if (!p.floatArray.empty()) {
                val.SetArray();
                for (float x : p.floatArray) {
                    val.PushBack(x, a);
                }
                if (key == "Gravity" && p.floatArray.size() >= 3) {
                    haveGravity = true;
                    gravity[0] = p.floatArray[0];
                    gravity[1] = p.floatArray[1];
                    gravity[2] = p.floatArray[2];
                    havePhysNewtonian = true;
                }
            } else if (!p.doubleArray.empty()) {
                val.SetArray();
                for (double x : p.doubleArray) {
                    val.PushBack(x, a);
                }
                if (key == "Gravity" && p.doubleArray.size() >= 3) {
                    haveGravity = true;
                    gravity[0] = static_cast<float>(p.doubleArray[0]);
                    gravity[1] = static_cast<float>(p.doubleArray[1]);
                    gravity[2] = static_cast<float>(p.doubleArray[2]);
                    havePhysNewtonian = true;
                }
            } else if (!p.intArray.empty()) {
                val.SetArray();
                for (int x : p.intArray) {
                    val.PushBack(x, a);
                }
            } else {
                val.SetArray();
            }
        } else if (p.type == IDProperty::Type_String) {
            if (p.subtype == 1 && p.hasString) {
                val.SetArray();
                for (unsigned char c : p.str)
                    val.PushBack(static_cast<unsigned>(c), a);
            } else if (p.hasString && p.subtype == 0) {
                val.SetString(p.str.c_str(), static_cast<rapidjson::SizeType>(p.str.size()), a);
            } else {
                val.SetNull();
            }
        } else if (p.type == IDProperty::Type_Double) {
            if (!BlendIdPropToRapidJson(&p, val, a)) {
                val.SetNull();
            }
        } else {
            if (!BlendIdPropToRapidJson(&p, val, a)) {
                val.SetNull();
            }
        }
        std::string jsonKey = key;
        if (inputs.HasMember(jsonKey.c_str())) {
            jsonKey = nv.prop->name;
        }
        rapidjson::Value k(jsonKey.c_str(), a);
        inputs.AddMember(k, val, a);
    }
    BlendJsonAddMember(settings, a, "inputs", std::move(inputs));
    if (haveTotpart) {
        BlendJsonAddInt(settings, a, "totpart", totpart);
    }
    if (haveEmissionDensity) {
        BlendJsonAddDouble(settings, a, "emissionDensity", emissionDensity);
    }
    if (haveLifetime) {
        BlendJsonAddInt(settings, a, "lifetime", lifetime);
    }
    if (haveAttract) {
        BlendJsonAddDouble(settings, a, "attractionStrength", attractStrength);
        BlendJsonAddString(settings, a, "forcefield_kind", "attraction");
    }
    if (haveGravity) {
        BlendJsonAddFloat3(settings, a, "gravity", gravity[0], gravity[1], gravity[2]);
    }
    if (havePhysNewtonian) {
        BlendJsonAddString(settings, a, "phys_kind", "newtonian");
    }
}

/** DNA ModifierData.type -> short ASCII label (Presence; unknown -> typeN). */
static void BlendModifierTypeLabel(int type, char out[32]) {
    using namespace Assimp::Blender;
    const char *lab = nullptr;
    switch (type) {
    case ModifierData::eModifierType_None: lab = "None"; break;
    case ModifierData::eModifierType_Subsurf: lab = "Subsurf"; break;
    case ModifierData::eModifierType_Lattice: lab = "Lattice"; break;
    case ModifierData::eModifierType_Curve: lab = "Curve"; break;
    case ModifierData::eModifierType_Build: lab = "Build"; break;
    case ModifierData::eModifierType_Mirror: lab = "Mirror"; break;
    case ModifierData::eModifierType_Decimate: lab = "Decimate"; break;
    case ModifierData::eModifierType_Wave: lab = "Wave"; break;
    case ModifierData::eModifierType_Armature: lab = "Armature"; break;
    case ModifierData::eModifierType_Hook: lab = "Hook"; break;
    case ModifierData::eModifierType_Softbody: lab = "Softbody"; break;
    case ModifierData::eModifierType_Boolean: lab = "Boolean"; break;
    case ModifierData::eModifierType_Array: lab = "Array"; break;
    case ModifierData::eModifierType_EdgeSplit: lab = "EdgeSplit"; break;
    case ModifierData::eModifierType_Displace: lab = "Displace"; break;
    case ModifierData::eModifierType_UVProject: lab = "UVProject"; break;
    case ModifierData::eModifierType_Smooth: lab = "Smooth"; break;
    case ModifierData::eModifierType_Cast: lab = "Cast"; break;
    case ModifierData::eModifierType_MeshDeform: lab = "MeshDeform"; break;
    case ModifierData::eModifierType_ParticleSystem: lab = "ParticleSystem"; break;
    case ModifierData::eModifierType_ParticleInstance: lab = "ParticleInstance"; break;
    case ModifierData::eModifierType_Explode: lab = "Explode"; break;
    case ModifierData::eModifierType_Cloth: lab = "Cloth"; break;
    case ModifierData::eModifierType_Collision: lab = "Collision"; break;
    case ModifierData::eModifierType_Bevel: lab = "Bevel"; break;
    case ModifierData::eModifierType_Shrinkwrap: lab = "Shrinkwrap"; break;
    case ModifierData::eModifierType_Fluidsim: lab = "Fluidsim"; break;
    case ModifierData::eModifierType_Mask: lab = "Mask"; break;
    case ModifierData::eModifierType_SimpleDeform: lab = "SimpleDeform"; break;
    case ModifierData::eModifierType_Multires: lab = "Multires"; break;
    case ModifierData::eModifierType_Smoke: lab = "Smoke"; break;
    case ModifierData::eModifierType_Solidify: lab = "Solidify"; break;
    case ModifierData::eModifierType_Ocean: lab = "Ocean"; break;
    case ModifierData::eModifierType_DynamicPaint: lab = "DynamicPaint"; break;
    case ModifierData::eModifierType_MeshCache: lab = "MeshCache"; break;
    case ModifierData::eModifierType_MeshSequenceCache: lab = "MeshSequenceCache"; break;
    case ModifierData::eModifierType_CorrectiveSmooth: lab = "CorrectiveSmooth"; break;
    case ModifierData::eModifierType_SurfaceDeform: lab = "SurfaceDeform"; break;
    case ModifierData::eModifierType_WeightedNormal: lab = "WeightedNormal"; break;
    case ModifierData::eModifierType_LaplacianDeform: lab = "LaplacianDeform"; break;
    case ModifierData::eModifierType_DataTransfer: lab = "DataTransfer"; break;
    case ModifierData::eModifierType_NormalEdit: lab = "NormalEdit"; break;
    case ModifierData::eModifierType_Fluid: lab = "Fluid"; break;
    case ModifierData::eModifierType_Nodes: lab = "Nodes"; break;
    default: break;
    }
    if (lab != nullptr) {
        BlendCopyCStr(out, 32, lab, 32);
        return;
    }
    std::snprintf(out, 32, "type%d", type);
}

static bool BlendHayContains(const char *hay, size_t hayMax, const char *needle) {
    if (hay == nullptr || needle == nullptr || needle[0] == '\0' || hayMax == 0) {
        return false;
    }
    const size_t hayLen = BlendStrnlen(hay, hayMax);
    if (hayLen == hayMax) {
        return false;
    }
    std::string a(hay, hayLen), b(needle);
    for (char &c : a) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    for (char &c : b) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return a.find(b) != std::string::npos;
}

/**
 * Shared Geometry Nodes bag routing for stack metadata and Collect.
 * Name heuristic only (modifier + owning object); no Depsgraph.
 */
static void BlendClassifyNodesModifierBag(const char *modName, const char *objName,
        const char *&emitClass, const char *&bagKey, bool &gnBlast) {
    gnBlast = false;
    bagKey = nullptr;
    auto hit = [&](const char *needle) -> bool {
        return BlendHayContains(modName, 32, needle) || BlendHayContains(objName, MaxNameLen - 2, needle);
    };
    if (hit("fractur") || hit("blast") || hit("shatter") || BlendHayContains(modName, 32, "cut") ||
            BlendHayContains(modName, 32, "break")) {
        emitClass = "unreadable";
        gnBlast = true;
        return;
    }
    if (hit("cloth")) {
        emitClass = "deferred";
        bagKey = "cloth";
        return;
    }
    if (hit("soft") || BlendHayContains(objName, MaxNameLen - 2, "pudding") ||
            BlendHayContains(objName, MaxNameLen - 2, "jiggle")) {
        emitClass = "deferred";
        bagKey = "softbody";
        return;
    }
    if (hit("fluid") || hit("smoke") || BlendHayContains(modName, 32, "liquid")) {
        emitClass = "deferred";
        bagKey = "fluid";
        return;
    }
    if (hit("particle") || hit("emitter") || BlendHayContains(modName, 32, "hair")) {
        emitClass = "deferred";
        bagKey = "particles";
        return;
    }
    emitClass = "deferred";
    bagKey = "nodes";
}

/**
 * Classify DNA modifier for Host: applied (baked into aiMesh), deferred (Physics bag),
 * or unreadable (skipped[] only - no invent).
 */
static void BlendClassifyModifierEmit(int type, const char *modName, const char *objName,
        const char *&emitClass, const char *&bagKey, bool &gnBlastUnreadable) {
    using namespace Assimp::Blender;
    emitClass = "unreadable";
    bagKey = nullptr;
    gnBlastUnreadable = false;
    if (type == ModifierData::eModifierType_Mirror || type == ModifierData::eModifierType_Subsurf ||
            type == ModifierData::eModifierType_Bevel) {
        // Topology-changing: not baked, the Host evaluates from the emitted modifier payload.
        emitClass = "deferred";
        if (type != ModifierData::eModifierType_Bevel) {
            bagKey = "skinning_binding";
        }
        return;
    }
    switch (type) {
    case ModifierData::eModifierType_Softbody:
        emitClass = "deferred";
        bagKey = "softbody";
        return;
    case ModifierData::eModifierType_Cloth:
        emitClass = "deferred";
        bagKey = "cloth";
        return;
    case ModifierData::eModifierType_Fluidsim:
    case ModifierData::eModifierType_Fluid:
        emitClass = "deferred";
        bagKey = "fluid";
        return;
    case ModifierData::eModifierType_Smoke:
        emitClass = "deferred";
        bagKey = "smoke";
        return;
    case ModifierData::eModifierType_ParticleSystem:
        emitClass = "deferred";
        bagKey = "particles";
        return;
    case ModifierData::eModifierType_Explode:
        emitClass = "deferred";
        bagKey = "blast";
        return;
    case ModifierData::eModifierType_Ocean:
        emitClass = "deferred";
        bagKey = "ocean";
        return;
    case ModifierData::eModifierType_DynamicPaint:
        emitClass = "deferred";
        bagKey = "dynamic_paint";
        return;
    case ModifierData::eModifierType_Solidify:
        emitClass = "deferred";
        bagKey = "solidify";
        return;
    case ModifierData::eModifierType_MeshCache:
        emitClass = "deferred";
        bagKey = "mesh_cache";
        return;
    case ModifierData::eModifierType_MeshSequenceCache:
        emitClass = "deferred";
        bagKey = "mesh_sequence_cache";
        return;
    case ModifierData::eModifierType_Collision:
        emitClass = "deferred";
        bagKey = "collision";
        return;
    case ModifierData::eModifierType_Curve:
        emitClass = "deferred";
        bagKey = "curve";
        return;
    case ModifierData::eModifierType_Nodes:
        BlendClassifyNodesModifierBag(modName, objName, emitClass, bagKey, gnBlastUnreadable);
        return;
    default:
        return;
    }
}

/**
 * Owner Presence on typed aiNode: which DNA modifiers exist and how they bind.
 * Empty Modifier:* / ParticleSystem:* children are emitted separately
 * (BlendEmitModifierMarkerChildren). Deferred detail stays in Physics bags.
 */
static void BlendEmitModifierStackOnNode(aiNode *node, const Assimp::Blender::Object *obj,
        Assimp::Blender::ConversionData &conv) {
    using namespace Assimp::Blender;
    if (node == nullptr || obj == nullptr) {
        return;
    }
    const char *objName = obj->id.name + 2;
    std::ostringstream stack;
    rapidjson::Document stackDoc;
    stackDoc.SetArray();
    auto &sa = stackDoc.GetAllocator();
    int count = 0;
    BlendPtrVisit mods;
    for (std::shared_ptr<ElemBase> modNode = obj->modifiers.first;
            modNode && mods.enter(modNode.get());
            modNode = BlendDnaListNext(*modNode), ++count) {
        const ModifierData *header = BlendModifierHeader(*modNode);
        if (header == nullptr) {
            continue;
        }
        const ElemBase *cur = modNode.get();
        const ModifierData &dat = *header;
        const char *emitClass = "unreadable";
        const char *bagKey = nullptr;
        bool gnBlast = false;
        BlendClassifyModifierEmit(dat.type, dat.name, objName, emitClass, bagKey, gnBlast);
        if (dat.type == ModifierData::eModifierType_Armature &&
                BlendElemConvertedHullIs(*cur, "ArmatureModifierData")) {
            emitClass = "deferred";
            bagKey = "skinning_binding";
        }
        char typeLab[32];
        BlendModifierTypeLabel(dat.type, typeLab);
        if (count) {
            stack << ';';
        }
        // slot:name:typeLabel:class[:bag]
        stack << count << ':' << dat.name << ':' << typeLab << ':' << emitClass;
        if (bagKey != nullptr) {
            stack << ':' << bagKey;
        }
        rapidjson::Value item(rapidjson::kObjectType);
        BlendJsonAddInt(item, sa, "slot", count);
        BlendJsonAddString(item, sa, "name", dat.name);
        BlendJsonAddString(item, sa, "typeLabel", typeLab);
        BlendJsonAddString(item, sa, "class", emitClass);
        if (bagKey != nullptr) {
            BlendJsonAddString(item, sa, "bag", bagKey);
        }
        stackDoc.PushBack(item, sa);
        if (BlendCStrEq(emitClass, "unreadable") && !gnBlast) {
            // Specific blast GN token is emitted in CollectBlendPhysicsModifiers.
            std::string sk = "BLEND_modifier_unreadable:";
            sk += objName ? objName : "?";
            sk += '/';
            sk += dat.name[0] ? dat.name : typeLab;
            sk += ':';
            sk += typeLab;
            conv.skippedCategories.push_back(sk);
        }
    }
    if (count == 0) {
        return;
    }
    if (node->mMetaData == nullptr) {
        node->mMetaData = new aiMetadata();
    }
    node->mMetaData->Add("$mod.blend.count", count);
    node->mMetaData->Add("$mod.blend.stack", aiString(stack.str()));
    node->mMetaData->Add("$mod.blend.stackJson", aiString(BlendJsonSerialize(stackDoc).c_str()));
    // Assimp-usual mesh bind: node owns mesh indices (same as sidecar meshes[]).
    if (node->mNumMeshes > 0) {
        std::ostringstream meshes;
        rapidjson::Document meshDoc;
        meshDoc.SetArray();
        auto &ma = meshDoc.GetAllocator();
        for (unsigned i = 0; i < node->mNumMeshes; ++i) {
            if (i) {
                meshes << ',';
            }
            meshes << node->mMeshes[i];
            meshDoc.PushBack(node->mMeshes[i], ma);
        }
        node->mMetaData->Add("$mod.blend.meshes", aiString(meshes.str()));
        node->mMetaData->Add("$mod.blend.meshesJson", aiString(BlendJsonSerialize(meshDoc).c_str()));
    }
}

/**
 * Typed inventory: empty Modifier:* then ParticleSystem:* children under the
 * owning object node, DNA list order. Appended after existing children (bones /
 * nested objects / dupli). Name unread -> skip (no invent). ShaderNodes stay out.
 */
static void BlendEmitModifierMarkerChildren(aiNode *node, const Assimp::Blender::Object *obj) {
    using namespace Assimp::Blender;
    if (node == nullptr || obj == nullptr) {
        return;
    }

    std::vector<aiNode *> markerNodes;
    int modIndex = 0;
    BlendPtrVisit mods;
    for (std::shared_ptr<ElemBase> modNode = obj->modifiers.first;
            modNode && mods.enter(modNode.get());
            modNode = BlendDnaListNext(*modNode), ++modIndex) {
        const ModifierData *header = BlendModifierHeader(*modNode);
        if (header == nullptr) {
            continue;
        }
        const ModifierData &dat = *header;
        if (dat.name[0] == '\0') {
            continue;
        }
        std::string nm = std::string("Modifier:") + dat.name;
        auto *mn = new aiNode(nm);
        mn->mParent = node;
        mn->mMetaData = new aiMetadata();
        char typeLab[32];
        BlendModifierTypeLabel(dat.type, typeLab);
        mn->mMetaData->Add("$node.blend.modifierType", aiString(typeLab));
        mn->mMetaData->Add("$node.blend.modifierIndex", modIndex);
        markerNodes.push_back(mn);
    }

    BlendPtrVisit systems;
    for (const ParticleSystem *ps =
                    static_cast<const ParticleSystem *>(obj->particlesystem.first.get());
            ps && systems.enter(ps);
            ps = static_cast<const ParticleSystem *>(ps->next.get())) {
        if (ps->name[0] == '\0') {
            continue;
        }
        std::string nm = std::string("ParticleSystem:") + BlendBoundedString(ps->name);
        auto *mn = new aiNode(nm);
        mn->mParent = node;
        mn->mMetaData = new aiMetadata();
        aiString psName;
        psName.Set(ps->name, sizeof(ps->name));
        mn->mMetaData->Add("$node.blend.particleSystem", psName);
        if (ps->part && ps->part->id.name[2] != '\0') {
            aiString partName;
            partName.Set(ps->part->id.name + 2, MaxNameLen - 2);
            mn->mMetaData->Add("$node.blend.particleSettings", partName);
        }
        if (ps->part) {
            mn->mMetaData->Add("$node.blend.particleTotpart", static_cast<int32_t>(ps->part->totpart));
            mn->mMetaData->Add("$node.blend.particleRenAs", static_cast<int32_t>(ps->part->ren_as));
        }
        markerNodes.push_back(mn);
    }

    if (markerNodes.empty()) {
        return;
    }
    const unsigned oldN = node->mNumChildren;
    const unsigned addN = static_cast<unsigned>(markerNodes.size());
    aiNode **merged = new aiNode *[oldN + addN]();
    for (unsigned i = 0; i < oldN; ++i) {
        merged[i] = node->mChildren[i];
    }
    for (unsigned i = 0; i < addN; ++i) {
        merged[oldN + i] = markerNodes[i];
    }
    delete[] node->mChildren;
    node->mChildren = merged;
    node->mNumChildren = oldN + addN;
}

void CollectBlendPhysicsModifiers(const Assimp::Blender::Object *obj, Assimp::Blender::ConversionData &conv,
        const aiNode *node) {
    using namespace Assimp::Blender;
    if (obj == nullptr) {
        return;
    }
    const char *objName = obj->id.name + 2;

    // Soft Body is commonly Object.soft (not Softbody modifier).
    if (obj->soft) {
        const SoftBody &sb = *obj->soft;
        rapidjson::Document softJson = BlendJsonNewObject();
        auto &sa = softJson.GetAllocator();
        BlendJsonAddString(softJson, sa, "name", objName);
        BlendJsonAddString(softJson, sa, "type", "softbody");
        rapidjson::Value settings(rapidjson::kObjectType);
        BlendJsonAddString(settings, sa, "source", "Object.soft");
        BlendJsonAddDouble(settings, sa, "nodemass", sb.nodemass);
        BlendJsonAddDouble(settings, sa, "grav", sb.grav);
        BlendJsonAddDouble(settings, sa, "mediafrict", sb.mediafrict);
        BlendJsonAddDouble(settings, sa, "goalspring", sb.goalspring);
        BlendJsonAddDouble(settings, sa, "goalfrict", sb.goalfrict);
        BlendJsonAddDouble(settings, sa, "mingoal", sb.mingoal);
        BlendJsonAddDouble(settings, sa, "maxgoal", sb.maxgoal);
        BlendJsonAddDouble(settings, sa, "defgoal", sb.defgoal);
        BlendJsonAddDouble(settings, sa, "inspring", sb.inspring);
        BlendJsonAddDouble(settings, sa, "infrict", sb.infrict);
        if (sb.pointcache) {
            BlendEmitPointCacheRef(settings, sa, *sb.pointcache, &conv, "softbody");
        }
        BlendJsonAddMember(softJson, sa, "settings", std::move(settings));
        BlendPushPhysicsInv(conv.physicsSoftNodes, objName, std::move(softJson));
    }

    // Collision / Force Field authored on Object.pd (PartDeflect) - Presence only.
    if (obj->pd && (obj->pd->deflect != 0 || obj->pd->forcefield != 0)) {
        const PartDeflect &pd = *obj->pd;
        rapidjson::Document colJson = BlendJsonNewObject();
        auto &ca = colJson.GetAllocator();
        BlendJsonAddString(colJson, ca, "name", objName);
        BlendJsonAddString(colJson, ca, "type", "collision");
        rapidjson::Value settings(rapidjson::kObjectType);
        BlendJsonAddString(settings, ca, "source", "Object.pd");
        BlendJsonAddInt(settings, ca, "deflect", static_cast<int>(pd.deflect));
        BlendJsonAddInt(settings, ca, "forcefield", static_cast<int>(pd.forcefield));
        BlendJsonAddInt(settings, ca, "flag", pd.flag);
        BlendJsonAddInt(settings, ca, "falloff", static_cast<int>(pd.falloff));
        BlendJsonAddInt(settings, ca, "shape", static_cast<int>(pd.shape));
        BlendJsonAddDouble(settings, ca, "f_strength", pd.f_strength);
        if (pd.present.count("f_damp") != 0) {
            BlendJsonAddDouble(settings, ca, "f_damp", pd.f_damp);
        }
        if (pd.present.count("f_flow") != 0) {
            BlendJsonAddDouble(settings, ca, "f_flow", pd.f_flow);
        }
        if (pd.present.count("f_size") != 0) {
            BlendJsonAddDouble(settings, ca, "f_size", pd.f_size);
        }
        if (pd.present.count("f_power") != 0) {
            BlendJsonAddDouble(settings, ca, "f_power", pd.f_power);
        }
        if (pd.present.count("maxdist") != 0) {
            BlendJsonAddDouble(settings, ca, "maxdist", pd.maxdist);
        }
        if (pd.present.count("mindist") != 0) {
            BlendJsonAddDouble(settings, ca, "mindist", pd.mindist);
        }
        if (pd.present.count("f_power_r") != 0) {
            BlendJsonAddDouble(settings, ca, "f_power_r", pd.f_power_r);
        }
        if (pd.present.count("maxrad") != 0) {
            BlendJsonAddDouble(settings, ca, "maxrad", pd.maxrad);
        }
        if (pd.present.count("minrad") != 0) {
            BlendJsonAddDouble(settings, ca, "minrad", pd.minrad);
        }
        if (pd.present.count("f_noise") != 0) {
            BlendJsonAddDouble(settings, ca, "f_noise", pd.f_noise);
        }
        if (pd.present.count("seed") != 0) {
            BlendJsonAddInt(settings, ca, "seed", pd.seed);
        }
        {
            const char *ffKind = nullptr;
            switch (pd.forcefield) {
            case PartDeflect::Field_Force: ffKind = "force"; break;
            case PartDeflect::Field_Vortex: ffKind = "vortex"; break;
            case PartDeflect::Field_Magnetic: ffKind = "magnetic"; break;
            case PartDeflect::Field_Wind: ffKind = "wind"; break;
            case PartDeflect::Field_Guide: ffKind = "guide"; break;
            case PartDeflect::Field_Texture: ffKind = "texture"; break;
            case PartDeflect::Field_Harmonic: ffKind = "harmonic"; break;
            case PartDeflect::Field_Charge: ffKind = "charge"; break;
            case PartDeflect::Field_LennardJones: ffKind = "lennardjones"; break;
            case PartDeflect::Field_Boid: ffKind = "boid"; break;
            case PartDeflect::Field_Turbulence: ffKind = "turbulence"; break;
            case PartDeflect::Field_Drag: ffKind = "drag"; break;
            case PartDeflect::Field_FluidFlow: ffKind = "fluidflow"; break;
            default: break;
            }
            if (ffKind != nullptr) {
                BlendJsonAddString(settings, ca, "forcefield_kind", ffKind);
            }
        }
        BlendJsonAddDouble(settings, ca, "pdef_damp", pd.pdef_damp);
        BlendJsonAddDouble(settings, ca, "pdef_rdamp", pd.pdef_rdamp);
        BlendJsonAddDouble(settings, ca, "pdef_perm", pd.pdef_perm);
        BlendJsonAddDouble(settings, ca, "pdef_frict", pd.pdef_frict);
        BlendJsonAddDouble(settings, ca, "pdef_rfrict", pd.pdef_rfrict);
        BlendJsonAddDouble(settings, ca, "pdef_stickness", pd.pdef_stickness);
        BlendJsonAddDouble(settings, ca, "pdef_sbdamp", pd.pdef_sbdamp);
        BlendJsonAddDouble(settings, ca, "pdef_sbift", pd.pdef_sbift);
        BlendJsonAddDouble(settings, ca, "pdef_sboft", pd.pdef_sboft);
        BlendJsonAddDouble(settings, ca, "pdef_cfrict", pd.pdef_cfrict);
        BlendJsonAddMember(colJson, ca, "settings", std::move(settings));
        BlendPushPhysicsInv(conv.physicsCollisionNodes, objName, std::move(colJson));
    }

    // Rigid Body DNA -> BLEND bag + KHR-shaped nodes for Host Bullet/PhysX.
    if (obj->rigidbody_object) {
        const RigidBodyOb &rb = *obj->rigidbody_object;
        const char *motionType = "dynamic";
        if (rb.type == RigidBodyOb::Type_Passive) {
            motionType = "static";
        }
        if (rb.flag & RigidBodyOb::Flag_Kinematic) {
            motionType = "kinematic";
        }
        // Passive children under a parent motion root: collider-only so Host compounds.
        const bool colliderOnly = (rb.type == RigidBodyOb::Type_Passive) && (obj->parent != nullptr) &&
                                  ((rb.flag & RigidBodyOb::Flag_Kinematic) == 0);
        const char *shapeName = BlendRigidShapeName(rb.shape);
        rapidjson::Document rigidJson = BlendJsonNewObject();
        auto &ra = rigidJson.GetAllocator();
        BlendJsonAddString(rigidJson, ra, "name", objName);
        BlendJsonAddString(rigidJson, ra, "type", "rigidbody");
        rapidjson::Value settings(rapidjson::kObjectType);
        BlendJsonAddString(settings, ra, "source", "Object.rigidbody_object");
        BlendJsonAddInt(settings, ra, "rbo_type", rb.type);
        BlendJsonAddString(settings, ra, "shape", shapeName);
        BlendJsonAddInt(settings, ra, "shape_id", rb.shape);
        BlendJsonAddInt(settings, ra, "flag", rb.flag);
        BlendJsonAddInt(settings, ra, "col_groups", rb.col_groups);
        BlendJsonAddDouble(settings, ra, "mass", rb.mass);
        BlendJsonAddDouble(settings, ra, "friction", rb.friction);
        BlendJsonAddDouble(settings, ra, "restitution", rb.restitution);
        BlendJsonAddDouble(settings, ra, "margin", rb.margin);
        BlendJsonAddDouble(settings, ra, "lin_damping", rb.lin_damping);
        BlendJsonAddDouble(settings, ra, "ang_damping", rb.ang_damping);
        BlendJsonAddString(settings, ra, "motion", motionType);
        BlendJsonAddBool(settings, ra, "collider_only", colliderOnly);
        BlendJsonAddMember(rigidJson, ra, "settings", std::move(settings));
        BlendPushPhysicsInv(conv.physicsRigidNodes, objName, std::move(rigidJson));

        // Mesh-based shapes: Host needs geometry.mesh (+ soup), not an empty implicit hull.
        const bool meshShape = (rb.shape == RigidBodyOb::Shape_Trimesh) ||
                               (rb.shape == RigidBodyOb::Shape_ConvexH);
        int meshIdx = -1;
        if (meshShape && node != nullptr && node->mNumMeshes > 0) {
            meshIdx = static_cast<int>(node->mMeshes[0]);
        }

        int shapeIdx = -1;
        if (!meshShape) {
            auto &sa = conv.khrShapes.GetAllocator();
            rapidjson::Value shape(rapidjson::kObjectType);
            BlendJsonAddString(shape, sa, "type", shapeName);
            conv.khrShapes.PushBack(shape, sa);
            shapeIdx = conv.khrShapeCount++;
        }

        auto &ma = conv.khrMaterials.GetAllocator();
        rapidjson::Value mat(rapidjson::kObjectType);
        BlendJsonAddDouble(mat, ma, "staticFriction", rb.friction);
        BlendJsonAddDouble(mat, ma, "dynamicFriction", rb.friction);
        BlendJsonAddDouble(mat, ma, "restitution", rb.restitution);
        conv.khrMaterials.PushBack(mat, ma);
        const int matIdx = conv.khrMatCount++;

        ConversionData::KhrBodyPending body;
        body.name = objName ? objName : "";
        // RBO_FLAG_DISABLED: not dynamically simulated -> KHR trigger volume.
        body.isTrigger = (rb.flag & RigidBodyOb::Flag_Disabled) != 0;
        body.motionType = (body.isTrigger || colliderOnly) ? std::string() : std::string(motionType);
        body.mass = rb.mass;
        body.shapeIdx = shapeIdx;
        body.matIdx = matIdx;
        body.colGroups = rb.col_groups;
        body.meshIdx = meshIdx;
        body.convexHull = (rb.shape == RigidBodyOb::Shape_ConvexH);
        // Disabled + no shape/mesh: still need a shape for Host trigger geometry.
        if (body.isTrigger && body.meshIdx < 0 && body.shapeIdx < 0) {
            auto &sa = conv.khrShapes.GetAllocator();
            rapidjson::Value shape(rapidjson::kObjectType);
            BlendJsonAddString(shape, sa, "type", shapeName);
            conv.khrShapes.PushBack(shape, sa);
            body.shapeIdx = conv.khrShapeCount++;
        }
        conv.khrBodies.push_back(std::move(body));
    }

    if (obj->rigidbody_constraint) {
        const RigidBodyCon &jc = *obj->rigidbody_constraint;
        rapidjson::Document jointJson = BlendJsonNewObject();
        auto &ja = jointJson.GetAllocator();
        BlendJsonAddString(jointJson, ja, "name", objName);
        BlendJsonAddString(jointJson, ja, "type", "rigidbody_constraint");
        rapidjson::Value settings(rapidjson::kObjectType);
        BlendJsonAddString(settings, ja, "source", "Object.rigidbody_constraint");
        BlendJsonAddInt(settings, ja, "constraint_type", jc.type);
        BlendJsonAddInt(settings, ja, "flag", jc.flag);
        BlendJsonAddDouble(settings, ja, "breaking_threshold", jc.breaking_threshold);
        if (jc.ob1 && jc.ob1->id.name[0] != '\0') {
            BlendJsonAddStringN(settings, ja, "object1", jc.ob1->id.name + 2, MaxNameLen - 2);
        }
        if (jc.ob2 && jc.ob2->id.name[0] != '\0') {
            BlendJsonAddStringN(settings, ja, "object2", jc.ob2->id.name + 2, MaxNameLen - 2);
        }
        BlendJsonAddMember(jointJson, ja, "settings", std::move(settings));
        BlendPushPhysicsInv(conv.physicsJointNodes, objName, std::move(jointJson));

        ConversionData::KhrJointPending jp;
        jp.constraintName = objName ? objName : "";
        if (jc.ob1 && jc.ob1->id.name[0] != '\0') {
            jp.ob1Name = BlendBoundedString(jc.ob1->id.name + 2, MaxNameLen - 2);
        }
        if (jc.ob2 && jc.ob2->id.name[0] != '\0') {
            jp.ob2Name = BlendBoundedString(jc.ob2->id.name + 2, MaxNameLen - 2);
        }
        jp.type = jc.type;
        jp.flag = jc.flag;
        jp.breaking_threshold = jc.breaking_threshold;
        jp.limit_lin_x_lower = jc.limit_lin_x_lower;
        jp.limit_lin_x_upper = jc.limit_lin_x_upper;
        jp.limit_lin_y_lower = jc.limit_lin_y_lower;
        jp.limit_lin_y_upper = jc.limit_lin_y_upper;
        jp.limit_lin_z_lower = jc.limit_lin_z_lower;
        jp.limit_lin_z_upper = jc.limit_lin_z_upper;
        jp.limit_ang_x_lower = jc.limit_ang_x_lower;
        jp.limit_ang_x_upper = jc.limit_ang_x_upper;
        jp.limit_ang_y_lower = jc.limit_ang_y_lower;
        jp.limit_ang_y_upper = jc.limit_ang_y_upper;
        jp.limit_ang_z_lower = jc.limit_ang_z_lower;
        jp.limit_ang_z_upper = jc.limit_ang_z_upper;
        jp.spring_stiffness_x = jc.spring_stiffness_x;
        jp.spring_stiffness_y = jc.spring_stiffness_y;
        jp.spring_stiffness_z = jc.spring_stiffness_z;
        jp.spring_stiffness_ang_x = jc.spring_stiffness_ang_x;
        jp.spring_stiffness_ang_y = jc.spring_stiffness_ang_y;
        jp.spring_stiffness_ang_z = jc.spring_stiffness_ang_z;
        jp.spring_damping_x = jc.spring_damping_x;
        jp.spring_damping_y = jc.spring_damping_y;
        jp.spring_damping_z = jc.spring_damping_z;
        jp.spring_damping_ang_x = jc.spring_damping_ang_x;
        jp.spring_damping_ang_y = jc.spring_damping_ang_y;
        jp.spring_damping_ang_z = jc.spring_damping_ang_z;
        jp.motor_lin_target_velocity = jc.motor_lin_target_velocity;
        jp.motor_ang_target_velocity = jc.motor_ang_target_velocity;
        jp.motor_lin_max_impulse = jc.motor_lin_max_impulse;
        jp.motor_ang_max_impulse = jc.motor_ang_max_impulse;
        conv.khrJoints.push_back(std::move(jp));
    }

    // Particle systems (Object.particlesystem ListBase)
    BlendPtrVisit systems;
    for (const ParticleSystem *ps = static_cast<const ParticleSystem *>(obj->particlesystem.first.get());
            ps != nullptr && systems.enter(ps);
            ps = static_cast<const ParticleSystem *>(ps->next.get())) {
        const char *psName = (ps->name[0] != '\0') ? ps->name : objName;
        rapidjson::Document partDoc = BlendJsonNewObject();
        auto &pa = partDoc.GetAllocator();
        BlendJsonAddString(partDoc, pa, "name", objName);
        BlendJsonAddString(partDoc, pa, "system", psName);
        BlendJsonAddString(partDoc, pa, "type", "particles");
        rapidjson::Value settings(rapidjson::kObjectType);
        if (ps->part) {
            const ParticleSettings &p = *ps->part;
            BlendJsonAddInt(settings, pa, "part_type", p.type);
            BlendJsonAddInt(settings, pa, "totpart", p.totpart);
            BlendJsonAddDouble(settings, pa, "mass", p.mass);
            BlendJsonAddDouble(settings, pa, "size", p.size);
            BlendJsonAddDouble(settings, pa, "randsize", p.randsize);
            BlendJsonAddInt(settings, pa, "ren_as", p.ren_as);
            BlendJsonAddInt(settings, pa, "from", p.from);
            BlendJsonAddInt(settings, pa, "distr", p.distr);
            BlendJsonAddDouble(settings, pa, "lifetime", p.lifetime);
            BlendJsonAddDouble(settings, pa, "frame_start", p.sta);
            BlendJsonAddDouble(settings, pa, "frame_end", p.end);
            BlendJsonAddDouble(settings, pa, "jitfac", p.jitfac);
            BlendJsonAddInt(settings, pa, "flag", p.flag);
            if (ps->hasSeed) {
                BlendJsonAddInt(settings, pa, "seed", ps->seed);
            }
            // Presence: DNA eParticleType -> Host label (hair / fluid secondary / emitter).
            {
                const char *partKind = nullptr;
                switch (p.type) {
                case ParticleSettings::Type_Emitter: partKind = "emitter"; break;
                case ParticleSettings::Type_Hair: partKind = "hair"; break;
                case ParticleSettings::Type_Fluid: partKind = "fluid"; break;
                case ParticleSettings::Type_FluidFlip: partKind = "fluid_flip"; break;
                case ParticleSettings::Type_FluidSpray: partKind = "fluid_spray"; break;
                case ParticleSettings::Type_FluidBubble: partKind = "fluid_bubble"; break;
                case ParticleSettings::Type_FluidFoam: partKind = "fluid_foam"; break;
                case ParticleSettings::Type_FluidTracer: partKind = "fluid_tracer"; break;
                case ParticleSettings::Type_FluidSprayFoam: partKind = "fluid_sprayfoam"; break;
                case ParticleSettings::Type_FluidSprayBubble: partKind = "fluid_spraybubble"; break;
                case ParticleSettings::Type_FluidFoamBubble: partKind = "fluid_foambubble"; break;
                case ParticleSettings::Type_FluidSprayFoamBubble: partKind = "fluid_sprayfoambubble"; break;
                default: break;
                }
                if (partKind != nullptr) {
                    BlendJsonAddString(settings, pa, "part_kind", partKind);
                }
            }
            if (p.ren_as == ParticleSettings::Draw_Path) {
                BlendJsonAddString(settings, pa, "ren_as_kind", "path");
            } else if (p.ren_as == ParticleSettings::Draw_Object) {
                BlendJsonAddString(settings, pa, "ren_as_kind", "object");
            } else if (p.ren_as == ParticleSettings::Draw_Collection) {
                BlendJsonAddString(settings, pa, "ren_as_kind", "collection");
            } else if (p.ren_as == ParticleSettings::Draw_Halo) {
                BlendJsonAddString(settings, pa, "ren_as_kind", "halo");
            } else if (p.ren_as == ParticleSettings::Draw_Line) {
                BlendJsonAddString(settings, pa, "ren_as_kind", "line");
            } else if (p.ren_as == ParticleSettings::Draw_None) {
                BlendJsonAddString(settings, pa, "ren_as_kind", "none");
            }
            if (p.hasPhystype) {
                BlendJsonAddInt(settings, pa, "phystype", p.phystype);
                const char *physKind = nullptr;
                switch (p.phystype) {
                case ParticleSettings::Phys_No: physKind = "no"; break;
                case ParticleSettings::Phys_Newtonian: physKind = "newtonian"; break;
                case ParticleSettings::Phys_Keyed: physKind = "keyed"; break;
                case ParticleSettings::Phys_Boids: physKind = "boids"; break;
                case ParticleSettings::Phys_Fluid: physKind = "fluid"; break;
                default: break;
                }
                if (physKind != nullptr) {
                    BlendJsonAddString(settings, pa, "phys_kind", physKind);
                }
            }
            if (p.hasDrawAs) {
                BlendJsonAddInt(settings, pa, "draw_as", p.draw_as);
            }
            if (p.hasDraw) {
                BlendJsonAddInt(settings, pa, "draw", p.draw);
            }
            if (p.hasUserjit) {
                BlendJsonAddInt(settings, pa, "userjit", p.userjit);
            }
            if (p.hasGridRes) {
                BlendJsonAddInt(settings, pa, "grid_res", p.grid_res);
            }
            if (p.hasGridRand) {
                BlendJsonAddDouble(settings, pa, "grid_rand", p.grid_rand);
            }
            if (p.hasRandlife) {
                BlendJsonAddDouble(settings, pa, "randlife", p.randlife);
            }
            if (p.hasRandlength) {
                BlendJsonAddDouble(settings, pa, "randlength", p.randlength);
            }
            if (p.hasHairStep) {
                BlendJsonAddInt(settings, pa, "hair_step", p.hair_step);
            }
            if (p.hasDrawStep) {
                BlendJsonAddInt(settings, pa, "draw_step", p.draw_step);
            }
            if (p.hasRenStep) {
                BlendJsonAddInt(settings, pa, "ren_step", p.ren_step);
            }
            if (p.effector_weights) {
                const EffectorWeights &ew = *p.effector_weights;
                rapidjson::Value ewJson(rapidjson::kObjectType);
                if (ew.present.count("weight") != 0) {
                    rapidjson::Value warr(rapidjson::kArrayType);
                    for (float w : ew.weight) {
                        warr.PushBack(w, pa);
                    }
                    BlendJsonAddMember(ewJson, pa, "weight", std::move(warr));
                    // RNA "All" is DNA weight[0]; Host falloff uses weight[0]*weight[type].
                    BlendJsonAddDouble(ewJson, pa, "all", ew.weight[0]);
                    BlendJsonAddDouble(ewJson, pa, "weightAll", ew.weight[0]);
                }
                if (ew.present.count("global_gravity") != 0) {
                    BlendJsonAddDouble(ewJson, pa, "global_gravity", ew.global_gravity);
                }
                if (ew.present.count("flag") != 0) {
                    BlendJsonAddInt(ewJson, pa, "flag", static_cast<int>(ew.flag));
                }
                if (!ewJson.ObjectEmpty()) {
                    BlendJsonAddMember(settings, pa, "effector_weights", std::move(ewJson));
                }
            }
            // Presence: RNA hair_length = DNA normfac * 4 (rna_PartSetting_hairlength_get).
            if (p.hasNormfac) {
                BlendJsonAddDouble(settings, pa, "normfac", p.normfac);
                BlendJsonAddDouble(settings, pa, "hair_length", p.normfac * 4.f);
            }
            // Object Dupli / particle rotation-phase DNA (0al52 + siblings).
            if (p.hasRotmode) {
                BlendJsonAddInt(settings, pa, "rotmode", p.rotmode);
            }
            if (p.hasAvemode) {
                BlendJsonAddInt(settings, pa, "avemode", p.avemode);
            }
            if (p.hasPhasefac) {
                BlendJsonAddDouble(settings, pa, "phasefac", p.phasefac);
            }
            if (p.hasRandphasefac) {
                BlendJsonAddDouble(settings, pa, "randphasefac", p.randphasefac);
            }
            if (p.hasAvefac) {
                BlendJsonAddDouble(settings, pa, "avefac", p.avefac);
            }
            if (p.hasRandrotfac) {
                BlendJsonAddDouble(settings, pa, "randrotfac", p.randrotfac);
            }
            if (p.hasTanphase) {
                BlendJsonAddDouble(settings, pa, "tanphase", p.tanphase);
            }
            if (p.hasPathStart) {
                BlendJsonAddDouble(settings, pa, "path_start", p.path_start);
            }
            if (p.hasPathEnd) {
                BlendJsonAddDouble(settings, pa, "path_end", p.path_end);
            }
            // Hair thickness DNA (Cycles: r=rad_scale*0.5, root/tip=r*rad_*). Not size.
            if (p.hasShape) {
                BlendJsonAddDouble(settings, pa, "shape", p.shape);
            }
            if (p.hasRadRoot) {
                BlendJsonAddDouble(settings, pa, "rad_root", p.rad_root);
                BlendJsonAddDouble(settings, pa, "root_radius", p.rad_root);
            }
            if (p.hasRadTip) {
                BlendJsonAddDouble(settings, pa, "rad_tip", p.rad_tip);
                BlendJsonAddDouble(settings, pa, "tip_radius", p.rad_tip);
            }
            if (p.hasRadScale) {
                BlendJsonAddDouble(settings, pa, "rad_scale", p.rad_scale);
                BlendJsonAddDouble(settings, pa, "radius_scale", p.rad_scale);
            }
            if (p.hasShapeFlag) {
                BlendJsonAddInt(settings, pa, "shape_flag", static_cast<int>(p.shape_flag));
                BlendJsonAddBool(settings, pa, "use_close_tip",
                        (p.shape_flag & ParticleSettings::Shape_CloseTip) != 0);
            }
            // 0al13: pre-2.80 cycles IDProp fill when DNA rad_* unresolved (not size invent).
            BlendAppendParticleCyclesThickness(p, settings, pa);
            // Full ParticleSettings.cycles IDProp group when Present (Presence dump).
            {
                rapidjson::Document eng;
                eng.SetObject();
                BlendEmitEngineIdPropGroups(p.id.properties.get(), eng, eng.GetAllocator());
                if (!eng.ObjectEmpty()) {
                    BlendJsonMergeObject(settings, pa, eng);
                }
            }
            // 0al70: SPHFluidSettings / BoidSettings when DNA pointers resolve.
            if (p.fluid) {
                rapidjson::Value sph(rapidjson::kObjectType);
                BlendEmitSPHFluidSettings(sph, pa, *p.fluid);
                if (!sph.ObjectEmpty()) {
                    BlendJsonAddMember(settings, pa, "sphFluid", std::move(sph));
                }
            }
            if (p.boids) {
                rapidjson::Value boid(rapidjson::kObjectType);
                BlendEmitBoidSettings(boid, pa, *p.boids);
                if (!boid.ObjectEmpty()) {
                    BlendJsonAddMember(settings, pa, "boids", std::move(boid));
                }
            }
            // 0al5: Child-Distribution DNA factors (Host expands after parents; no invent).
            if (p.hasChildtype) {
                BlendJsonAddInt(settings, pa, "childtype", static_cast<int>(p.childtype));
                const char *childKind = nullptr;
                switch (p.childtype) {
                case ParticleSettings::Child_None: childKind = "none"; break;
                case ParticleSettings::Child_Particles: childKind = "particles"; break;
                case ParticleSettings::Child_Faces: childKind = "faces"; break;
                default: break;
                }
                if (childKind != nullptr) {
                    BlendJsonAddString(settings, pa, "child_type", childKind);
                }
            }
            if (p.hasChildFlag) {
                BlendJsonAddInt(settings, pa, "child_flag", p.child_flag);
                if (p.child_flag & ParticleSettings::Child_UseClumpNoise) {
                    BlendJsonAddBool(settings, pa, "use_clump_noise", true);
                }
                if (p.child_flag & ParticleSettings::Child_UseClumpCurve) {
                    BlendJsonAddBool(settings, pa, "use_clump_curve", true);
                }
                if (p.child_flag & ParticleSettings::Child_UseRoughCurve) {
                    BlendJsonAddBool(settings, pa, "use_rough_curve", true);
                }
                if (p.child_flag & ParticleSettings::Child_UseTwistCurve) {
                    BlendJsonAddBool(settings, pa, "use_twist_curve", true);
                }
            }
            // SDNA name honesty: emit only the count field that resolved.
            if (p.hasChildNbr) {
                BlendJsonAddInt(settings, pa, "child_nbr", p.child_nbr);
            }
            if (p.hasRenChildNbr) {
                BlendJsonAddInt(settings, pa, "ren_child_nbr", p.ren_child_nbr);
            }
            if (p.hasChildPercent) {
                BlendJsonAddInt(settings, pa, "child_percent", p.child_percent);
            }
            if (p.hasChildRenderPercent) {
                BlendJsonAddInt(settings, pa, "child_render_percent", p.child_render_percent);
            }
            if (p.hasChildSeed) {
                BlendJsonAddInt(settings, pa, "child_seed", p.child_seed);
            }
            if (p.hasParents) {
                BlendJsonAddInt(settings, pa, "parents", p.parents);
            }
            if (p.hasChildsize) {
                BlendJsonAddDouble(settings, pa, "childsize", p.childsize);
            }
            if (p.hasChildrandsize) {
                BlendJsonAddDouble(settings, pa, "childrandsize", p.childrandsize);
            }
            if (p.hasChildrad) {
                BlendJsonAddDouble(settings, pa, "childrad", p.childrad);
            }
            if (p.hasChildflat) {
                BlendJsonAddDouble(settings, pa, "childflat", p.childflat);
            }
            if (p.hasClumpfac) {
                BlendJsonAddDouble(settings, pa, "clumpfac", p.clumpfac);
            }
            if (p.hasClumppow) {
                BlendJsonAddDouble(settings, pa, "clumppow", p.clumppow);
            }
            // 0al68: DNA clump_noise_size + rough1/2/end floats (Host do_clump/do_rough).
            if (p.hasClumpNoiseSize) {
                BlendJsonAddDouble(settings, pa, "clump_noise_size", p.clump_noise_size);
            }
            if (p.hasRough1) {
                BlendJsonAddDouble(settings, pa, "rough1", p.rough1);
            }
            if (p.hasRough1Size) {
                BlendJsonAddDouble(settings, pa, "rough1_size", p.rough1_size);
            }
            if (p.hasRough2) {
                BlendJsonAddDouble(settings, pa, "rough2", p.rough2);
            }
            if (p.hasRough2Size) {
                BlendJsonAddDouble(settings, pa, "rough2_size", p.rough2_size);
            }
            if (p.hasRough2Thres) {
                BlendJsonAddDouble(settings, pa, "rough2_thres", p.rough2_thres);
            }
            if (p.hasRoughEnd) {
                BlendJsonAddDouble(settings, pa, "rough_end", p.rough_end);
            }
            if (p.hasRoughEndShape) {
                BlendJsonAddDouble(settings, pa, "rough_end_shape", p.rough_end_shape);
            }
            if (p.hasAcc) {
                rapidjson::Value arr(rapidjson::kArrayType);
                arr.PushBack(p.acc[0], pa);
                arr.PushBack(p.acc[1], pa);
                arr.PushBack(p.acc[2], pa);
                BlendJsonAddMember(settings, pa, "acc", std::move(arr));
            }
            if (p.hasAdaptAngle) {
                BlendJsonAddInt(settings, pa, "adapt_angle", static_cast<int>(p.adapt_angle));
            }
            if (p.hasAdaptPix) {
                BlendJsonAddInt(settings, pa, "adapt_pix", static_cast<int>(p.adapt_pix));
            }
            if (p.hasBbAlign) {
                BlendJsonAddInt(settings, pa, "bb_align", static_cast<int>(p.bb_align));
            }
            if (p.hasBbAnim) {
                BlendJsonAddInt(settings, pa, "bb_anim", static_cast<int>(p.bb_anim));
            }
            if (p.hasBbOffset) {
                rapidjson::Value arr(rapidjson::kArrayType);
                arr.PushBack(p.bb_offset[0], pa);
                arr.PushBack(p.bb_offset[1], pa);
                BlendJsonAddMember(settings, pa, "bb_offset", std::move(arr));
            }
            if (p.hasBbRandTilt) {
                BlendJsonAddDouble(settings, pa, "bb_rand_tilt", p.bb_rand_tilt);
            }
            if (p.hasBbSize) {
                rapidjson::Value arr(rapidjson::kArrayType);
                arr.PushBack(p.bb_size[0], pa);
                arr.PushBack(p.bb_size[1], pa);
                BlendJsonAddMember(settings, pa, "bb_size", std::move(arr));
            }
            if (p.hasBbSplitOffset) {
                BlendJsonAddInt(settings, pa, "bb_split_offset", static_cast<int>(p.bb_split_offset));
            }
            if (p.hasBbTilt) {
                BlendJsonAddDouble(settings, pa, "bb_tilt", p.bb_tilt);
            }
            if (p.hasBbUvSplit) {
                BlendJsonAddInt(settings, pa, "bb_uv_split", static_cast<int>(p.bb_uv_split));
            }
            if (p.hasBbVelHead) {
                BlendJsonAddDouble(settings, pa, "bb_vel_head", p.bb_vel_head);
            }
            if (p.hasBbVelTail) {
                BlendJsonAddDouble(settings, pa, "bb_vel_tail", p.bb_vel_tail);
            }
            if (p.hasBendingRandom) {
                BlendJsonAddDouble(settings, pa, "bending_random", p.bending_random);
            }
            if (p.hasBrownfac) {
                BlendJsonAddDouble(settings, pa, "brownfac", p.brownfac);
            }
            if (p.hasColorVecMax) {
                BlendJsonAddDouble(settings, pa, "color_vec_max", p.color_vec_max);
            }
            if (p.hasCourantTarget) {
                BlendJsonAddDouble(settings, pa, "courant_target", p.courant_target);
            }
            if (p.hasDampfac) {
                BlendJsonAddDouble(settings, pa, "dampfac", p.dampfac);
            }
            if (p.hasDisp) {
                BlendJsonAddInt(settings, pa, "disp", static_cast<int>(p.disp));
            }
            if (p.hasDragfac) {
                BlendJsonAddDouble(settings, pa, "dragfac", p.dragfac);
            }
            if (p.hasDrawCol) {
                BlendJsonAddInt(settings, pa, "draw_col", static_cast<int>(p.draw_col));
            }
            if (p.hasDrawLine) {
                rapidjson::Value arr(rapidjson::kArrayType);
                arr.PushBack(p.draw_line[0], pa);
                arr.PushBack(p.draw_line[1], pa);
                BlendJsonAddMember(settings, pa, "draw_line", std::move(arr));
            }
            if (p.hasDrawSize) {
                BlendJsonAddDouble(settings, pa, "draw_size", p.draw_size);
            }
            if (p.hasEffHair) {
                BlendJsonAddDouble(settings, pa, "eff_hair", p.eff_hair);
            }
            if (p.hasEffectorAmount) {
                BlendJsonAddInt(settings, pa, "effector_amount", static_cast<int>(p.effector_amount));
            }
            if (p.hasIntegrator) {
                BlendJsonAddInt(settings, pa, "integrator", static_cast<int>(p.integrator));
            }
            if (p.hasInterpolation) {
                BlendJsonAddInt(settings, pa, "interpolation", static_cast<int>(p.interpolation));
            }
            if (p.hasKeyedLoops) {
                BlendJsonAddInt(settings, pa, "keyed_loops", static_cast<int>(p.keyed_loops));
            }
            if (p.hasKeysStep) {
                BlendJsonAddInt(settings, pa, "keys_step", static_cast<int>(p.keys_step));
            }
            if (p.hasKinkAxis) {
                BlendJsonAddInt(settings, pa, "kink_axis", static_cast<int>(p.kink_axis));
            }
            if (p.hasObVel) {
                rapidjson::Value arr(rapidjson::kArrayType);
                arr.PushBack(p.ob_vel[0], pa);
                arr.PushBack(p.ob_vel[1], pa);
                arr.PushBack(p.ob_vel[2], pa);
                BlendJsonAddMember(settings, pa, "ob_vel", std::move(arr));
            }
            if (p.hasObfac) {
                BlendJsonAddDouble(settings, pa, "obfac", p.obfac);
            }
            if (p.hasPartfac) {
                BlendJsonAddDouble(settings, pa, "partfac", p.partfac);
            }
            if (p.hasPsOffset) {
                BlendJsonAddDouble(settings, pa, "ps_offset", p.ps_offset[0]);
            }
            if (p.hasRandfac) {
                BlendJsonAddDouble(settings, pa, "randfac", p.randfac);
            }
            if (p.hasReactevent) {
                BlendJsonAddInt(settings, pa, "reactevent", static_cast<int>(p.reactevent));
            }
            if (p.hasReactfac) {
                BlendJsonAddDouble(settings, pa, "reactfac", p.reactfac);
            }
            if (p.hasRotfrom) {
                BlendJsonAddInt(settings, pa, "rotfrom", static_cast<int>(p.rotfrom));
            }
            if (p.hasRt) {
                BlendJsonAddInt(settings, pa, "rt", static_cast<int>(p.rt));
            }
            if (p.hasSimplifyFlag) {
                BlendJsonAddInt(settings, pa, "simplify_flag", static_cast<int>(p.simplify_flag));
            }
            if (p.hasSimplifyRate) {
                BlendJsonAddDouble(settings, pa, "simplify_rate", p.simplify_rate);
            }
            if (p.hasSimplifyRefsize) {
                BlendJsonAddInt(settings, pa, "simplify_refsize", static_cast<int>(p.simplify_refsize));
            }
            if (p.hasSimplifyTransition) {
                BlendJsonAddDouble(settings, pa, "simplify_transition", p.simplify_transition);
            }
            if (p.hasSimplifyViewport) {
                BlendJsonAddDouble(settings, pa, "simplify_viewport", p.simplify_viewport);
            }
            if (p.hasSubframes) {
                BlendJsonAddInt(settings, pa, "subframes", static_cast<int>(p.subframes));
            }
            if (p.hasTanfac) {
                BlendJsonAddDouble(settings, pa, "tanfac", p.tanfac);
            }
            if (p.hasTexact) {
                BlendJsonAddInt(settings, pa, "texact", static_cast<int>(p.texact));
            }
            if (p.hasTimeFlag) {
                BlendJsonAddInt(settings, pa, "time_flag", static_cast<int>(p.time_flag));
            }
            if (p.hasTimetweak) {
                BlendJsonAddDouble(settings, pa, "timetweak", p.timetweak);
            }
            if (p.hasTrailCount) {
                BlendJsonAddInt(settings, pa, "trail_count", static_cast<int>(p.trail_count));
            }
            if (p.hasTwist) {
                BlendJsonAddDouble(settings, pa, "twist", p.twist);
            }
            if (p.hasUseModifierStack) {
                BlendJsonAddInt(settings, pa, "use_modifier_stack", static_cast<int>(p.use_modifier_stack));
            }

            if (p.hasKink) {
                BlendJsonAddInt(settings, pa, "kink", static_cast<int>(p.kink));
                const char *kinkKind = nullptr;
                switch (p.kink) {
                case ParticleSettings::Kink_No: kinkKind = "none"; break;
                case ParticleSettings::Kink_Curl: kinkKind = "curl"; break;
                case ParticleSettings::Kink_Radial: kinkKind = "radial"; break;
                case ParticleSettings::Kink_Wave: kinkKind = "wave"; break;
                case ParticleSettings::Kink_Braid: kinkKind = "braid"; break;
                case ParticleSettings::Kink_Spiral: kinkKind = "spiral"; break;
                default: break;
                }
                if (kinkKind != nullptr) {
                    BlendJsonAddString(settings, pa, "kink_kind", kinkKind);
                }
            }
            if (p.hasKinkAmp) {
                BlendJsonAddDouble(settings, pa, "kink_amp", p.kink_amp);
            }
            if (p.hasKinkFreq) {
                BlendJsonAddDouble(settings, pa, "kink_freq", p.kink_freq);
            }
            if (p.hasKinkShape) {
                BlendJsonAddDouble(settings, pa, "kink_shape", p.kink_shape);
            }
            if (p.hasKinkFlat) {
                BlendJsonAddDouble(settings, pa, "kink_flat", p.kink_flat);
            }
            if (p.hasKinkAmpClump) {
                BlendJsonAddDouble(settings, pa, "kink_amp_clump", p.kink_amp_clump);
            }
            if (p.hasKinkExtraSteps) {
                BlendJsonAddInt(settings, pa, "kink_extra_steps", p.kink_extra_steps);
            }
            if (p.hasKinkAxisRandom) {
                BlendJsonAddDouble(settings, pa, "kink_axis_random", p.kink_axis_random);
            }
            if (p.hasKinkAmpRandom) {
                BlendJsonAddDouble(settings, pa, "kink_amp_random", p.kink_amp_random);
            }
            if (p.hasPartingFac) {
                BlendJsonAddDouble(settings, pa, "parting_fac", p.parting_fac);
            }
            if (p.hasPartingMin) {
                BlendJsonAddDouble(settings, pa, "parting_min", p.parting_min);
            }
            if (p.hasPartingMax) {
                BlendJsonAddDouble(settings, pa, "parting_max", p.parting_max);
            }
            if (p.hasBranchThres) {
                BlendJsonAddDouble(settings, pa, "branch_thres", p.branch_thres);
            }
            if (p.hasClength) {
                BlendJsonAddDouble(settings, pa, "clength", p.clength);
            }
            if (p.hasClengthThres) {
                BlendJsonAddDouble(settings, pa, "clength_thres", p.clength_thres);
            }
            // ParticleSettings.flag bits - emit true only when bit set (no false invent).
            // Host defaults show_dead/show_unborn off when keys absent.
            if ((p.flag & ParticleSettings::Flag_Died) != 0) {
                BlendJsonAddBool(settings, pa, "show_dead", true);
            }
            if ((p.flag & ParticleSettings::Flag_Unborn) != 0) {
                BlendJsonAddBool(settings, pa, "show_unborn", true);
            }
            if ((p.flag & ParticleSettings::Flag_ChildEffect) != 0) {
                BlendJsonAddBool(settings, pa, "child_effect", true);
            }
            if ((p.flag & ParticleSettings::Flag_ChildLongHair) != 0) {
                BlendJsonAddBool(settings, pa, "child_long_hair", true);
            }
            if ((p.flag & ParticleSettings::Flag_ChildGuide) != 0) {
                BlendJsonAddBool(settings, pa, "child_guide", true);
            }
            // C14: DNA HairKey paths when ParticleData.hair[] was written (no invent / no Depsgraph).
            {
                size_t strandWithKeys = 0;
                size_t totalKeys = 0;
                for (size_t pi = 0; pi < ps->particles.size(); ++pi) {
                    const size_t nk = ps->particles[pi].hair.size();
                    if (nk == 0) {
                        continue;
                    }
                    ++strandWithKeys;
                    totalKeys += nk;
                }
                if (strandWithKeys > 0 && totalKeys > 0) {
                    rapidjson::Value hairPaths(rapidjson::kObjectType);
                    BlendJsonAddString(hairPaths, pa, "source", "ParticleData.hair");
                    BlendJsonAddBool(hairPaths, pa, "arraysResolved", true);
                    if (ps->hasFlag) {
                        BlendJsonAddString(hairPaths, pa, "positionsSpace",
                                (ps->flag & ParticleSystem::Flag_GlobalHair) != 0 ? "world" : "hair");
                    }
                    BlendJsonAddUint(hairPaths, pa, "strandCount", static_cast<unsigned>(strandWithKeys));
                    BlendJsonAddUint(hairPaths, pa, "keyCount", static_cast<unsigned>(totalKeys));
                    rapidjson::Value keyCounts(rapidjson::kArrayType);
                    rapidjson::Value particleIndices(rapidjson::kArrayType);
                    rapidjson::Value sizes(rapidjson::kArrayType);
                    bool allSizes = true;
                    for (size_t pi = 0; pi < ps->particles.size(); ++pi) {
                        const size_t nk = ps->particles[pi].hair.size();
                        if (nk == 0) {
                            continue;
                        }
                        keyCounts.PushBack(static_cast<unsigned>(nk), pa);
                        particleIndices.PushBack(static_cast<unsigned>(pi), pa);
                        allSizes = allSizes && ps->particles[pi].hasSize;
                        if (ps->particles[pi].hasSize) sizes.PushBack(ps->particles[pi].size, pa);
                    }
                    BlendJsonAddMember(hairPaths, pa, "keyCounts", std::move(keyCounts));
                    BlendJsonAddMember(hairPaths, pa, "particleIndices", std::move(particleIndices));
                    if (allSizes) {
                        BlendJsonAddMember(hairPaths, pa, "sizes", std::move(sizes));
                    }
                    rapidjson::Value positions(rapidjson::kArrayType);
                    bool anyTime = false;
                    bool anyWorld = false;
                    for (size_t pi = 0; pi < ps->particles.size(); ++pi) {
                        const ParticleData &pd = ps->particles[pi];
                        for (size_t ki = 0; ki < pd.hair.size(); ++ki) {
                            const HairKey &hk = pd.hair[ki];
                            positions.PushBack(hk.co[0], pa);
                            positions.PushBack(hk.co[1], pa);
                            positions.PushBack(hk.co[2], pa);
                            anyTime = true;
                            if (hk.hasWorldCo) {
                                anyWorld = true;
                            }
                        }
                    }
                    BlendJsonAddMember(hairPaths, pa, "positions", std::move(positions));
                    // times[] always parallel to positions when any HairKey was converted.
                    if (anyTime) {
                        rapidjson::Value times(rapidjson::kArrayType);
                        for (size_t pi = 0; pi < ps->particles.size(); ++pi) {
                            const ParticleData &pd = ps->particles[pi];
                            for (size_t ki = 0; ki < pd.hair.size(); ++ki) {
                                times.PushBack(pd.hair[ki].time, pa);
                            }
                        }
                        BlendJsonAddMember(hairPaths, pa, "times", std::move(times));
                    }
                    bool allWeight = true;
                    bool allEditflag = true;
                    bool anyEmittedKey = false;
                    for (size_t pi = 0; pi < ps->particles.size(); ++pi) {
                        const ParticleData &pd = ps->particles[pi];
                        if (pd.hair.empty()) {
                            continue;
                        }
                        for (const HairKey &hk : pd.hair) {
                            anyEmittedKey = true;
                            allWeight = allWeight && hk.hasWeight;
                            allEditflag = allEditflag && hk.hasEditflag;
                        }
                    }
                    allWeight = allWeight && anyEmittedKey;
                    allEditflag = allEditflag && anyEmittedKey;
                    if (allWeight || allEditflag) {
                        rapidjson::Value weights(rapidjson::kArrayType);
                        rapidjson::Value editflags(rapidjson::kArrayType);
                        for (const ParticleData &pd : ps->particles) {
                            for (const HairKey &hk : pd.hair) {
                                if (allWeight) weights.PushBack(hk.weight, pa);
                                if (allEditflag) editflags.PushBack(hk.editflag, pa);
                            }
                        }
                        if (allWeight) BlendJsonAddMember(hairPaths, pa, "weights", std::move(weights));
                        if (allEditflag) BlendJsonAddMember(hairPaths, pa, "editflags", std::move(editflags));
                    }
                    // world_co only when every emitted key has SDNA world_co (parallel array).
                    if (anyWorld) {
                        bool allWorld = true;
                        for (size_t pi = 0; pi < ps->particles.size() && allWorld; ++pi) {
                            const ParticleData &pd = ps->particles[pi];
                            for (size_t ki = 0; ki < pd.hair.size(); ++ki) {
                                if (!pd.hair[ki].hasWorldCo) {
                                    allWorld = false;
                                    break;
                                }
                            }
                        }
                        if (allWorld) {
                            rapidjson::Value worldPositions(rapidjson::kArrayType);
                            for (size_t pi = 0; pi < ps->particles.size(); ++pi) {
                                const ParticleData &pd = ps->particles[pi];
                                for (size_t ki = 0; ki < pd.hair.size(); ++ki) {
                                    const HairKey &hk = pd.hair[ki];
                                    worldPositions.PushBack(hk.world_co[0], pa);
                                    worldPositions.PushBack(hk.world_co[1], pa);
                                    worldPositions.PushBack(hk.world_co[2], pa);
                                }
                            }
                            BlendJsonAddMember(hairPaths, pa, "worldPositions", std::move(worldPositions));
                            BlendJsonAddString(hairPaths, pa, "worldPositionsSpace", "world");
                        }
                    }
                    // 0al4: birth face index per strand (DNA ParticleData.num) when resolved.
                    {
                        bool anyBirth = false;
                        for (size_t pi = 0; pi < ps->particles.size(); ++pi) {
                            if (!ps->particles[pi].hair.empty() && ps->particles[pi].hasNum &&
                                    ps->particles[pi].num >= 0) {
                                anyBirth = true;
                                break;
                            }
                        }
                        if (anyBirth) {
                            rapidjson::Value birthFace(rapidjson::kArrayType);
                            for (size_t pi = 0; pi < ps->particles.size(); ++pi) {
                                const ParticleData &pd = ps->particles[pi];
                                if (pd.hair.empty()) {
                                    continue;
                                }
                                birthFace.PushBack(pd.hasNum ? pd.num : -1, pa);
                            }
                            BlendJsonAddMember(hairPaths, pa, "birthFace", std::move(birthFace));
                        }
                    }
                    // 0al9: birth UV / foffset / dmcache / PARS_UNEXIST (same strand order).
                    {
                        bool anyFuv = false;
                        bool anyFoff = false;
                        bool anyDm = false;
                        bool anyFlag = false;
                        for (size_t pi = 0; pi < ps->particles.size(); ++pi) {
                            const ParticleData &pd = ps->particles[pi];
                            if (pd.hair.empty()) {
                                continue;
                            }
                            anyFuv = anyFuv || pd.hasFuv;
                            anyFoff = anyFoff || pd.hasFoffset;
                            anyDm = anyDm || pd.hasNumDmcache;
                            anyFlag = anyFlag || pd.hasFlag;
                        }
                        if (anyFuv) {
                            rapidjson::Value fuv(rapidjson::kArrayType);
                            for (size_t pi = 0; pi < ps->particles.size(); ++pi) {
                                const ParticleData &pd = ps->particles[pi];
                                if (pd.hair.empty()) {
                                    continue;
                                }
                                if (pd.hasFuv) {
                                    fuv.PushBack(pd.fuv[0], pa);
                                    fuv.PushBack(pd.fuv[1], pa);
                                    fuv.PushBack(pd.fuv[2], pa);
                                    fuv.PushBack(pd.fuv[3], pa);
                                } else {
                                    fuv.PushBack(0.f, pa);
                                    fuv.PushBack(0.f, pa);
                                    fuv.PushBack(0.f, pa);
                                    fuv.PushBack(0.f, pa);
                                }
                            }
                            BlendJsonAddMember(hairPaths, pa, "fuv", std::move(fuv));
                        }
                        if (anyFoff) {
                            rapidjson::Value foffset(rapidjson::kArrayType);
                            for (size_t pi = 0; pi < ps->particles.size(); ++pi) {
                                const ParticleData &pd = ps->particles[pi];
                                if (pd.hair.empty()) {
                                    continue;
                                }
                                foffset.PushBack(pd.hasFoffset ? pd.foffset : 0.f, pa);
                            }
                            BlendJsonAddMember(hairPaths, pa, "foffset", std::move(foffset));
                        }
                        if (anyDm) {
                            rapidjson::Value numDm(rapidjson::kArrayType);
                            for (size_t pi = 0; pi < ps->particles.size(); ++pi) {
                                const ParticleData &pd = ps->particles[pi];
                                if (pd.hair.empty()) {
                                    continue;
                                }
                                numDm.PushBack(pd.hasNumDmcache ? pd.num_dmcache : 0, pa);
                            }
                            BlendJsonAddMember(hairPaths, pa, "num_dmcache", std::move(numDm));
                        }
                        if (anyFlag) {
                            rapidjson::Value flags(rapidjson::kArrayType);
                            rapidjson::Value unexist(rapidjson::kArrayType);
                            for (size_t pi = 0; pi < ps->particles.size(); ++pi) {
                                const ParticleData &pd = ps->particles[pi];
                                if (pd.hair.empty()) {
                                    continue;
                                }
                                flags.PushBack(pd.hasFlag ? pd.flag : 0, pa);
                                const bool un =
                                        pd.hasFlag &&
                                        ((pd.flag & ParticleData::Flag_Unexist) != 0);
                                unexist.PushBack(un, pa);
                            }
                            BlendJsonAddMember(hairPaths, pa, "flag", std::move(flags));
                            BlendJsonAddMember(hairPaths, pa, "unexist", std::move(unexist));
                        }
                        // DNA ParticleData.alive - same strand order as positions/fuv.
                        // Emit only when every hair strand resolves alive and/or UNEXIST.
                        // UNEXIST flag overrides alive enum label (Host dens / draw).
                        {
                            bool allAliveResolved = true;
                            bool anyHair = false;
                            for (size_t pi = 0; pi < ps->particles.size(); ++pi) {
                                const ParticleData &pd = ps->particles[pi];
                                if (pd.hair.empty()) {
                                    continue;
                                }
                                anyHair = true;
                                const bool un =
                                        pd.hasFlag &&
                                        ((pd.flag & ParticleData::Flag_Unexist) != 0);
                                if (!pd.hasAlive && !un) {
                                    allAliveResolved = false;
                                    break;
                                }
                            }
                            if (anyHair && allAliveResolved) {
                                rapidjson::Value alive(rapidjson::kArrayType);
                                for (size_t pi = 0; pi < ps->particles.size(); ++pi) {
                                    const ParticleData &pd = ps->particles[pi];
                                    if (pd.hair.empty()) {
                                        continue;
                                    }
                                    const char *lab = "ALIVE";
                                    if (pd.hasFlag &&
                                            ((pd.flag & ParticleData::Flag_Unexist) != 0)) {
                                        lab = "UNEXIST";
                                    } else {
                                        switch (pd.alive) {
                                        case ParticleData::Alive_Dead: lab = "DEAD"; break;
                                        case ParticleData::Alive_Unborn: lab = "UNBORN"; break;
                                        case ParticleData::Alive_Alive: lab = "ALIVE"; break;
                                        case ParticleData::Alive_Dying: lab = "DYING"; break;
                                        case ParticleData::Alive_Killed: lab = "KILLED"; break;
                                        default:
                                            lab = nullptr;
                                            break;
                                        }
                                    }
                                    if (lab != nullptr) {
                                        BlendJsonPushString(alive, pa, lab);
                                    } else {
                                        alive.PushBack(static_cast<int>(pd.alive), pa);
                                    }
                                }
                                BlendJsonAddMember(hairPaths, pa, "alive", std::move(alive));
                            }
                        }
                    }
                    // 0al3: align Presence frame with MeshCache.eval_frame when authored.
                    {
                        float evalFrame = 0.f;
                        bool hasEval = false;
                        BlendPtrVisit mods;
                        for (std::shared_ptr<ElemBase> mnode = obj->modifiers.first;
                                mnode && mods.enter(mnode.get());
                                mnode = BlendDnaListNext(*mnode)) {
                            const ModifierData *mheader = BlendModifierHeader(*mnode);
                            if (mheader == nullptr || mheader->type != ModifierData::eModifierType_MeshCache) {
                                continue;
                            }
                            if (mnode->dna_type == nullptr ||
                                    !BlendElemConvertedHullIs(*mnode, "MeshCacheModifierData")) {
                                continue;
                            }
                            const auto *mc = static_cast<const MeshCacheModifierData *>(mnode.get());
                            evalFrame = mc->eval_frame;
                            hasEval = true;
                            break;
                        }
                        if (hasEval) {
                            BlendJsonAddDouble(hairPaths, pa, "evalFrame", evalFrame);
                            if (anyWorld) {
                                BlendJsonAddDouble(hairPaths, pa, "worldPositionsEvalFrame", evalFrame);
                            }
                        }
                    }
                    BlendJsonAddMember(settings, pa, "hairPaths", std::move(hairPaths));
                } else if (p.type == ParticleSettings::Type_Hair) {
                    BlendJsonAddBool(settings, pa, "hairPathsResolved", false);
                    conv.skippedCategories.push_back(
                            std::string("BLEND_C14_hair_paths_unresolved:") +
                            (objName ? objName : "?") + "/" + (psName ? psName : "?"));
                }
                // ChildParticle metadata can exist even without parent HairKey arrays.
                if (!ps->child.empty()) {
                    size_t childWithFuv = 0;
                    for (size_t ci = 0; ci < ps->child.size(); ++ci) {
                        if (ps->child[ci].hasFuv) {
                            ++childWithFuv;
                        }
                    }
                    {
                        rapidjson::Value childHair(rapidjson::kObjectType);
                        BlendJsonAddString(childHair, pa, "source", "ChildParticle");
                        BlendJsonAddString(childHair, pa, "arraysKind", "childParticleMeta");
                        BlendJsonAddBool(childHair, pa, "arraysResolved", false);
                        BlendJsonAddBool(childHair, pa, "pathsResolved", false);
                        BlendJsonAddUint(childHair, pa, "strandCount",
                                static_cast<unsigned>(ps->child.size()));
                        if (childWithFuv == ps->child.size()) {
                            rapidjson::Value fuv(rapidjson::kArrayType);
                            for (const ChildParticle &cp : ps->child) {
                                fuv.PushBack(cp.fuv[0], pa);
                                fuv.PushBack(cp.fuv[1], pa);
                                fuv.PushBack(cp.fuv[2], pa);
                                fuv.PushBack(cp.fuv[3], pa);
                            }
                            BlendJsonAddMember(childHair, pa, "fuv", std::move(fuv));
                        }
                        bool anyChildFace = false;
                        bool anyChildParent = false;
                        bool anyChildFoff = false;
                        for (size_t ci = 0; ci < ps->child.size(); ++ci) {
                            anyChildFace = anyChildFace || ps->child[ci].hasNum;
                            anyChildParent = anyChildParent || ps->child[ci].hasParent;
                            anyChildFoff = anyChildFoff || ps->child[ci].hasFoffset;
                        }
                        if (anyChildFace) {
                            rapidjson::Value birthFace(rapidjson::kArrayType);
                            for (size_t ci = 0; ci < ps->child.size(); ++ci) {
                                birthFace.PushBack(ps->child[ci].hasNum ? ps->child[ci].num : -1, pa);
                            }
                            BlendJsonAddMember(childHair, pa, "birthFace", std::move(birthFace));
                        }
                        if (anyChildParent) {
                            rapidjson::Value parent(rapidjson::kArrayType);
                            for (size_t ci = 0; ci < ps->child.size(); ++ci) {
                                parent.PushBack(ps->child[ci].hasParent ? ps->child[ci].parent : -1, pa);
                            }
                            BlendJsonAddMember(childHair, pa, "parent", std::move(parent));
                        }
                        const bool hasPa = ps->child.front().hasPa;
                        const bool hasW = ps->child.front().hasW;
                        if (hasPa || hasW) {
                            rapidjson::Value indices(rapidjson::kArrayType);
                            rapidjson::Value weights(rapidjson::kArrayType);
                            for (const ChildParticle &cp : ps->child) {
                                for (size_t j = 0; j < 4; ++j) {
                                    if (hasPa) indices.PushBack(cp.pa[j], pa);
                                    if (hasW) weights.PushBack(cp.w[j], pa);
                                }
                            }
                            if (hasPa) BlendJsonAddMember(childHair, pa, "pa", std::move(indices));
                            if (hasW) BlendJsonAddMember(childHair, pa, "w", std::move(weights));
                        }
                        if (anyChildFoff) {
                            rapidjson::Value foffset(rapidjson::kArrayType);
                            for (size_t ci = 0; ci < ps->child.size(); ++ci) {
                                foffset.PushBack(ps->child[ci].hasFoffset ? ps->child[ci].foffset : 0.f, pa);
                            }
                            BlendJsonAddMember(childHair, pa, "foffset", std::move(foffset));
                        }
                        BlendJsonAddMember(settings, pa, "childHairPaths", std::move(childHair));
                        conv.skippedCategories.push_back(
                                std::string("BLEND_C14_child_paths_unresolved:") +
                                (objName ? objName : "?") + "/" + (psName ? psName : "?"));
                    }
                } else if (p.type == ParticleSettings::Type_Hair && p.hasChildtype &&
                        p.childtype == ParticleSettings::Child_Faces) {
                    // 0al64: DNA child[] empty + INTERPOLATED (PART_CHILD_FACES) —
                    // HostEval recipe tag only (no invent ChildParticle / Depsgraph).
                    // Omit when meta path above already emitted childHairPaths.
                    rapidjson::Value childHair(rapidjson::kObjectType);
                    BlendJsonAddString(childHair, pa, "arraysKind", "hostEval");
                    BlendJsonAddBool(childHair, pa, "arraysResolved", false);
                    BlendJsonAddBool(childHair, pa, "pathsResolved", false);
                    BlendJsonAddString(childHair, pa, "hostEval", "hair_child_faces_v1");
                    BlendJsonAddMember(settings, pa, "childHairPaths", std::move(childHair));
                }
            }
            if (p.id.name[0] != '\0') {
                BlendJsonAddStringN(settings, pa, "settings_name", p.id.name + 2, MaxNameLen - 2);
            }
            // 0al4: PS vertex groups + density face mask from DNA dvert (no invent).
            {
                const Mesh *emesh = (obj->type == Object::Type_MESH && obj->data) ?
                                            static_cast<const Mesh *>(obj->data.get()) :
                                            nullptr;
                std::vector<std::string> vgNames;
                BlendCollectDeformGroupNames(obj, emesh, vgNames);
                if (ps->hasVgroup) {
                    rapidjson::Value vgs(rapidjson::kObjectType);
                    for (int si = 0; si < ParticleSystem::VG_Tot; ++si) {
                        const short idx1 = ps->vgroup[si];
                        if (idx1 <= 0) {
                            continue;
                        }
                        const int defNr = static_cast<int>(idx1) - 1;
                        if (defNr < 0 || static_cast<size_t>(defNr) >= vgNames.size()) {
                            continue;
                        }
                        if (vgNames[static_cast<size_t>(defNr)].empty()) {
                            continue;
                        }
                        const char *slot = BlendParticleVgSlotName(si);
                        if (slot == nullptr) {
                            continue;
                        }
                        BlendJsonAddString(vgs, pa, slot, vgNames[static_cast<size_t>(defNr)]);
                        if (ps->hasVgNeg && (ps->vg_neg & (1 << si)) != 0) {
                            const std::string negKey = std::string(slot) + "Neg";
                            BlendJsonAddBool(vgs, pa, negKey.c_str(), true);
                        }
                    }
                    if (BlendJsonHasContent(vgs)) {
                        BlendJsonAddMember(settings, pa, "vertexGroups", std::move(vgs));
                    }
                    // Density VG -> faceMask / faceDensity (Host skip cavity strands)
                    // + 0al67 continuous densByVert for PART_CHILD_FACES HostEval.
                    if (emesh != nullptr && ps->vgroup[ParticleSystem::VG_Density] > 0) {
                        const int defNr = static_cast<int>(ps->vgroup[ParticleSystem::VG_Density]) - 1;
                        const bool invert = ps->hasVgNeg &&
                                            (ps->vg_neg & (1 << ParticleSystem::VG_Density)) != 0;
                        std::vector<int> faceMask;
                        std::vector<float> faceDensity;
                        if (BlendFaceDensityFromVgroup(*emesh, defNr, invert, faceMask, faceDensity)) {
                            BlendJsonAddIntArray(settings, pa, "faceMask", faceMask);
                            BlendJsonAddFloatArray(settings, pa, "faceDensity", faceDensity);
                            BlendJsonAddString(settings, pa, "faceMaskSource", "vertex_group_density");
                        }
                        std::vector<float> densByVert;
                        if (BlendDensByVertFromVgroup(*emesh, defNr, invert, densByVert)) {
                            BlendJsonAddFloatArray(settings, pa, "densByVert", densByVert);
                            BlendJsonAddString(settings, pa, "densByVertSource", "vertex_group_density");
                            BlendJsonAddUint(settings, pa, "densByVertCount",
                                    static_cast<unsigned>(densByVert.size()));
                        }
                    }
                }
            }
            // 0al6: typedMaterial = PATH render object/mesh slot mat (DNA omat).
            // 0al4: settingsMaterial = ParticleSettings name when MTex maps queue a
            // synthetic typed mat (Host influence maps). Do not overload typedMaterial.
            if (p.hasOmat) {
                BlendJsonAddInt(settings, pa, "omat", static_cast<int>(p.omat));
            }
            if (p.hasOmat && p.omat >= 1) {
                const size_t idx = static_cast<size_t>(p.omat - 1);
                std::shared_ptr<Material> slotShared;
                if (idx < obj->mat.size() && obj->mat[idx]) {
                    slotShared = obj->mat[idx];
                } else if (obj->type == Object::Type_MESH && obj->data) {
                    const Mesh *emesh = static_cast<const Mesh *>(obj->data.get());
                    if (emesh != nullptr && idx < emesh->mat.size() && emesh->mat[idx]) {
                        slotShared = emesh->mat[idx];
                    }
                }
                if (slotShared && slotShared->id.name[2] != '\0') {
                    const std::string slotName = BlendBoundedString(slotShared->id.name + 2, MaxNameLen - 2);
                    BlendJsonAddString(settings, pa, "typedMaterial", slotName);
                    bool inRaw = false;
                    for (const auto &mr : conv.materials_raw) {
                        if (mr.get() == slotShared.get()) {
                            inRaw = true;
                            break;
                        }
                    }
                    if (!inRaw) {
                        conv.materials_raw.push_back(slotShared);
                    }
                }
            }
            if (p.id.name[2] != '\0') {
                bool anyMtex = false;
                for (size_t ti = 0; ti < sizeof(p.mtex) / sizeof(p.mtex[0]); ++ti) {
                    if (!p.mtex[ti] || !p.mtex[ti]->tex || !p.mtex[ti]->tex->ima) {
                        continue;
                    }
                    aiString embedName;
                    if (!BlendEnsureEmbeddedImage(p.mtex[ti]->tex->ima.get(), conv, embedName)) {
                        continue;
                    }
                    anyMtex = true;
                    break;
                }
                if (anyMtex) {
                    const std::string settingsName = BlendBoundedString(p.id.name + 2, MaxNameLen - 2);
                    BlendJsonAddString(settings, pa, "settingsMaterial", settingsName);
                    bool queued = false;
                    for (const ParticleSettings *queuedPart : conv.pendingParticleMtex) {
                        if (queuedPart == &p) {
                            queued = true;
                            break;
                        }
                    }
                    if (!queued) {
                        conv.pendingParticleMtex.push_back(&p);
                    }
                }
            }
        } else {
            BlendJsonAddString(settings, pa, "source", "ParticleSystem");
        }
        {
            const PointCache *psCache = ps->pointcache.get();
            if (psCache == nullptr && ps->hasPtcaches && ps->ptcaches.first) {
                psCache = dynamic_cast<const PointCache *>(ps->ptcaches.first.get());
            }
            if (psCache != nullptr) {
                BlendEmitPointCacheRef(settings, pa, *psCache, &conv, "particles");
            }
        }
        if (ps->clmd) {
            BlendEmitClothModifierPresence(settings, pa, *ps->clmd, &conv);
        }
        BlendJsonAddMember(partDoc, pa, "settings", std::move(settings));
        BlendPushPhysicsInv(conv.physicsParticleNodes, objName, std::move(partDoc));

        // C13 PointInstancer inventory for collection/object render (Presence: TRS only if DNA particles[]).
        if (ps->part) {
            const ParticleSettings &p = *ps->part;
            if (p.ren_as == ParticleSettings::Draw_Collection || p.ren_as == ParticleSettings::Draw_Object) {
                ConversionData::PointInstancerPending pi;
                pi.emitterName = objName;
                pi.systemName = psName;
                if (p.id.name[0] != '\0') {
                    pi.settingsName = BlendBoundedString(p.id.name + 2, MaxNameLen - 2);
                }
                pi.ren_as = p.ren_as;
                pi.from = p.from;
                pi.distr = p.distr;
                pi.flag = p.flag;
                pi.totpart = p.totpart;
                pi.seed = ps->seed;
                pi.size = p.size;
                pi.randsize = p.randsize;
                pi.jitfac = p.jitfac;
                pi.part_type = p.type;
                pi.hasPartType = true;
                // DNA Object.scale - Host FACE area-weight in object space (PART_EDISTR).
                pi.emitterObjectScale[0] = obj->scale[0];
                pi.emitterObjectScale[1] = obj->scale[1];
                pi.emitterObjectScale[2] = obj->scale[2];
                pi.hasEmitterObjectScale = true;
                switch (p.type) {
                case ParticleSettings::Type_Emitter: pi.part_kind = "emitter"; break;
                case ParticleSettings::Type_Hair: pi.part_kind = "hair"; break;
                case ParticleSettings::Type_Fluid: pi.part_kind = "fluid"; break;
                default: break;
                }
                if (p.ren_as == ParticleSettings::Draw_Collection) {
                    pi.ren_as_kind = "collection";
                } else if (p.ren_as == ParticleSettings::Draw_Object) {
                    pi.ren_as_kind = "object";
                }
                // DNA eParticleFrom / eParticleDistribution labels for Host eval.
                if (p.from == 1) {
                    pi.from_kind = "face";
                } else if (p.from == 0) {
                    pi.from_kind = "vert";
                } else if (p.from == 2) {
                    pi.from_kind = "volume";
                }
                if (p.distr == 0) {
                    pi.distr_kind = "jit";
                } else if (p.distr == 1) {
                    pi.distr_kind = "rand";
                } else if (p.distr == 2) {
                    pi.distr_kind = "grid";
                }
                if (p.hasPhystype) {
                    pi.phystype = p.phystype;
                    pi.hasPhystype = true;
                }
                if (p.hasDrawAs) {
                    pi.draw_as = p.draw_as;
                    pi.hasDrawAs = true;
                }
                if (p.hasDraw) {
                    pi.draw = p.draw;
                    pi.hasDraw = true;
                }
                if (p.hasUserjit) {
                    pi.userjit = p.userjit;
                    pi.hasUserjit = true;
                }
                if (p.hasGridRes) {
                    pi.grid_res = p.grid_res;
                    pi.hasGridRes = true;
                }
                if (p.hasGridRand) {
                    pi.grid_rand = p.grid_rand;
                    pi.hasGridRand = true;
                }
                if (p.hasRandlife) {
                    pi.randlife = p.randlife;
                    pi.hasRandlife = true;
                }
                if (p.hasRandlength) {
                    pi.randlength = p.randlength;
                    pi.hasRandlength = true;
                }
                if (p.hasHairStep) {
                    pi.hair_step = p.hair_step;
                    pi.hasHairStep = true;
                }
                if (p.hasDrawStep) {
                    pi.draw_step = p.draw_step;
                    pi.hasDrawStep = true;
                }
                if (p.hasRenStep) {
                    pi.ren_step = p.ren_step;
                    pi.hasRenStep = true;
                }
                if (p.hasNormfac) {
                    pi.normfac = p.normfac;
                    pi.hasHairLength = true;
                }
                if (p.hasRotmode) {
                    pi.rotmode = p.rotmode;
                    pi.hasRotmode = true;
                }
                if (p.hasAvemode) {
                    pi.avemode = p.avemode;
                    pi.hasAvemode = true;
                }
                if (p.hasPhasefac) {
                    pi.phasefac = p.phasefac;
                    pi.hasPhasefac = true;
                }
                if (p.hasRandphasefac) {
                    pi.randphasefac = p.randphasefac;
                    pi.hasRandphasefac = true;
                }
                if (p.hasAvefac) {
                    pi.avefac = p.avefac;
                    pi.hasAvefac = true;
                }
                if (p.hasRandrotfac) {
                    pi.randrotfac = p.randrotfac;
                    pi.hasRandrotfac = true;
                }
                if (p.hasTanphase) {
                    pi.tanphase = p.tanphase;
                    pi.hasTanphase = true;
                }
                if (p.instance_collection && p.instance_collection->id.name[0] != '\0') {
                    pi.collectionName = BlendBoundedString(p.instance_collection->id.name + 2, MaxNameLen - 2);
                } else if (p.dup_group && p.dup_group->id.name[0] != '\0') {
                    pi.collectionName = BlendBoundedString(p.dup_group->id.name + 2, MaxNameLen - 2);
                }
                if (p.dup_ob && p.dup_ob->id.name[0] != '\0') {
                    pi.instanceObjectName = BlendBoundedString(p.dup_ob->id.name + 2, MaxNameLen - 2);
                }
                for (std::shared_ptr<ParticleDupliWeight> dw =
                                std::static_pointer_cast<ParticleDupliWeight>(p.dupliweights.first);
                        dw;
                        dw = std::static_pointer_cast<ParticleDupliWeight>(dw->next)) {
                    if (dw->ob && dw->ob->id.name[0] != '\0') {
                        pi.prototypeNames.emplace_back(BlendBoundedString(dw->ob->id.name + 2, MaxNameLen - 2));
                        pi.prototypeCounts.push_back(static_cast<int>(dw->count));
                        pi.prototypeIndices.push_back(static_cast<int>(dw->index));
                    }
                }
                if (pi.prototypeNames.empty() && !pi.instanceObjectName.empty()) {
                    pi.prototypeNames.push_back(pi.instanceObjectName);
                    pi.prototypeCounts.push_back(1);
                    pi.prototypeIndices.push_back(0);
                }
                // Hair instances need the evaluated path transform, not ParticleData.state.
                // Non-hair particle states are stored in world space.
                pi.needsHairPathEvaluation = p.type == ParticleSettings::Type_Hair && !ps->particles.empty();
                if (p.type != ParticleSettings::Type_Hair && !ps->particles.empty()) {
                    const size_t n = ps->particles.size();
                    pi.positions.reserve(n * 3);
                    pi.orients.reserve(n * 4);
                    pi.scales.reserve(n);
                    pi.protoIndices.reserve(n);
                    const size_t nproto = pi.prototypeNames.size();
                    for (size_t i = 0; i < n; ++i) {
                        const ParticleData &pd = ps->particles[i];
                        pi.positions.push_back(pd.state.co[0]);
                        pi.positions.push_back(pd.state.co[1]);
                        pi.positions.push_back(pd.state.co[2]);
                        pi.orients.push_back(pd.state.rot[0]);
                        pi.orients.push_back(pd.state.rot[1]);
                        pi.orients.push_back(pd.state.rot[2]);
                        pi.orients.push_back(pd.state.rot[3]);
                        pi.scales.push_back(pd.size);
                        if (nproto > 0) {
                            pi.protoIndices.push_back(static_cast<int>(i % nproto));
                        }
                    }
                    pi.arraysResolved = true;
                    pi.arraysSource = "dna_particles";
                    pi.positionsSpace = "world";
                }
                // DNA PointCache: Presence like BLEND_mesh_cache (path + meta; no .bphys decode).
                {
                    const PointCache *pc = ps->pointcache.get();
                    if (pc == nullptr && ps->hasPtcaches && ps->ptcaches.first) {
                        pc = dynamic_cast<const PointCache *>(ps->ptcaches.first.get());
                    }
                    if (pc != nullptr) {
                        pi.hasPointCache = true;
                        if (pc->hasFlag) {
                            pi.pointCacheFlag = pc->flag;
                            pi.hasPointCacheFlag = true;
                        }
                        if (pc->hasStep) {
                            pi.pointCacheStep = pc->step;
                            pi.hasPointCacheStep = true;
                        }
                        if (pc->hasStartframe) {
                            pi.pointCacheStartframe = pc->startframe;
                            pi.hasPointCacheStartframe = true;
                        }
                        if (pc->hasEndframe) {
                            pi.pointCacheEndframe = pc->endframe;
                            pi.hasPointCacheEndframe = true;
                        }
                        if (pc->hasTotpoint) {
                            pi.pointCacheTotpoint = pc->totpoint;
                            pi.hasPointCacheTotpoint = true;
                        }
                        if (pc->hasIndex) {
                            pi.pointCacheIndex = pc->index;
                            pi.hasPointCacheIndex = true;
                        }
                        if (pc->hasCompression) {
                            pi.pointCacheCompression = pc->compression;
                            pi.hasPointCacheCompression = true;
                        }
                        if (pc->hasName && pc->name[0] != '\0') {
                            pi.pointCacheName = pc->name;
                            pi.hasPointCacheName = true;
                        }
                        // Presence: cachePath only when DNA path string is non-empty.
                        if (pc->hasPath && pc->path[0] != '\0') {
                            pi.pointCachePath = pc->path;
                            pi.hasPointCachePath = true;
                        }
                    }
                }
                conv.pointInstancers.push_back(std::move(pi));
            }
        }
    }

    int stackSlot = 0;
    BlendPtrVisit mods;
    for (std::shared_ptr<ElemBase> modNode = obj->modifiers.first;
            modNode && mods.enter(modNode.get());
            modNode = BlendDnaListNext(*modNode), ++stackSlot) {
        const ModifierData *header = BlendModifierHeader(*modNode);
        if (header == nullptr) {
            continue;
        }
        const ElemBase *cur = modNode.get();
        const ModifierData &dat = *header;
        std::vector<ConversionData::PhysicsInvNode> *bag = nullptr;
        const char *bagKey = nullptr;
        bool wantMeshMatBind = false;
        switch (dat.type) {
        case ModifierData::eModifierType_Softbody:
            bag = &conv.physicsSoftNodes;
            bagKey = "softbody";
            break;
        case ModifierData::eModifierType_Cloth:
            bag = &conv.physicsClothNodes;
            bagKey = "cloth";
            break;
        case ModifierData::eModifierType_Fluidsim:
        case ModifierData::eModifierType_Fluid:
            bag = &conv.physicsFluidNodes;
            bagKey = "fluid";
            wantMeshMatBind = true;
            break;
        case ModifierData::eModifierType_Smoke:
            bag = &conv.physicsSmokeNodes;
            bagKey = "smoke";
            wantMeshMatBind = true;
            break;
        case ModifierData::eModifierType_ParticleSystem:
            bag = &conv.physicsParticleNodes;
            bagKey = "particles";
            break;
        case ModifierData::eModifierType_Explode:
            bag = &conv.physicsBlastNodes;
            bagKey = "blast";
            wantMeshMatBind = true;
            break;
        case ModifierData::eModifierType_Ocean:
            bag = &conv.physicsOceanNodes;
            bagKey = "ocean";
            wantMeshMatBind = true;
            break;
        case ModifierData::eModifierType_DynamicPaint:
            bag = &conv.physicsDynamicPaintNodes;
            bagKey = "dynamic_paint";
            break;
        case ModifierData::eModifierType_Solidify:
            bag = &conv.physicsSolidifyNodes;
            bagKey = "solidify";
            break;
        case ModifierData::eModifierType_MeshCache:
            bag = &conv.meshCacheNodes;
            bagKey = "mesh_cache";
            wantMeshMatBind = true;
            break;
        case ModifierData::eModifierType_MeshSequenceCache:
            bag = &conv.meshCacheNodes;
            bagKey = "mesh_sequence_cache";
            wantMeshMatBind = true;
            break;
        case ModifierData::eModifierType_Collision:
            bag = &conv.physicsCollisionNodes;
            bagKey = "collision";
            wantMeshMatBind = true;
            break;
        case ModifierData::eModifierType_Curve:
            bag = &conv.physicsCurveNodes;
            bagKey = "curve";
            wantMeshMatBind = true;
            break;
        case ModifierData::eModifierType_Nodes: {
            const char *emitClassN = "unreadable";
            const char *nodesBag = nullptr;
            bool gnBlast = false;
            BlendClassifyNodesModifierBag(dat.name, objName, emitClassN, nodesBag, gnBlast);
            if (gnBlast) {
                conv.skippedCategories.push_back(
                        std::string("BLEND_physics_blast_geometry_nodes_unevaluated:") +
                        (objName ? objName : "?") + "/" + dat.name);
                break;
            }
            if (nodesBag == nullptr) {
                break;
            }
            if (BlendCStrEq(nodesBag, "cloth")) {
                bag = &conv.physicsClothNodes;
                bagKey = "cloth";
            } else if (BlendCStrEq(nodesBag, "softbody")) {
                bag = &conv.physicsSoftNodes;
                bagKey = "softbody";
            } else if (BlendCStrEq(nodesBag, "fluid")) {
                bag = &conv.physicsFluidNodes;
                bagKey = "fluid";
                wantMeshMatBind = true;
            } else if (BlendCStrEq(nodesBag, "particles")) {
                bag = &conv.physicsParticleNodes;
                bagKey = "particles";
            } else if (BlendCStrEq(nodesBag, "nodes")) {
                bag = &conv.physicsNodesModifierNodes;
                bagKey = "nodes";
            }
            break;
        }
        default:
            break;
        }
        if (bag == nullptr) {
            continue;
        }

        rapidjson::Document nodeJson = BlendJsonNewObject();
        auto &na = nodeJson.GetAllocator();
        BlendJsonAddString(nodeJson, na, "name", objName);
        BlendJsonAddString(nodeJson, na, "modifier", dat.name);
        BlendJsonAddString(nodeJson, na, "type", bagKey);
        BlendJsonAddInt(nodeJson, na, "stackSlot", stackSlot);
        BlendJsonAddString(nodeJson, na, "emitClass", "deferred");
        if (wantMeshMatBind) {
            BlendAppendNodeMeshMaterialBind(nodeJson, na, node, conv, obj);
        }
        rapidjson::Value settings(rapidjson::kObjectType);
        BlendJsonAddInt(settings, na, "mode", dat.mode);
        if (dat.type == ModifierData::eModifierType_Nodes) {
            BlendJsonAddString(settings, na, "source", "NodesModifierData");
            if (cur->dna_type != nullptr && BlendElemConvertedHullIs(*(cur), "NodesModifierData")) {
                BlendAppendNodesModifierPresence(
                        settings, na, *static_cast<const NodesModifierData *>(cur));
            }
        }
        if (dat.type == ModifierData::eModifierType_Cloth) {
            BlendJsonAddString(settings, na, "source", "ClothModifierData");
            if (cur->dna_type != nullptr &&
                    BlendElemConvertedHullIs(*(cur), "ClothModifierData")) {
                const auto *cloth = static_cast<const ClothModifierData *>(cur);
                BlendEmitClothModifierPresence(settings, na, *cloth, &conv);
            }
        }
        if (dat.type == ModifierData::eModifierType_Explode) {
            BlendJsonAddString(settings, na, "source", "ExplodeModifierData");
        }
        if (dat.type == ModifierData::eModifierType_Fluid &&
                cur->dna_type != nullptr &&
                BlendElemConvertedHullIs(*(cur), "FluidModifierData")) {
            const auto *fluid = static_cast<const FluidModifierData *>(cur);
            const char *role = "unknown";
            if (fluid->type & FluidModifierData::MOD_FLUID_TYPE_DOMAIN) {
                role = "domain";
            } else if (fluid->type & FluidModifierData::MOD_FLUID_TYPE_FLOW) {
                role = "flow";
                if (fluid->flow) {
                    if (fluid->flow->behavior == FluidFlowSettings::Behavior_Inflow) {
                        role = "inflow";
                    } else if (fluid->flow->behavior == FluidFlowSettings::Behavior_Outflow) {
                        role = "outflow";
                    }
                }
            } else if (fluid->type & FluidModifierData::MOD_FLUID_TYPE_EFFEC) {
                role = "obstacle";
                if (fluid->effector) {
                    if (fluid->effector->type == FluidEffectorSettings::Type_Guide) {
                        role = "guide";
                    } else if (fluid->effector->type == FluidEffectorSettings::Type_Collision) {
                        role = "collision";
                    }
                }
            }
            BlendJsonAddString(settings, na, "fluid_role", role);
            if (fluid->domain) {
                const FluidDomainSettings &dom = *fluid->domain;
                // Keep Host aliases (domain_type / cache / adaptive / openvdb kinds).
                if (dom.present.count("type") != 0) {
                    if (dom.type == FluidDomainSettings::Domain_Gas) {
                        BlendJsonAddString(settings, na, "domain_type", "gas");
                    } else if (dom.type == FluidDomainSettings::Domain_Liquid) {
                        BlendJsonAddString(settings, na, "domain_type", "liquid");
                    }
                }
                if (dom.present.count("cache_directory") != 0 || dom.present.count("cache_frame_start") != 0 ||
                        dom.present.count("cache_frame_end") != 0 || dom.present.count("cache_type") != 0 ||
                        dom.present.count("cache_data_format") != 0) {
                    rapidjson::Value cache(rapidjson::kObjectType);
                    if (dom.present.count("cache_directory") != 0) {
                        BlendJsonAddString(cache, na, "directory", dom.cache_directory);
                        BlendJsonAddBool(cache, na, "directoryBlendRelative",
                                dom.cache_directory[0] == '/' && dom.cache_directory[1] == '/');
                    }
                    if (dom.present.count("cache_data_format") != 0) {
                        BlendJsonAddInt(cache, na, "data_format", static_cast<int>(dom.cache_data_format));
                    }
                    if (dom.present.count("cache_frame_start") != 0) {
                        BlendJsonAddInt(cache, na, "frame_start", dom.cache_frame_start);
                    }
                    if (dom.present.count("cache_frame_end") != 0) {
                        BlendJsonAddInt(cache, na, "frame_end", dom.cache_frame_end);
                    }
                    if (dom.present.count("cache_type") != 0) {
                        BlendJsonAddInt(cache, na, "type", dom.cache_type);
                    }
                    BlendJsonAddMember(settings, na, "cache", std::move(cache));
                }
                if (dom.present.count("maxres") != 0) {
                    BlendJsonAddInt(settings, na, "maxres", dom.maxres);
                }
                if (dom.present.count("res") != 0) {
                    rapidjson::Value res(rapidjson::kArrayType);
                    res.PushBack(dom.res[0], na);
                    res.PushBack(dom.res[1], na);
                    res.PushBack(dom.res[2], na);
                    BlendJsonAddMember(settings, na, "res", std::move(res));
                }
                if (dom.present.count("base_res") != 0) {
                    rapidjson::Value baseRes(rapidjson::kArrayType);
                    baseRes.PushBack(dom.base_res[0], na);
                    baseRes.PushBack(dom.base_res[1], na);
                    baseRes.PushBack(dom.base_res[2], na);
                    BlendJsonAddMember(settings, na, "base_res", std::move(baseRes));
                }
                if (dom.present.count("adapt_margin") != 0 || dom.present.count("adapt_res") != 0 ||
                        dom.present.count("adapt_threshold") != 0) {
                    rapidjson::Value adaptive(rapidjson::kObjectType);
                    if (dom.present.count("adapt_margin") != 0) {
                        BlendJsonAddInt(adaptive, na, "margin", dom.adapt_margin);
                    }
                    if (dom.present.count("adapt_res") != 0) {
                        BlendJsonAddInt(adaptive, na, "res", dom.adapt_res);
                    }
                    if (dom.present.count("adapt_threshold") != 0) {
                        BlendJsonAddDouble(adaptive, na, "threshold", dom.adapt_threshold);
                    }
                    BlendJsonAddMember(settings, na, "adaptive", std::move(adaptive));
                }
                if (dom.present.count("flags") != 0) {
                    BlendJsonAddInt(settings, na, "flags", dom.flags);
                    if ((dom.flags & (1 << 7)) != 0) {
                        BlendJsonAddBool(settings, na, "use_adaptive_domain", true);
                    }
                }
                if (dom.present.count("cache_data_format") != 0) {
                    BlendJsonAddInt(settings, na, "cache_data_format", dom.cache_data_format);
                    if (dom.cache_data_format == FluidDomainSettings::File_OpenVdb) {
                        BlendJsonAddString(settings, na, "cache_data_format_kind", "openvdb");
                    }
                }
                if (dom.present.count("openvdb_data_depth") != 0) {
                    BlendJsonAddInt(settings, na, "openvdb_data_depth", dom.openvdb_data_depth);
                    const char *depthKind = nullptr;
                    switch (dom.openvdb_data_depth) {
                    case FluidDomainSettings::Vdb_Full: depthKind = "full"; break;
                    case FluidDomainSettings::Vdb_Half: depthKind = "half"; break;
                    case FluidDomainSettings::Vdb_Mini: depthKind = "mini"; break;
                    default: break;
                    }
                    if (depthKind != nullptr) {
                        BlendJsonAddString(settings, na, "openvdb_data_depth_kind", depthKind);
                    }
                }
                // 0al70: full DNA FluidDomainSettings Presence under settings.domain.
                {
                    rapidjson::Value domain(rapidjson::kObjectType);
                    BlendEmitFluidDomainSettings(domain, na, dom);
                    if (!domain.ObjectEmpty()) {
                        BlendJsonAddMember(settings, na, "domain", std::move(domain));
                    }
                }
            }
            if (fluid->flow) {
                const char *flowType = nullptr;
                if (fluid->flow->present.count("type") != 0) {
                    switch (fluid->flow->type) {
                    case FluidFlowSettings::Flow_Smoke: flowType = "smoke"; break;
                    case FluidFlowSettings::Flow_Fire: flowType = "fire"; break;
                    case FluidFlowSettings::Flow_SmokeFire: flowType = "smoke_fire"; break;
                    case FluidFlowSettings::Flow_Liquid: flowType = "liquid"; break;
                    default: break;
                    }
                }
                rapidjson::Value flow(rapidjson::kObjectType);
                BlendEmitFluidFlowSettings(flow, na, *fluid->flow);
                if (flowType != nullptr) {
                    BlendJsonAddString(flow, na, "flow_type", flowType);
                }
                BlendJsonAddMember(settings, na, "flow", std::move(flow));
            }
            if (fluid->effector) {
                rapidjson::Value effector(rapidjson::kObjectType);
                BlendEmitFluidEffectorSettings(effector, na, *fluid->effector);
                BlendJsonAddMember(settings, na, "effector", std::move(effector));
            }
        }
        if (dat.type == ModifierData::eModifierType_Smoke &&
                cur->dna_type != nullptr &&
                BlendElemConvertedHullIs(*(cur), "SmokeModifierData")) {
            const auto *smoke = static_cast<const SmokeModifierData *>(cur);
            const char *role = "unknown";
            if (smoke->type & FluidModifierData::MOD_FLUID_TYPE_DOMAIN) {
                role = "domain";
            } else if (smoke->type & FluidModifierData::MOD_FLUID_TYPE_FLOW) {
                role = "flow";
            } else if (smoke->type & FluidModifierData::MOD_FLUID_TYPE_EFFEC) {
                role = "obstacle";
            }
            // No domain_type on legacy Smoke DNA - Host: smoke bag => gas solver.
            BlendJsonAddString(settings, na, "source", "SmokeModifierData");
            BlendJsonAddString(settings, na, "fluid_role", role);
        }
        // Legacy Elbeem Fluidsim (Blender 2.x) - FluidsimSettings.type bits.
        if (dat.type == ModifierData::eModifierType_Fluidsim &&
                cur->dna_type != nullptr &&
                BlendElemConvertedHullIs(*(cur), "FluidsimModifierData")) {
            const auto *fs = static_cast<const FluidsimModifierData *>(cur);
            BlendJsonAddString(settings, na, "source", "FluidsimModifierData");
            if (fs->fss) {
                const FluidsimSettings &fss = *fs->fss;
                const char *role = "unknown";
                // Prefer specific roles when multiple bits (DNA can OR ENABLE).
                if (fss.type & FluidsimSettings::Type_Domain) {
                    role = "domain";
                } else if (fss.type & FluidsimSettings::Type_Inflow) {
                    role = "inflow";
                } else if (fss.type & FluidsimSettings::Type_Outflow) {
                    role = "outflow";
                } else if (fss.type & FluidsimSettings::Type_Obstacle) {
                    role = "obstacle";
                } else if (fss.type & FluidsimSettings::Type_Fluid) {
                    role = "flow"; // Elbeem fluid body
                } else if (fss.type & FluidsimSettings::Type_Particle) {
                    role = "particle";
                } else if (fss.type & FluidsimSettings::Type_Control) {
                    role = "control";
                }
                BlendJsonAddString(settings, na, "fluid_role", role);
                BlendJsonAddInt(settings, na, "fluidsim_type", static_cast<int>(fss.type));
                // Elbeem is liquid surface sim - domain_type only when Domain bit set.
                if (fss.type & FluidsimSettings::Type_Domain) {
                    BlendJsonAddString(settings, na, "domain_type", "liquid");
                }
                // Keep prior Host aliases when Present.
                if (fss.present.count("resolutionxyz") != 0) {
                    BlendJsonAddInt(settings, na, "resolutionxyz", fss.resolutionxyz);
                }
                if (fss.present.count("previewresxyz") != 0) {
                    BlendJsonAddInt(settings, na, "previewresxyz", fss.previewresxyz);
                }
                if (fss.present.count("realsize") != 0) {
                    BlendJsonAddDouble(settings, na, "realsize", fss.realsize);
                }
                if (fss.present.count("viscosityValue") != 0) {
                    BlendJsonAddDouble(settings, na, "viscosityValue", fss.viscosityValue);
                }
                if (fss.present.count("animStart") != 0) {
                    BlendJsonAddDouble(settings, na, "animStart", fss.animStart);
                }
                if (fss.present.count("animEnd") != 0) {
                    BlendJsonAddDouble(settings, na, "animEnd", fss.animEnd);
                }
                if (fss.present.count("bakeStart") != 0) {
                    BlendJsonAddInt(settings, na, "bakeStart", fss.bakeStart);
                }
                if (fss.present.count("bakeEnd") != 0) {
                    BlendJsonAddInt(settings, na, "bakeEnd", fss.bakeEnd);
                }
                if (fss.present.count("frameOffset") != 0) {
                    BlendJsonAddInt(settings, na, "frameOffset", fss.frameOffset);
                }
                if (fss.present.count("flag") != 0) {
                    BlendJsonAddInt(settings, na, "flag", fss.flag);
                }
                if (fss.present.count("typeFlags") != 0) {
                    BlendJsonAddInt(settings, na, "typeFlags", fss.typeFlags);
                }
                if (fss.present.count("iniVelx") != 0 || fss.present.count("iniVely") != 0 ||
                        fss.present.count("iniVelz") != 0) {
                    BlendJsonAddFloat3(settings, na, "iniVel", fss.iniVelx, fss.iniVely, fss.iniVelz);
                }
                if (fss.present.count("surfdataPath") != 0 && fss.surfdataPath[0] != '\0') {
                    rapidjson::Value cache(rapidjson::kObjectType);
                    BlendJsonAddString(cache, na, "directory", fss.surfdataPath);
                    if (fss.present.count("bakeStart") != 0) {
                        BlendJsonAddInt(cache, na, "frame_start", fss.bakeStart);
                    }
                    if (fss.present.count("bakeEnd") != 0) {
                        BlendJsonAddInt(cache, na, "frame_end", fss.bakeEnd);
                    }
                    BlendJsonAddMember(settings, na, "cache", std::move(cache));
                    if (fss.surfdataPath[0] == '/' && fss.surfdataPath[1] == '/') {
                        BlendJsonAddBool(settings, na, "cachePathBlendRelative", true);
                    }
                }
                // 0al70: full FluidsimSettings DNA Presence.
                {
                    rapidjson::Value full(rapidjson::kObjectType);
                    BlendEmitFluidsimSettings(full, na, fss);
                    if (!full.ObjectEmpty()) {
                        BlendJsonAddMember(settings, na, "fluidsim", std::move(full));
                    }
                }
            } else {
                conv.skippedCategories.push_back(
                        std::string("BLEND_fluidsim_no_settings:") + (objName ? objName : "?") + "/" +
                        dat.name);
            }
        }
        if (dat.type == ModifierData::eModifierType_Collision &&
                cur->dna_type != nullptr &&
                BlendElemConvertedHullIs(*(cur), "CollisionModifierData")) {
            BlendJsonAddString(settings, na, "source", "CollisionModifierData");
            if (obj->pd) {
                BlendJsonAddInt(settings, na, "deflect", static_cast<int>(obj->pd->deflect));
                BlendJsonAddDouble(settings, na, "pdef_cfrict", obj->pd->pdef_cfrict);
                BlendJsonAddDouble(settings, na, "pdef_damp", obj->pd->pdef_damp);
                BlendJsonAddDouble(settings, na, "pdef_frict", obj->pd->pdef_frict);
            }
        }
        if (dat.type == ModifierData::eModifierType_Curve &&
                cur->dna_type != nullptr &&
                BlendElemConvertedHullIs(*(cur), "CurveModifierData")) {
            const auto *cm = static_cast<const CurveModifierData *>(cur);
            BlendJsonAddString(settings, na, "source", "CurveModifierData");
            BlendJsonAddInt(settings, na, "defaxis", cm->defaxis);
            BlendJsonAddInt(settings, na, "flag", cm->flag);
            if (cm->name[0] != '\0') {
                BlendJsonAddString(settings, na, "vgroup", cm->name);
            }
            if (cm->object != nullptr && cm->object->id.name[0] != '\0') {
                BlendJsonAddStringN(settings, na, "curveObject", cm->object->id.name + 2, MaxNameLen - 2);
            }
        }

        if (dat.type == ModifierData::eModifierType_Ocean &&
                cur->dna_type != nullptr &&
                BlendElemConvertedHullIs(*(cur), "OceanModifierData")) {
            const auto *ocean = static_cast<const OceanModifierData *>(cur);
            BlendJsonAddString(settings, na, "source", "OceanModifierData");
            if (ocean->hasResolution) {
                BlendJsonAddInt(settings, na, "resolution", ocean->resolution);
            }
            if (ocean->hasViewportResolution) {
                BlendJsonAddInt(settings, na, "viewport_resolution", ocean->viewport_resolution);
            }
            if (ocean->hasSpatialSize) {
                BlendJsonAddInt(settings, na, "spatial_size", ocean->spatial_size);
            }
            if (ocean->hasDepth) {
                BlendJsonAddDouble(settings, na, "depth", ocean->depth);
            }
            if (ocean->hasWaveScale) {
                BlendJsonAddDouble(settings, na, "wave_scale", ocean->wave_scale);
            }
            if (ocean->hasTime) {
                BlendJsonAddDouble(settings, na, "time", ocean->time);
            }
            if (ocean->hasChopAmount) {
                BlendJsonAddDouble(settings, na, "chop_amount", ocean->chop_amount);
            }
            if (ocean->hasWindVelocity) {
                BlendJsonAddDouble(settings, na, "wind_velocity", ocean->wind_velocity);
            }
            if (ocean->hasDamp) {
                BlendJsonAddDouble(settings, na, "damp", ocean->damp);
            }
            if (ocean->hasSmallestWave) {
                BlendJsonAddDouble(settings, na, "smallest_wave", ocean->smallest_wave);
            }
            if (ocean->hasSize) {
                BlendJsonAddDouble(settings, na, "size", ocean->size);
            }
            if (ocean->hasFoamCoverage) {
                BlendJsonAddDouble(settings, na, "foam_coverage", ocean->foam_coverage);
            }
            if (ocean->hasSeed) {
                BlendJsonAddInt(settings, na, "seed", ocean->seed);
            }
            if (ocean->hasGeometryMode) {
                const char *geom = "generate";
                if (ocean->geometry_mode == OceanModifierData::Geom_Displace) {
                    geom = "displace";
                } else if (ocean->geometry_mode == OceanModifierData::Geom_SimOnly) {
                    geom = "sim_only";
                }
                BlendJsonAddString(settings, na, "geometry_mode", geom);
                BlendJsonAddInt(settings, na, "geometry_modeCode", ocean->geometry_mode);
            }
            if (ocean->hasFlag) {
                BlendJsonAddInt(settings, na, "flag", static_cast<int>(ocean->flag));
                BlendJsonAddBool(settings, na, "use_foam",
                        (ocean->flag & OceanModifierData::Flag_GenerateFoam) != 0);
            }
            if (ocean->hasCached) {
                BlendJsonAddBool(settings, na, "cached", ocean->cached != 0);
            }
            // Host animates Ocean.time from scene frame when DNA time is present.
            if (ocean->hasTime) {
                BlendJsonAddBool(settings, na, "timeDrivenByFrame", true);
            }
            if (ocean->hasCachepath && ocean->cachepath[0] != '\0') {
                BlendJsonAddString(settings, na, "cachepath", ocean->cachepath);
            }
            const auto &op = ocean->present;
            const auto addF = [&](const char *k, float v) { if (op.count(k) != 0) BlendJsonAddDouble(settings, na, k, v); };
            const auto addI = [&](const char *k, int v) { if (op.count(k) != 0) BlendJsonAddInt(settings, na, k, v); };
            addF("wave_alignment", ocean->wave_alignment);
            addF("wave_direction", ocean->wave_direction);
            addF("fetch_jonswap", ocean->fetch_jonswap);
            addF("sharpen_peak_jonswap", ocean->sharpen_peak_jonswap);
            addF("foam_fade", ocean->foam_fade);
            addI("spectrum", ocean->spectrum);
            addI("bakestart", ocean->bakestart);
            addI("bakeend", ocean->bakeend);
            addI("repeat_x", ocean->repeat_x);
            addI("repeat_y", ocean->repeat_y);
            if (op.count("foamlayername") != 0) {
                BlendJsonAddString(settings, na, "foamlayername", ocean->foamlayername);
            }
            if (op.count("spraylayername") != 0) {
                BlendJsonAddString(settings, na, "spraylayername", ocean->spraylayername);
            }
        }
        if (dat.type == ModifierData::eModifierType_DynamicPaint &&
                cur->dna_type != nullptr &&
                BlendElemConvertedHullIs(*(cur), "DynamicPaintModifierData")) {
            const auto *dp = static_cast<const DynamicPaintModifierData *>(cur);
            BlendJsonAddString(settings, na, "source", "DynamicPaintModifierData");
            BlendJsonAddBool(settings, na, "hasCanvas", dp->hasCanvas);
            BlendJsonAddBool(settings, na, "hasBrush", dp->hasBrush);
            if (dp->hasType) {
                BlendJsonAddInt(settings, na, "type", dp->type);
                const char *ui = "unknown";
                if (dp->type & DynamicPaintModifierData::Type_Brush) {
                    ui = "brush";
                } else if (dp->type & DynamicPaintModifierData::Type_Canvas) {
                    ui = "canvas";
                }
                BlendJsonAddString(settings, na, "ui_type", ui);
            }
            if (dp->canvas) {
                rapidjson::Value canvas(rapidjson::kObjectType);
                BlendEmitDynamicPaintCanvasSettings(canvas, na, *dp->canvas);
                if (!canvas.ObjectEmpty()) {
                    BlendJsonAddMember(settings, na, "canvas", std::move(canvas));
                }
            }
            if (dp->brush) {
                rapidjson::Value brush(rapidjson::kObjectType);
                BlendEmitDynamicPaintBrushSettings(brush, na, *dp->brush);
                if (!brush.ObjectEmpty()) {
                    BlendJsonAddMember(settings, na, "brush", std::move(brush));
                }
            }
        }
        if (dat.type == ModifierData::eModifierType_Solidify &&
                cur->dna_type != nullptr &&
                BlendElemConvertedHullIs(*(cur), "SolidifyModifierData")) {
            const auto *sol = static_cast<const SolidifyModifierData *>(cur);
            BlendJsonAddString(settings, na, "source", "SolidifyModifierData");
            if (sol->hasOffset) {
                BlendJsonAddDouble(settings, na, "thickness", sol->offset);
                BlendJsonAddDouble(settings, na, "offset", sol->offset);
            }
            const auto &sp = sol->present;
            const auto addF = [&](const char *k, float v) { if (sp.count(k) != 0) BlendJsonAddDouble(settings, na, k, v); };
            const auto addI = [&](const char *k, int v) { if (sp.count(k) != 0) BlendJsonAddInt(settings, na, k, v); };
            const auto addS = [&](const char *k, const char *v) { if (sp.count(k) != 0) BlendJsonAddString(settings, na, k, v); };
            addS("defgrp_name", sol->defgrp_name);
            addS("shell_defgrp_name", sol->shell_defgrp_name);
            addS("rim_defgrp_name", sol->rim_defgrp_name);
            addF("offset_fac", sol->offset_fac);
            addF("offset_fac_vg", sol->offset_fac_vg);
            addF("offset_clamp", sol->offset_clamp);
            addF("crease_inner", sol->crease_inner);
            addF("crease_outer", sol->crease_outer);
            addF("crease_rim", sol->crease_rim);
            addF("merge_tolerance", sol->merge_tolerance);
            addF("bevel_convex", sol->bevel_convex);
            addI("mode", sol->mode);
            addI("nonmanifold_offset_mode", sol->nonmanifold_offset_mode);
            addI("nonmanifold_boundary_mode", sol->nonmanifold_boundary_mode);
            addI("flag", sol->flag);
            addI("mat_ofs", sol->mat_ofs);
            addI("mat_ofs_rim", sol->mat_ofs_rim);
        }
        // 0al: Mesh Cache (MDD/PC2) / Mesh Sequence Cache (Alembic/USD) - paths only.
        if (dat.type == ModifierData::eModifierType_MeshCache &&
                cur->dna_type != nullptr &&
                BlendElemConvertedHullIs(*(cur), "MeshCacheModifierData")) {
            const auto *mc = static_cast<const MeshCacheModifierData *>(cur);
            BlendJsonAddString(settings, na, "source", "MeshCacheModifierData");
            const char *kind = "mesh_cache";
            if (mc->type == MeshCacheModifierData::Type_MDD) {
                kind = "mdd";
            } else if (mc->type == MeshCacheModifierData::Type_PC2) {
                kind = "pc2";
            }
            BlendJsonAddString(settings, na, "cacheKind", kind);
            if (mc->filepath[0] != '\0') {
                BlendJsonAddString(settings, na, "cachePath", mc->filepath);
                if (mc->filepath[0] == '/' && mc->filepath[1] == '/') {
                    BlendJsonAddBool(settings, na, "cachePathBlendRelative", true);
                }
            } else {
                conv.skippedCategories.push_back(
                        std::string("BLEND_mesh_cache_no_path:") + (objName ? objName : "?") + "/" +
                        dat.name);
            }
            BlendJsonAddInt(settings, na, "time_mode", static_cast<int>(mc->time_mode));
            BlendJsonAddInt(settings, na, "play_mode", static_cast<int>(mc->play_mode));
            BlendJsonAddDouble(settings, na, "factor", mc->factor);
            BlendJsonAddDouble(settings, na, "frame_start", mc->frame_start);
            BlendJsonAddDouble(settings, na, "frame_scale", mc->frame_scale);
            BlendJsonAddDouble(settings, na, "eval_frame", mc->eval_frame);
            BlendJsonAddDouble(settings, na, "eval_time", mc->eval_time);
            BlendJsonAddDouble(settings, na, "eval_factor", mc->eval_factor);
        }
        if (dat.type == ModifierData::eModifierType_MeshSequenceCache &&
                cur->dna_type != nullptr &&
                BlendElemConvertedHullIs(*(cur), "MeshSeqCacheModifierData")) {
            const auto *ms = static_cast<const MeshSeqCacheModifierData *>(cur);
            BlendJsonAddString(settings, na, "source", "MeshSeqCacheModifierData");
            // cacheKind: DNA CacheFile.type when set; else Presence from authored filepath suffix.
            auto kindFromPath = [](const char *path) -> const char * {
                if (path == nullptr || path[0] == '\0') {
                    return nullptr;
                }
                const char *dot = BlendCStrRchr(path, '.', 1024);
                if (dot == nullptr) {
                    return nullptr;
                }
                if (BlendCStrEq(dot, ".abc")) {
                    return "alembic";
                }
                if (BlendCStrEq(dot, ".usd") || BlendCStrEq(dot, ".usda") ||
                        BlendCStrEq(dot, ".usdc") || BlendCStrEq(dot, ".usdz")) {
                    return "usd";
                }
                return nullptr;
            };
            const char *kind = "mesh_sequence_cache";
            if (ms->cache_file) {
                if (ms->cache_file->type == CacheFile::Type_Alembic) {
                    kind = "alembic";
                } else if (ms->cache_file->type == CacheFile::Type_USD) {
                    kind = "usd";
                } else if (const char *fromPath = kindFromPath(ms->cache_file->filepath)) {
                    kind = fromPath;
                }
                BlendJsonAddString(settings, na, "cacheKind", kind);
                BlendJsonAddInt(settings, na, "cacheFileType", static_cast<int>(ms->cache_file->type));
                if (ms->cache_file->filepath[0] != '\0') {
                    BlendJsonAddString(settings, na, "cachePath", ms->cache_file->filepath);
                    if (ms->cache_file->filepath[0] == '/' && ms->cache_file->filepath[1] == '/') {
                        BlendJsonAddBool(settings, na, "cachePathBlendRelative", true);
                    }
                } else {
                    conv.skippedCategories.push_back(
                            std::string("BLEND_mesh_cache_no_path:") + (objName ? objName : "?") +
                            "/" + dat.name);
                }
                if (ms->cache_file->id.name[0] != '\0') {
                    BlendJsonAddStringN(settings, na, "cacheFile", ms->cache_file->id.name + 2, MaxNameLen - 2);
                }
                BlendJsonAddDouble(settings, na, "cacheFileFrame", ms->cache_file->frame);
                BlendJsonAddDouble(settings, na, "cacheFileFrameOffset", ms->cache_file->frame_offset);
                if (ms->cache_file->override_frame) {
                    BlendJsonAddBool(settings, na, "cacheFileOverrideFrame", true);
                }
            } else {
                BlendJsonAddString(settings, na, "cacheKind", kind);
                conv.skippedCategories.push_back(
                        std::string("BLEND_mesh_cache_no_cachefile:") + (objName ? objName : "?") +
                        "/" + dat.name);
            }
            if (ms->object_path[0] != '\0') {
                BlendJsonAddString(settings, na, "objectPath", ms->object_path);
            }
            BlendJsonAddInt(settings, na, "read_flag", static_cast<int>(ms->read_flag));
            BlendJsonAddDouble(settings, na, "velocity_scale", ms->velocity_scale);
            // 0ak: DNA rest avg normal (mesh-local). Assimp does not evaluate Alembic;
            // Host uses ABC sample - this Presence documents DNA rest orientation.
            if (obj->type == Object::Type_MESH && obj->data) {
                const Mesh *emesh = static_cast<const Mesh *>(obj->data.get());
                float avgN[3];
                if (emesh != nullptr && BlendMeshRestAvgNormal(*emesh, avgN)) {
                    BlendJsonAddFloat3(settings, na, "restAvgNormal", avgN[0], avgN[1], avgN[2]);
                    BlendJsonAddString(settings, na, "restAvgNormalSpace", "meshLocal");
                }
            }
        }
        // 0ak also on MeshCache (MDD/PC2) when DNA rest resolves.
        if (dat.type == ModifierData::eModifierType_MeshCache &&
                cur->dna_type != nullptr &&
                BlendElemConvertedHullIs(*(cur), "MeshCacheModifierData") &&
                obj->type == Object::Type_MESH && obj->data) {
            const Mesh *emesh = static_cast<const Mesh *>(obj->data.get());
            float avgN[3];
            if (emesh != nullptr && BlendMeshRestAvgNormal(*emesh, avgN)) {
                BlendJsonAddFloat3(settings, na, "restAvgNormal", avgN[0], avgN[1], avgN[2]);
                BlendJsonAddString(settings, na, "restAvgNormalSpace", "meshLocal");
            }
        }
        BlendJsonAddMember(nodeJson, na, "settings", std::move(settings));
        BlendPushPhysicsInv(*bag, objName, std::move(nodeJson));
    }

    // C5: non-TRS Action FCurves (modifier props etc.) -> animPointerChannels.
    auto collectAct = [&](const std::shared_ptr<bAction> &act) {
        if (!act) {
            return;
        }
        const char *actName = (act->id.name[0] != '\0') ? (act->id.name + 2) : "";
        BlendPtrVisit blendVisit39;
        for (std::shared_ptr<ElemBase> cur = act->curves.first; cur && blendVisit39.enter(cur.get());) {
            const FCurve *fc = BlendCastFCurve(cur.get());
            if (fc == nullptr) {
                break;
            }
            cur = fc->next;
            if (fc->rna_path.empty() || fc->bezt.empty()) {
                continue;
            }
            if (fc->rna_path == "location" || fc->rna_path == "rotation_euler" ||
                    fc->rna_path == "rotation_quaternion" || fc->rna_path == "scale" ||
                    fc->rna_path == "delta_location" || fc->rna_path == "delta_scale") {
                continue;
            }
            ConversionData::AnimPointerChannel ch;
            ch.actionName = actName ? actName : "";
            ch.nodeName = objName ? objName : "";
            ch.object = obj;
            ch.action = act.get();
            ch.rnaPath = fc->rna_path;
            ch.arrayIndex = fc->array_index;
            ch.times.reserve(fc->bezt.size());
            ch.values.reserve(fc->bezt.size());
            for (const BezTriple &bz : fc->bezt) {
                ch.times.push_back(bz.vec[1][0]);
                ch.values.push_back(bz.vec[1][1]);
            }
            conv.animPointerChannels.push_back(std::move(ch));
        }
    };
    if (obj->adt) {
        collectAct(obj->adt->action);
        BlendPtrVisit blendVisit40;
        for (std::shared_ptr<ElemBase> tcur = obj->adt->nla_tracks.first; tcur && blendVisit40.enter(tcur.get());) {
            const NlaTrack *track = nullptr;
            if (tcur->dna_type == nullptr || BlendElemConvertedHullIs(*(tcur), "NlaTrack")) {
                track = static_cast<const NlaTrack *>(tcur.get());
            }
            if (track == nullptr) {
                break;
            }
            BlendPtrVisit blendVisit41;
            for (std::shared_ptr<ElemBase> scur = track->strips.first; scur && blendVisit41.enter(scur.get());) {
                const NlaStrip *strip = nullptr;
                if (scur->dna_type == nullptr || BlendElemConvertedHullIs(*(scur), "NlaStrip")) {
                    strip = static_cast<const NlaStrip *>(scur.get());
                }
                if (strip == nullptr) {
                    break;
                }
                collectAct(strip->act);
                scur = strip->next;
            }
            tcur = track->next;
        }
    }
    // C5 Drivers: AnimData.drivers -> ConversionData.driverChannels (Animation sidecar).
    BlendCollectObjectDrivers(obj, conv);
}
} // namespace

// zlib is needed for compressed blend files
#ifndef ASSIMP_BUILD_NO_COMPRESSED_BLEND
#include "Common/Compression.h"
#include <zlib.h>
#endif

namespace Assimp {

template <>
const char *LogFunctions<BlenderImporter>::Prefix() {
    return "BLEND: ";
}

} // namespace Assimp

using namespace Assimp;
using namespace Assimp::Blender;
using namespace Assimp::Formatter;

static constexpr aiImporterDesc blenderDesc = {
    "Blender 3D Importer (http://www.blender3d.org)",
    "",
    "",
    "No animation support yet",
    aiImporterFlags_SupportBinaryFlavour,
    0,
    0,
    2,
    50,
    "blend"
};

// ------------------------------------------------------------------------------------------------
// Constructor to be privately used by Importer
BlenderImporter::BlenderImporter() :
        modifier_cache(new BlenderModifierShowcase()) {
    // empty
}

// ------------------------------------------------------------------------------------------------
// Destructor, private as well
BlenderImporter::~BlenderImporter() {
    delete modifier_cache;
}

static constexpr char Token[] = "BLENDER";

// ------------------------------------------------------------------------------------------------
// Returns whether the class can handle the format of the given file.
bool BlenderImporter::CanRead(const std::string &pFile, IOSystem *pIOHandler, bool /*checkSig*/) const {
    return ParseMagicToken(pFile, pIOHandler).error.empty();
}

// ------------------------------------------------------------------------------------------------
// Loader registry entry
const aiImporterDesc *BlenderImporter::GetInfo() const {
    return &blenderDesc;
}

// ------------------------------------------------------------------------------------------------
// Setup configuration properties for the loader
void BlenderImporter::SetupProperties(const Importer * /*pImp*/) {
    // nothing to be done for the moment
}

// ------------------------------------------------------------------------------------------------
// Imports the given file into the given scene structure.
void BlenderImporter::InternReadFile(const std::string &pFile,
        aiScene *pScene, IOSystem *pIOHandler) {
    FileDatabase file;
    char blenderVersionStr[16] = { 0 };
    OpenBlendDatabase(pFile, pIOHandler, file, blenderVersionStr, sizeof(blenderVersionStr));

    Scene scene;
    struct BlendCycleGuard {
        FileDatabase &db;
        explicit BlendCycleGuard(FileDatabase &d) :
                db(d) {}
        ~BlendCycleGuard() {
            BlendBreakCachedListCycles(db);
        }
    } cycle_guard(file);

    ExtractScene(scene, file);

    // Relative // paths (textures + linked .blend): resolve against the host blend dir,
    // same pattern as ObjFileImporter MTL PushDirectory.
    bool pushed = false;
    {
        const size_t slash = pFile.find_last_of("/\\");
        if (slash != std::string::npos && pIOHandler != nullptr) {
            pushed = pIOHandler->PushDirectory(pFile.substr(0, slash));
        }
    }
    ConvertBlendFile(pScene, scene, file, blenderVersionStr, pFile, pIOHandler);
    if (pushed) {
        pIOHandler->PopDirectory();
    }
}

void BlenderImporter::OpenBlendDatabase(const std::string &pFile, IOSystem *pIOHandler,
        FileDatabase &file, char *blenderVersionStr, size_t versionCap) {
    if (blenderVersionStr == nullptr || versionCap == 0) {
        ThrowException("BLEND: version buffer missing");
    }
    blenderVersionStr[0] = '\0';
    StreamOrError streamOrError = ParseMagicToken(pFile, pIOHandler);
    if (!streamOrError.error.empty()) {
        ThrowException(streamOrError.error);
    }
    std::shared_ptr<IOStream> stream = std::move(streamOrError.stream);

    // After "BLENDER" magic: format v0 is 5 more bytes (12 total), v1 is 10 more (17 total).
    // Spec: Blender BLO_core_blend_header.hh (BLEND_FILE_FORMAT_VERSION_0 / _1).
    char hdr[16] = { 0 };
    if (stream->Read(hdr, 1, 5) != 5) {
        ThrowException("BLEND: truncated file header");
    }

    if (hdr[0] == '_' || hdr[0] == '-') {
        // Format v0: ptr, endian, 3-digit BLENDER_FILE_VERSION
        file.file_format_version = 0;
        file.i64bit = (hdr[0] == '-');
        if (hdr[1] != 'v' && hdr[1] != 'V') {
            ThrowException("BLEND: invalid endian marker in v0 header");
        }
        file.little = (hdr[1] == 'v');
        if (!std::isdigit(static_cast<unsigned char>(hdr[2])) ||
                !std::isdigit(static_cast<unsigned char>(hdr[3])) ||
                !std::isdigit(static_cast<unsigned char>(hdr[4]))) {
            ThrowException("BLEND: invalid version digits in v0 header");
        }
        file.blender_file_version = (hdr[2] - '0') * 100 + (hdr[3] - '0') * 10 + (hdr[4] - '0');
        if (versionCap >= 5) {
            blenderVersionStr[0] = hdr[2];
            blenderVersionStr[1] = '.';
            blenderVersionStr[2] = hdr[3];
            blenderVersionStr[3] = hdr[4];
            blenderVersionStr[4] = '\0';
        }
    } else if (std::isdigit(static_cast<unsigned char>(hdr[0])) &&
               std::isdigit(static_cast<unsigned char>(hdr[1]))) {
        // Format v1: ASCII header size ("17"), then 5 more bytes already partially read...
        // Bytes read so far after magic: [0]=size tens, [1]=size ones, need rest of 17-byte header.
        const int header_size = (hdr[0] - '0') * 10 + (hdr[1] - '0');
        if (header_size != 17) {
            ThrowException("BLEND: unsupported header size ", header_size,
                    " (expected 12 for v0 or 17 for v1)");
        }
        // Already have 5 bytes after magic (positions 7..11 of full header). Need bytes 12..16.
        char hdr_rest[8] = { 0 };
        if (stream->Read(hdr_rest, 1, 5) != 5) {
            ThrowException("BLEND: truncated format-v1 file header");
        }
        // Full after-magic: hdr[0..4] + hdr_rest[0..4] == bytes 7..16
        // 7-8 size, 9 '-', 10-11 format ver, 12 'v', 13-16 file version
        if (hdr[2] != '-') {
            ThrowException("BLEND: format-v1 header missing '-' separator");
        }
        if (!std::isdigit(static_cast<unsigned char>(hdr[3])) ||
                !std::isdigit(static_cast<unsigned char>(hdr[4]))) {
            ThrowException("BLEND: invalid format-version digits in v1 header");
        }
        file.file_format_version = (hdr[3] - '0') * 10 + (hdr[4] - '0');
        if (file.file_format_version != 1) {
            char dump[24];
            std::snprintf(dump, sizeof(dump), "BLENDER%c%c%c%c%c%c%c%c%c%c",
                    hdr[0], hdr[1], hdr[2], hdr[3], hdr[4],
                    hdr_rest[0], hdr_rest[1], hdr_rest[2], hdr_rest[3], hdr_rest[4]);
            ThrowException("BLEND: unsupported file format version ", file.file_format_version,
                    " (header ", dump, ")");
        }
        if (hdr_rest[0] != 'v') {
            ThrowException("BLEND: format-v1 requires little-endian marker 'v'");
        }
        file.little = true;
        file.i64bit = true; // LargeBHead8 always 8-byte pointers
        if (!std::isdigit(static_cast<unsigned char>(hdr_rest[1])) ||
                !std::isdigit(static_cast<unsigned char>(hdr_rest[2])) ||
                !std::isdigit(static_cast<unsigned char>(hdr_rest[3])) ||
                !std::isdigit(static_cast<unsigned char>(hdr_rest[4]))) {
            ThrowException("BLEND: invalid BLENDER_FILE_VERSION digits in v1 header");
        }
        file.blender_file_version =
                (hdr_rest[1] - '0') * 1000 + (hdr_rest[2] - '0') * 100 +
                (hdr_rest[3] - '0') * 10 + (hdr_rest[4] - '0');
        // "0500" -> "5.00" for generator string
        std::snprintf(blenderVersionStr, versionCap, "%d.%02d",
                file.blender_file_version / 100, file.blender_file_version % 100);
    } else {
        char dump[8];
        std::snprintf(dump, sizeof(dump), "%c%c%c%c%c", hdr[0], hdr[1], hdr[2], hdr[3], hdr[4]);
        ThrowException("BLEND: unrecognized header after BLENDER magic: ", dump);
    }

    LogInfo("Blender version is ", blenderVersionStr,
            " (format: ", file.file_format_version,
            ", file_version: ", file.blender_file_version,
            ", 64bit: ", file.i64bit ? "true" : "false",
            ", little endian: ", file.little ? "true" : "false", ")");

    ParseBlendFile(file, std::move(stream));
}

// ------------------------------------------------------------------------------------------------
void BlenderImporter::ParseBlendFile(FileDatabase &out, std::shared_ptr<IOStream> stream) {
    out.reader = std::make_shared<StreamReaderAny>(stream, out.little);

    DNAParser dna_reader(out);
    const DNA *dna = nullptr;

    out.entries.reserve(128);
    { // even small BLEND files tend to consist of many file blocks
        const bool largeBHead = (out.file_format_version >= 1);
        SectionParser parser(*out.reader, out.i64bit, largeBHead);

        // first parse the file in search for the DNA and insert all other sections into the database
        while ((parser.Next(), 1)) {
            const FileBlockHead &head = parser.GetCurrent();

            if (head.id == "ENDB") {
                break; // only valid end of the file
            } else if (head.id == "DNA1") {
                dna_reader.Parse();
                dna = &dna_reader.GetDNA();
                continue;
            }

            out.entries.push_back(head);
        }
    }
    if (!dna) {
        ThrowException("SDNA not found");
    }

    // Tag DATA blocks with their owning ID (file order), matching Blender's
    // read_data_into_datamap: DATA following an ID belongs to that ID until the
    // next non-DATA block. Required because `old` addresses can collide across IDs.
    {
        Pointer owner;
        owner.val = 0;
        for (FileBlockHead &e : out.entries) {
            if (e.id != "DATA") {
                owner = e.address;
                e.owner_id.val = 0;
            } else {
                e.owner_id = owner;
            }
        }
    }

    std::sort(out.entries.begin(), out.entries.end());
}

// ------------------------------------------------------------------------------------------------
void BlenderImporter::ExtractScene(Scene &out, const FileDatabase &file) {
    const FileBlockHead *block = nullptr;
    std::map<std::string, size_t>::const_iterator it = file.dna.indices.find("Scene");
    if (it == file.dna.indices.end()) {
        ThrowException("There is no `Scene` structure record");
    }

    const Structure &ss = file.dna.structures[(*it).second];

    // Prefer FileGlobal.curscene (GLOB) when DNA resolves — matches Blender active scene.
    // Fallback: Scene DNA block with lowest file offset (creation / file order).
    // file.entries is sorted by runtime `old` pointer, which can put a later scene
    // (e.g. classroom volumeLight) before the authored active scene.
    {
        const auto fgIt = file.dna.indices.find("FileGlobal");
        if (fgIt != file.dna.indices.end()) {
            const Structure &fgStruc = file.dna.structures[fgIt->second];
            for (const FileBlockHead &bl : file.entries) {
                if (bl.dna_index != fgIt->second && bl.id != "GLOB") {
                    continue;
                }
                if (bl.dna_index != fgIt->second) {
                    continue;
                }
                FileGlobal fg;
                file.reader->SetCurrentPos(bl.start);
                file.active_id_scope = bl.address;
                fgStruc.Convert(fg, file);
                file.active_id_scope.val = 0;
                if (fg.hasSubversion) {
                    file.blender_file_subversion = static_cast<int>(fg.subversion);
                    file.has_blender_file_subversion = true;
                }
                if (fg.hasCurscene && fg.curscene) {
                    out = *fg.curscene;
#ifndef ASSIMP_BUILD_BLENDER_NO_STATS
                    ASSIMP_LOG_INFO(
                            "(Stats) Fields read: ", file.stats().fields_read,
                            ", pointers resolved: ", file.stats().pointers_resolved,
                            ", cache hits: ", file.stats().cache_hits,
                            ", cached objects: ", file.stats().cached_objects);
#endif
                    LogInfo("active scene from FileGlobal.curscene '",
                            out.id.name[0] ? (out.id.name + 2) : "", "'");
                    return;
                }
                break;
            }
        }
    }

    size_t bestStart = static_cast<size_t>(-1);
    for (const FileBlockHead &bl : file.entries) {
        if (bl.dna_index != (*it).second) {
            continue;
        }
        if (bl.start < bestStart) {
            bestStart = bl.start;
            block = &bl;
        }
    }

    if (!block) {
        ThrowException("There is not a single `Scene` record to load");
    }

    file.reader->SetCurrentPos(block->start);
    // Scene Convert is not entered via ResolvePointer - set ID datamap scope.
    file.active_id_scope = block->address;
    ss.Convert(out, file);
    file.active_id_scope.val = 0;
    LogInfo("active scene from file-order fallback '",
            out.id.name[0] ? (out.id.name + 2) : "", "'");

#ifndef ASSIMP_BUILD_BLENDER_NO_STATS
    ASSIMP_LOG_INFO(
            "(Stats) Fields read: ", file.stats().fields_read,
            ", pointers resolved: ", file.stats().pointers_resolved,
            ", cache hits: ", file.stats().cache_hits,
            ", cached objects: ", file.stats().cached_objects);
#endif
}

// ------------------------------------------------------------------------------------------------
/** Gather Object* from a Collection and nested children (Blender 2.8+ view layer). */
static void BlendCollectCollectionObjects(const Collection *collection,
        std::vector<Object *> &out, BlendPtrVisit &collections) {
    if (collection == nullptr || !collections.enter(collection)) {
        return;
    }
    BlendPtrVisit objects;
    for (std::shared_ptr<CollectionObject> cur =
                    std::dynamic_pointer_cast<CollectionObject>(collection->gobject.first);
            cur && objects.enter(cur.get());
            cur = cur->next) {
        if (BlendCastObject(cur->ob) != nullptr) {
            out.push_back(cur->ob);
        }
    }
    BlendPtrVisit children;
    for (std::shared_ptr<CollectionChild> cur =
                    std::dynamic_pointer_cast<CollectionChild>(collection->children.first);
            cur && children.enter(cur.get());
            cur = cur->next) {
        if (cur->collection) {
            BlendCollectCollectionObjects(cur->collection, out, collections);
        }
    }
}

template <typename T>
static void BlendIndexDnaStructs(const FileDatabase &file, const char *structName,
        std::vector<std::shared_ptr<T>> &out) {
    const auto it = file.dna.indices.find(structName);
    if (it == file.dna.indices.end()) {
        return;
    }
    const Structure &ss = file.dna.structures[it->second];
    for (const FileBlockHead &bl : file.entries) {
        if (bl.dna_index != it->second) {
            continue;
        }
        auto obj = std::make_shared<T>();
        file.reader->SetCurrentPos(bl.start);
        file.active_id_scope = bl.address;
        ss.Convert(*obj, file);
        file.active_id_scope.val = 0;
        out.push_back(std::move(obj));
    }
}

/** DNA Library path string (same idea as Image filepath for textures). */
static const char *BlendLibraryDnaPath(const Library &lib) {
    // Blender relative paths are "//...". Prefer that over an absolute authoring path
    // when both exist (classroom stores both).
    if (lib.name[0] == '/' && lib.name[1] == '/') {
        return lib.name;
    }
    if (lib.filename[0] == '/' && lib.filename[1] == '/') {
        return lib.filename;
    }
    if (lib.filename[0] != '\0') {
        return lib.filename;
    }
    return lib.name;
}

/** Collect (collectionName -> object names) from a collection tree for C13 bind. */
static void BlendIndexCollections(
        const Collection *collection,
        std::vector<std::pair<std::string, std::vector<std::string>>> &out,
        BlendPtrVisit &collections) {
    if (collection == nullptr || !collections.enter(collection)) {
        return;
    }
    std::vector<std::string> names;
    BlendPtrVisit objects;
    for (std::shared_ptr<CollectionObject> cur =
                    std::dynamic_pointer_cast<CollectionObject>(collection->gobject.first);
            cur && objects.enter(cur.get());
            cur = cur->next) {
        if (BlendCastObject(cur->ob) != nullptr && cur->ob->id.name[0] != '\0') {
            names.emplace_back(BlendBoundedString(cur->ob->id.name + 2, MaxNameLen - 2));
        }
    }
    if (collection->id.name[0] != '\0') {
        out.emplace_back(collection->id.name + 2, std::move(names));
    }
    BlendPtrVisit children;
    for (std::shared_ptr<CollectionChild> cur =
                    std::dynamic_pointer_cast<CollectionChild>(collection->children.first);
            cur && children.enter(cur.get());
            cur = cur->next) {
        if (cur->collection) {
            BlendIndexCollections(cur->collection, out, collections);
        }
    }
}

// ------------------------------------------------------------------------------------------------
// Collection / ViewLayer DNA emit (every DNA field present in the file's SDNA; runtime pointers
// and _pad members are not emitted).

template <typename T, typename F>
static void BlendForEachList(const Assimp::Blender::ListBase &lb, const char *hull, F &&fn) {
    std::shared_ptr<Assimp::Blender::ElemBase> e = lb.first;
    // Base/LayerCollection chains are resolved iteratively by their converters, which do not bind the
    // hull name on the follow-up elements; only the head element is checked.
    const bool iterative = BlendCStrEq(hull, "Base") || BlendCStrEq(hull, "LayerCollection");
    bool head = true;
    BlendPtrVisit visit;
    while (e && visit.enter(e.get()) &&
            ((iterative && !head) || Assimp::Blender::BlendElemConvertedHullIs(*e, hull))) {
        head = false;
        T *x = static_cast<T *>(e.get());
        fn(*x);
        e = x->next;
    }
}

static void BlendEmitPresentInt(rapidjson::Value &o, rapidjson::Document::AllocatorType &a,
        const Assimp::Blender::BlendFieldSet &present, const char *key, int v) {
    if (present.count(key) != 0) {
        BlendJsonAddInt(o, a, key, v);
    }
}

static void BlendEmitPresentFloat(rapidjson::Value &o, rapidjson::Document::AllocatorType &a,
        const Assimp::Blender::BlendFieldSet &present, const char *key, float v) {
    if (present.count(key) != 0) {
        BlendJsonAddDouble(o, a, key, v);
    }
}

static void BlendEmitPresentName(rapidjson::Value &o, rapidjson::Document::AllocatorType &a,
        const Assimp::Blender::BlendFieldSet &present, const char *key, const std::string &v) {
    if (present.count(key) != 0 && !v.empty()) {
        BlendJsonAddString(o, a, key, v);
    }
}

static void BlendEmitCollectionDna(const Assimp::Blender::Collection &c, rapidjson::Value &o,
        rapidjson::Document::AllocatorType &a) {
    using namespace Assimp::Blender;
    if (c.hasFlag) {
        const int fl = static_cast<unsigned char>(c.flag);
        BlendJsonAddInt(o, a, "flag", fl);
        BlendJsonAddBool(o, a, "hide_select", (fl & (1 << 1)) != 0);
        BlendJsonAddBool(o, a, "is_master", (fl & (1 << 5)) != 0);
    }
    BlendJsonAddFloatArray(o, a, "instance_offset",
            std::vector<float>(c.instance_offset, c.instance_offset + 3));
    BlendEmitPresentName(o, a, c.present, "owner_id", c.owner_id);
    BlendEmitPresentInt(o, a, c.present, "layer", c.layer);
    BlendEmitPresentInt(o, a, c.present, "color_tag", c.color_tag);
    BlendEmitPresentInt(o, a, c.present, "lineart_usage", c.lineart_usage);
    BlendEmitPresentInt(o, a, c.present, "lineart_flags", c.lineart_flags);
    BlendEmitPresentInt(o, a, c.present, "lineart_intersection_mask", c.lineart_intersection_mask);
    BlendEmitPresentInt(o, a, c.present, "lineart_intersection_priority", c.lineart_intersection_priority);
    BlendEmitPresentInt(o, a, c.present, "active_exporter_index", c.active_exporter_index);

    // Per-link DNA (light linking / sort order); `ob`/`collection` are linked by name.
    rapidjson::Value objLinks(rapidjson::kArrayType);
    BlendForEachList<CollectionObject>(c.gobject, "CollectionObject", [&](CollectionObject &co) {
        if (co.ob == nullptr || co.ob->id.name[0] == '\0') {
            return;
        }
        rapidjson::Value l(rapidjson::kObjectType);
        BlendJsonAddStringN(l, a, "object", co.ob->id.name + 2, MaxNameLen - 2);
        if (co.present.count("light_linking") != 0) {
            BlendJsonAddInt(l, a, "light_linking_state", co.light_linking.link_state);
        }
        BlendEmitPresentInt(l, a, co.present, "sort_index", co.sort_index);
        BlendEmitPresentInt(l, a, co.present, "parented_sort_index", co.parented_sort_index);
        objLinks.PushBack(l, a);
    });
    if (!objLinks.Empty()) {
        o.AddMember("object_links", objLinks, a);
    }
    rapidjson::Value childLinks(rapidjson::kArrayType);
    BlendForEachList<CollectionChild>(c.children, "CollectionChild", [&](CollectionChild &cc) {
        if (!cc.collection || cc.collection->id.name[0] == '\0') {
            return;
        }
        rapidjson::Value l(rapidjson::kObjectType);
        BlendJsonAddStringN(l, a, "collection", cc.collection->id.name + 2, MaxNameLen - 2);
        if (cc.present.count("light_linking") != 0) {
            BlendJsonAddInt(l, a, "light_linking_state", cc.light_linking.link_state);
        }
        BlendEmitPresentInt(l, a, cc.present, "sort_index", cc.sort_index);
        childLinks.PushBack(l, a);
    });
    if (!childLinks.Empty()) {
        o.AddMember("child_links", childLinks, a);
    }

    rapidjson::Value exporters(rapidjson::kArrayType);
    BlendForEachList<CollectionExport>(c.exporters, "CollectionExport", [&](CollectionExport &ex) {
        rapidjson::Value e(rapidjson::kObjectType);
        if (ex.present.count("fh_idname") != 0) {
            BlendJsonAddString(e, a, "fh_idname", ex.fh_idname);
        }
        if (ex.present.count("name") != 0) {
            BlendJsonAddString(e, a, "name", ex.name);
        }
        BlendEmitPresentInt(e, a, ex.present, "flag", ex.flag);
        rapidjson::Value props;
        if (BlendIdPropGroupToObject(ex.export_properties.get(), props, a)) {
            e.AddMember("export_properties", props, a);
        }
        rapidjson::Value panels(rapidjson::kArrayType);
        BlendForEachList<LayoutPanelState>(ex.layout_panel_states, "LayoutPanelState",
                [&](LayoutPanelState &ps) {
                    rapidjson::Value p(rapidjson::kObjectType);
                    BlendJsonAddString(p, a, "idname", ps.idname);
                    BlendEmitPresentInt(p, a, ps.present, "flag", ps.flag);
                    panels.PushBack(p, a);
                });
        if (!panels.Empty()) {
            e.AddMember("layout_panel_states", panels, a);
        }
        exporters.PushBack(e, a);
    });
    if (!exporters.Empty()) {
        o.AddMember("exporters", exporters, a);
    }
    if (c.importer) {
        rapidjson::Value im(rapidjson::kObjectType);
        if (c.importer->present.count("fh_idname") != 0) {
            BlendJsonAddString(im, a, "fh_idname", c.importer->fh_idname);
        }
        BlendEmitPresentInt(im, a, c.importer->present, "flag", c.importer->flag);
        rapidjson::Value props;
        if (BlendIdPropGroupToObject(c.importer->import_properties.get(), props, a)) {
            im.AddMember("import_properties", props, a);
        }
        o.AddMember("importer", im, a);
    }
    rapidjson::Value idp;
    if (BlendIdPropGroupToObject(c.id.properties.get(), idp, a)) {
        o.AddMember("id_properties", idp, a);
    }
}

static void BlendEmitFreestyleConfig(const Assimp::Blender::FreestyleConfig &fc, rapidjson::Value &o,
        rapidjson::Document::AllocatorType &a) {
    using namespace Assimp::Blender;
    BlendEmitPresentInt(o, a, fc.present, "mode", fc.mode);
    BlendEmitPresentInt(o, a, fc.present, "raycasting_algorithm", fc.raycasting_algorithm);
    BlendEmitPresentInt(o, a, fc.present, "flags", fc.flags);
    BlendEmitPresentFloat(o, a, fc.present, "sphere_radius", fc.sphere_radius);
    BlendEmitPresentFloat(o, a, fc.present, "dkr_epsilon", fc.dkr_epsilon);
    BlendEmitPresentFloat(o, a, fc.present, "crease_angle", fc.crease_angle);
    rapidjson::Value mods(rapidjson::kArrayType);
    BlendForEachList<FreestyleModuleConfig>(fc.modules, "FreestyleModuleConfig",
            [&](FreestyleModuleConfig &m) {
                rapidjson::Value e(rapidjson::kObjectType);
                BlendEmitPresentName(e, a, m.present, "script", m.script);
                BlendEmitPresentInt(e, a, m.present, "is_displayed", m.is_displayed);
                mods.PushBack(e, a);
            });
    if (!mods.Empty()) {
        o.AddMember("modules", mods, a);
    }
    rapidjson::Value sets(rapidjson::kArrayType);
    BlendForEachList<FreestyleLineSet>(fc.linesets, "FreestyleLineSet", [&](FreestyleLineSet &ls) {
        rapidjson::Value e(rapidjson::kObjectType);
        if (ls.present.count("name") != 0) {
            BlendJsonAddString(e, a, "name", ls.name);
        }
        BlendEmitPresentInt(e, a, ls.present, "flags", ls.flags);
        BlendEmitPresentInt(e, a, ls.present, "selection", ls.selection);
        BlendEmitPresentInt(e, a, ls.present, "qi", ls.qi);
        BlendEmitPresentInt(e, a, ls.present, "qi_start", ls.qi_start);
        BlendEmitPresentInt(e, a, ls.present, "qi_end", ls.qi_end);
        BlendEmitPresentInt(e, a, ls.present, "edge_types", ls.edge_types);
        BlendEmitPresentInt(e, a, ls.present, "exclude_edge_types", ls.exclude_edge_types);
        BlendEmitPresentName(e, a, ls.present, "group", ls.group);
        BlendEmitPresentName(e, a, ls.present, "linestyle", ls.linestyle);
        sets.PushBack(e, a);
    });
    if (!sets.Empty()) {
        o.AddMember("linesets", sets, a);
    }
}

static void BlendEmitLayerCollections(const Assimp::Blender::ListBase &lb, rapidjson::Value &arr,
        rapidjson::Document::AllocatorType &a) {
    using namespace Assimp::Blender;
    BlendForEachList<LayerCollection>(lb, "LayerCollection", [&](LayerCollection &lc) {
        rapidjson::Value o(rapidjson::kObjectType);
        BlendEmitPresentName(o, a, lc.present, "collection", lc.collectionName);
        if (lc.present.count("flag") != 0) {
            BlendJsonAddInt(o, a, "flag", lc.flag);
            BlendJsonAddBool(o, a, "exclude", (lc.flag & (1 << 4)) != 0);
            BlendJsonAddBool(o, a, "holdout", (lc.flag & (1 << 5)) != 0);
            BlendJsonAddBool(o, a, "indirect_only", (lc.flag & (1 << 6)) != 0);
            BlendJsonAddBool(o, a, "hide_viewport", (lc.flag & (1 << 7)) != 0);
        }
        BlendEmitPresentInt(o, a, lc.present, "runtime_flag", lc.runtime_flag);
        BlendEmitPresentInt(o, a, lc.present, "local_collections_bits", lc.local_collections_bits);
        rapidjson::Value kids(rapidjson::kArrayType);
        BlendEmitLayerCollections(lc.layer_collections, kids, a);
        if (!kids.Empty()) {
            o.AddMember("children", kids, a);
        }
        arr.PushBack(o, a);
    });
}

/** Names of the SCE_PASS_* bits set in ViewLayer.passflag (2.8+ enum, DNA_scene_enums.h). */
static void BlendEmitPassNames(rapidjson::Value &o, rapidjson::Document::AllocatorType &a, int passflag) {
    static const struct {
        int bit;
        const char *name;
    } kPasses[] = {
        { 0, "combined" }, { 1, "z" }, { 5, "shadow" }, { 6, "ao" }, { 7, "position" },
        { 8, "normal" }, { 9, "vector" }, { 11, "object_index" }, { 12, "uv" }, { 14, "mist" },
        { 16, "emit" }, { 17, "environment" }, { 18, "material_index" }, { 19, "diffuse_direct" },
        { 20, "diffuse_indirect" }, { 21, "diffuse_color" }, { 22, "glossy_direct" },
        { 23, "glossy_indirect" }, { 24, "glossy_color" }, { 25, "transmission_direct" },
        { 26, "transmission_indirect" }, { 27, "transmission_color" }, { 28, "subsurface_direct" },
        { 29, "subsurface_indirect" }, { 30, "subsurface_color" }, { 31, "roughness" }
    };
    rapidjson::Value arr(rapidjson::kArrayType);
    for (const auto &p : kPasses) {
        if ((static_cast<unsigned int>(passflag) & (1u << p.bit)) != 0) {
            rapidjson::Value s(p.name, a);
            arr.PushBack(s, a);
        }
    }
    o.AddMember("pass_names", arr, a);
}

static void BlendLayBitsToIndices(rapidjson::Value &o, rapidjson::Document::AllocatorType &a,
        const char *key, int bits) {
    std::vector<int> idx;
    for (int i = 0; i < 20; ++i) {
        if ((static_cast<unsigned int>(bits) & (1u << i)) != 0) {
            idx.push_back(i);
        }
    }
    BlendJsonAddIntArray(o, a, key, idx);
}

/**
 * 0al16: Build object↔collection membership, scene collectionTree, and DNA-derived
 * `$node.blend.renderable` (versioning_280 layers→collections algebra for pre-2.8).
 */
static void BlendBuildCollectionPresence(const Scene &in, ConversionData &conv) {
    using namespace Assimp::Blender;
    constexpr int kHideViewport = 1 << 0;
    constexpr int kHideRender = 1 << 3;

    struct ColRec {
        std::string name;
        bool hideRender = false;
        bool hideViewport = false;
        bool hasHideRender = false;
        bool hasHideViewport = false;
        bool sceneLinked = false;
        bool fromLayer = false;
        int layerIndex = -1;
        std::shared_ptr<Collection> dna;
        std::vector<std::string> objects;
        std::vector<std::string> children;
        std::unordered_set<std::string> objectSet;
        std::unordered_set<std::string> childSet;
    };
    std::vector<ColRec> cols;
    std::unordered_map<std::string, size_t> byName;
    std::unordered_map<const Object *, ConversionData::ObjectCollectionInfo> info;

    auto ensureCol = [&](const std::string &name) -> size_t {
        auto it = byName.find(name);
        if (it != byName.end()) {
            return it->second;
        }
        const size_t idx = cols.size();
        byName[name] = idx;
        cols.push_back(ColRec{});
        cols.back().name = name;
        return idx;
    };
    auto addObjToCol = [&](size_t ci, Object *ob, bool sceneLinked) {
        if (ob == nullptr || ob->id.name[0] == '\0') {
            return;
        }
        const std::string oname = BlendBoundedString(ob->id.name + 2, MaxNameLen - 2);
        const std::string &cname = cols[ci].name;
        if (cols[ci].objectSet.insert(oname).second) {
            cols[ci].objects.push_back(oname);
        }
        auto &oi = info[ob];
        oi.hasCollections = true;
        if (oi.collectionSet.insert(cname).second) {
            oi.collections.push_back(cname);
        }
        if (sceneLinked) {
            if (oi.sceneCollectionSet.insert(cname).second) {
                oi.sceneCollections.push_back(cname);
            }
        }
    };

    BlendPtrVisit walkedCols;
    std::function<void(const std::shared_ptr<Collection> &, bool)> walkCol;
    walkCol = [&](const std::shared_ptr<Collection> &collection, bool sceneLinked) {
        if (!collection || collection->id.name[0] == '\0' || !walkedCols.enter(collection.get())) {
            return;
        }
        const size_t ci = ensureCol(collection->id.name + 2);
        cols[ci].sceneLinked = cols[ci].sceneLinked || sceneLinked;
        cols[ci].dna = collection;
        if (collection->hasFlag) {
            cols[ci].hasHideRender = true;
            cols[ci].hasHideViewport = true;
            cols[ci].hideRender = (collection->flag & kHideRender) != 0;
            cols[ci].hideViewport = (collection->flag & kHideViewport) != 0;
        }
        BlendPtrVisit objects;
        for (std::shared_ptr<CollectionObject> cur =
                        std::dynamic_pointer_cast<CollectionObject>(collection->gobject.first);
                cur && objects.enter(cur.get());
                cur = cur->next) {
            if (BlendCastObject(cur->ob) != nullptr) {
                addObjToCol(ci, cur->ob, sceneLinked);
            }
        }
        BlendPtrVisit children;
        for (std::shared_ptr<CollectionChild> cur =
                        std::dynamic_pointer_cast<CollectionChild>(collection->children.first);
                cur && children.enter(cur.get());
                cur = cur->next) {
            if (!cur->collection || cur->collection->id.name[0] == '\0') {
                continue;
            }
            const std::string childName = BlendBoundedString(cur->collection->id.name + 2, MaxNameLen - 2);
            if (cols[ci].childSet.insert(childName).second) {
                cols[ci].children.push_back(childName);
            }
            walkCol(std::shared_ptr<Collection>(std::shared_ptr<void>(), const_cast<Collection *>(cur->collection)), sceneLinked);
        }
    };

    // 2.8+: Scene Collection tree (scene-linked).
    if (in.master_collection) {
        walkCol(in.master_collection, true);
    }
    // All DNA Collection blocks: orphans (e.g. instance_collection targets) stay sceneLinked=false.
    {
        std::vector<std::shared_ptr<Collection>> allCols;
        BlendIndexDnaStructs<Collection>(conv.db, "Collection", allCols);
        for (const auto &cptr : allCols) {
            if (!cptr || cptr->id.name[0] == '\0') {
                continue;
            }
            const bool alreadyScene = byName.count(cptr->id.name + 2) != 0 &&
                                      cols[byName[cptr->id.name + 2]].sceneLinked;
            if (alreadyScene) {
                continue; // fully walked from master
            }
            walkCol(cptr, false);
        }
    }

    // Pre-2.8: Scene.lay + Base.lay → Collection N (Blender versioning_280).
    // Object.lay is documented as a copy of Base.lay; membership uses Base.lay.
    // Skip when master_collection DNA already owns the scene tree (2.8+ files).
    std::unordered_map<const Object *, std::pair<bool, unsigned int>> sceneBaseLay;
    if (in.hasLay && !in.master_collection) {
        struct SceneBaseMember {
            Object *obj;
            bool hasLay;
            unsigned int lay;
        };
        std::vector<SceneBaseMember> sceneBases;
        BlendPtrVisit bases;
        for (std::shared_ptr<Base> cur = BlendCastBasePtr(in.base.first); cur && bases.enter(cur.get());
                cur = BlendCastBasePtr(cur->next)) {
            if (BlendCastObject(cur->object.get()) != nullptr) {
                Object *obj = cur->object.get();
                SceneBaseMember member;
                member.obj = obj;
                member.hasLay = false;
                member.lay = 0;
                if (cur->hasLay) {
                    member.hasLay = true;
                    member.lay = static_cast<unsigned int>(cur->lay);
                } else if (obj->hasLay) {
                    // Base.lay unread: Object.lay is the authored copy.
                    member.hasLay = true;
                    member.lay = static_cast<unsigned int>(obj->lay);
                }
                sceneBases.push_back(member);
                sceneBaseLay[obj] = std::make_pair(member.hasLay, member.lay);
            }
        }
        for (int layer = 0; layer < 20; ++layer) {
            std::vector<Object *> onLayer;
            for (const SceneBaseMember &member : sceneBases) {
                if (member.obj != nullptr && member.hasLay && (member.lay & (1u << layer))) {
                    onLayer.push_back(member.obj);
                }
            }
            if (onLayer.empty()) {
                continue;
            }
            char nameBuf[32];
            std::snprintf(nameBuf, sizeof(nameBuf), "Collection %d", layer + 1);
            const size_t ci = ensureCol(nameBuf);
            cols[ci].fromLayer = true;
            cols[ci].layerIndex = layer;
            cols[ci].sceneLinked = true;
            cols[ci].hasHideRender = true;
            cols[ci].hasHideViewport = true;
            // versioning_280: !(scene.lay & bit) -> HIDE_VIEWPORT|HIDE_RENDER
            const bool hidden = (in.lay & (1u << layer)) == 0;
            cols[ci].hideRender = hidden;
            cols[ci].hideViewport = hidden;
            for (Object *ob : onLayer) {
                addObjToCol(ci, ob, true);
            }
        }
        // Master synthetic tree children = layer collections that have objects.
        if (!in.master_collection) {
            const size_t mi = ensureCol("Scene Collection");
            cols[mi].sceneLinked = true;
            cols[mi].hasHideRender = true;
            cols[mi].hasHideViewport = true;
            cols[mi].hideRender = false;
            cols[mi].hideViewport = false;
            const size_t nCols = cols.size();
            for (size_t i = 0; i < nCols; ++i) {
                if (!cols[i].fromLayer) {
                    continue;
                }
                if (cols[mi].childSet.insert(cols[i].name).second) {
                    cols[mi].children.push_back(cols[i].name);
                }
            }
        }
    }

    // Legacy Groups (e.g. Particel instance_collection) — orphan, not scene draws.
    {
        std::vector<std::shared_ptr<Group>> groups;
        BlendIndexDnaStructs<Group>(conv.db, "Group", groups);
        for (const auto &g : groups) {
            if (!g || g->id.name[0] == '\0') {
                continue;
            }
            // Skip if a Collection of the same name already exists (2.8 rename).
            const std::string gname = BlendBoundedString(g->id.name + 2, MaxNameLen - 2);
            if (byName.count(gname) && !cols[byName[gname]].fromLayer) {
                continue;
            }
            const size_t ci = ensureCol(gname);
            cols[ci].sceneLinked = false;
            BlendPtrVisit groups;
            for (std::shared_ptr<GroupObject> cur = std::dynamic_pointer_cast<GroupObject>(g->gobject); cur && groups.enter(cur.get()); cur = cur->next) {
                if (BlendCastObject(cur->ob) != nullptr) {
                    addObjToCol(ci, cur->ob, false);
                }
            }
        }
    }

    // renderable: in ≥1 scene-linked collection without hide_render.
    for (auto &kv : info) {
        ConversionData::ObjectCollectionInfo &oi = kv.second;
        bool anyScene = false;
        bool anyVisible = false;
        for (const std::string &cn : oi.sceneCollections) {
            auto it = byName.find(cn);
            if (it == byName.end()) {
                continue;
            }
            const ColRec &c = cols[it->second];
            anyScene = true;
            if (!c.hasHideRender || !c.hideRender) {
                anyVisible = true;
                break;
            }
        }
        if (anyScene) {
            oi.hasRenderable = true;
            oi.renderable = anyVisible;
        } else if (kv.first && in.hasLay) {
            // Object on no scene collection: Base.lay ∩ Scene.lay, else Object.lay copy.
            bool hasLay = false;
            unsigned int lay = 0;
            const auto baseLay = sceneBaseLay.find(kv.first);
            if (baseLay != sceneBaseLay.end() && baseLay->second.first) {
                hasLay = true;
                lay = baseLay->second.second;
            } else if (kv.first->hasLay) {
                hasLay = true;
                lay = static_cast<unsigned int>(kv.first->lay);
            }
            if (hasLay) {
                oi.hasRenderable = true;
                oi.renderable = (lay & in.lay) != 0;
            }
        }
    }

    // Emit JSON fragments.
    rapidjson::Document colsDoc;
    colsDoc.SetArray();
    auto &a = colsDoc.GetAllocator();
    for (const ColRec &c : cols) {
        if (c.name == "Scene Collection" && c.objects.empty() && !c.children.empty()) {
            // Still emit master as tree root only via collectionTree; include in collections for flags.
        }
        rapidjson::Value o(rapidjson::kObjectType);
        BlendJsonAddString(o, a, "name", c.name);
        if (c.hasHideRender) {
            BlendJsonAddBool(o, a, "hide_render", c.hideRender);
        }
        if (c.hasHideViewport) {
            BlendJsonAddBool(o, a, "hide_viewport", c.hideViewport);
        }
        BlendJsonAddBool(o, a, "sceneLinked", c.sceneLinked);
        if (c.fromLayer && c.layerIndex >= 0) {
            BlendJsonAddInt(o, a, "layer", c.layerIndex);
        }
        if (c.dna) {
            BlendEmitCollectionDna(*c.dna, o, a);
        }
        if (!c.objects.empty()) {
            rapidjson::Value arr(rapidjson::kArrayType);
            for (const std::string &on : c.objects) {
                rapidjson::Value s(on.c_str(), a);
                arr.PushBack(s, a);
            }
            o.AddMember("objects", arr, a);
        }
        if (!c.children.empty()) {
            rapidjson::Value arr(rapidjson::kArrayType);
            for (const std::string &ch : c.children) {
                rapidjson::Value s(ch.c_str(), a);
                arr.PushBack(s, a);
            }
            o.AddMember("children", arr, a);
        }
        colsDoc.PushBack(o, a);
    }
    conv.blendSceneCollections = std::move(colsDoc);

    rapidjson::Document treeDoc;
    treeDoc.SetArray();
    auto &ta = treeDoc.GetAllocator();
    if (in.master_collection && in.master_collection->id.name[0] != '\0') {
        const std::string masterName = BlendBoundedString(in.master_collection->id.name + 2, MaxNameLen - 2);
        auto it = byName.find(masterName);
        if (it != byName.end()) {
            for (const std::string &ch : cols[it->second].children) {
                rapidjson::Value s(ch.c_str(), ta);
                treeDoc.PushBack(s, ta);
            }
        }
    } else {
        auto it = byName.find("Scene Collection");
        if (it != byName.end()) {
            for (const std::string &ch : cols[it->second].children) {
                rapidjson::Value s(ch.c_str(), ta);
                treeDoc.PushBack(s, ta);
            }
        }
    }
    conv.blendSceneCollectionTree = std::move(treeDoc);
    conv.objectCollectionInfo = std::move(info);
}

/**
 * BLEND_scene.viewLayers (2.8+ ViewLayer DNA) + renderLayersLegacy (pre-2.8 SceneRenderLayer),
 * and per-object ObjectCollectionInfo::renderLayers / renderable refinement.
 */
static void BlendBuildViewLayers(const Scene &in, ConversionData &conv) {
    using namespace Assimp::Blender;
    constexpr int kBaseEnabledViewport = 1 << 6;
    constexpr int kBaseEnabledRender = 1 << 7;
    constexpr int kBaseSelectable = 1 << 2;
    constexpr int kBaseFromDupli = 1 << 3;
    constexpr int kBaseFromSet = 1 << 5;
    constexpr int kBaseHoldout = 1 << 10;
    constexpr int kBaseIndirectOnly = 1 << 11;
    constexpr int kObHideRender = 1 << 2;

    rapidjson::Document vlDoc;
    vlDoc.SetArray();
    auto &a = vlDoc.GetAllocator();

    bool anyRenderLayer = false;
    bool flagsKnown = true;
    std::unordered_map<const Object *, std::vector<std::string>> renderedIn;

    BlendForEachList<ViewLayer>(in.view_layers, "ViewLayer", [&](ViewLayer &vl) {
        rapidjson::Value o(rapidjson::kObjectType);
        const bool hasName = vl.present.count("name") != 0;
        const std::string layerName = hasName ? vl.name : std::string();
        if (hasName) {
            BlendJsonAddString(o, a, "name", layerName);
        }
        const bool useRender = vl.present.count("flag") != 0 && (vl.flag & (1 << 0)) != 0;
        if (vl.present.count("flag") != 0) {
            BlendJsonAddInt(o, a, "flag", vl.flag);
            BlendJsonAddBool(o, a, "use_render", useRender);
            BlendJsonAddBool(o, a, "use_freestyle", (vl.flag & (1 << 2)) != 0);
        }
        BlendEmitPresentInt(o, a, vl.present, "layflag", vl.layflag);
        if (vl.present.count("layflag") != 0) {
            BlendJsonAddBool(o, a, "use_solid", (vl.layflag & (1 << 0)) != 0);
            BlendJsonAddBool(o, a, "use_sky", (vl.layflag & (1 << 4)) != 0);
            BlendJsonAddBool(o, a, "use_strand", (vl.layflag & (1 << 5)) != 0);
            BlendJsonAddBool(o, a, "use_freestyle_layflag", (vl.layflag & (1 << 6)) != 0);
            BlendJsonAddBool(o, a, "use_ao", (vl.layflag & (1 << 7)) != 0);
            BlendJsonAddBool(o, a, "use_volumes", (vl.layflag & (1 << 8)) != 0);
            BlendJsonAddBool(o, a, "use_motion_blur", (vl.layflag & (1 << 9)) != 0);
            BlendJsonAddBool(o, a, "use_grease_pencil", (vl.layflag & (1 << 10)) != 0);
        }
        BlendEmitPresentInt(o, a, vl.present, "passflag", vl.passflag);
        if (vl.present.count("passflag") != 0) {
            BlendEmitPassNames(o, a, vl.passflag);
        }
        BlendEmitPresentFloat(o, a, vl.present, "pass_alpha_threshold", vl.pass_alpha_threshold);
        BlendEmitPresentInt(o, a, vl.present, "cryptomatte_flag", vl.cryptomatte_flag);
        BlendEmitPresentInt(o, a, vl.present, "cryptomatte_levels", vl.cryptomatte_levels);
        BlendEmitPresentInt(o, a, vl.present, "grease_pencil_flags", vl.grease_pencil_flags);
        BlendEmitPresentInt(o, a, vl.present, "samples", vl.samples);
        BlendEmitPresentName(o, a, vl.present, "mat_override", vl.mat_override);
        BlendEmitPresentName(o, a, vl.present, "world_override", vl.world_override);
        BlendEmitPresentName(o, a, vl.present, "basact", vl.basactObject);
        BlendEmitPresentName(o, a, vl.present, "active_collection", vl.activeCollection);
        BlendEmitPresentName(o, a, vl.present, "active_aov", vl.activeAov);
        BlendEmitPresentName(o, a, vl.present, "active_lightgroup", vl.activeLightgroup);
        {
            rapidjson::Value p;
            if (BlendIdPropGroupToObject(vl.id_properties.get(), p, a)) {
                o.AddMember("id_properties", p, a);
            }
            rapidjson::Value sp;
            if (BlendIdPropGroupToObject(vl.system_properties.get(), sp, a)) {
                o.AddMember("system_properties", sp, a);
            }
        }
        if (vl.present.count("freestyle_config") != 0) {
            rapidjson::Value fc(rapidjson::kObjectType);
            BlendEmitFreestyleConfig(vl.freestyle_config, fc, a);
            o.AddMember("freestyle_config", fc, a);
        }
        if (vl.present.count("eevee") != 0) {
            rapidjson::Value ev(rapidjson::kObjectType);
            BlendEmitPresentInt(ev, a, vl.eevee.present, "render_passes", vl.eevee.render_passes);
            BlendEmitPresentFloat(ev, a, vl.eevee.present, "ambient_occlusion_distance",
                    vl.eevee.ambient_occlusion_distance);
            BlendEmitPresentInt(ev, a, vl.eevee.present, "denoising_pass_flags", vl.eevee.denoising_pass_flags);
            o.AddMember("eevee", ev, a);
        }
        rapidjson::Value aovs(rapidjson::kArrayType);
        BlendForEachList<ViewLayerAOV>(vl.aovs, "ViewLayerAOV", [&](ViewLayerAOV &aov) {
            rapidjson::Value e(rapidjson::kObjectType);
            if (aov.present.count("name") != 0) {
                BlendJsonAddString(e, a, "name", aov.name);
            }
            BlendEmitPresentInt(e, a, aov.present, "flag", aov.flag);
            if (aov.present.count("type") != 0) {
                BlendJsonAddInt(e, a, "type", aov.type);
                BlendJsonAddString(e, a, "type_name", aov.type == 1 ? "color" : "value");
            }
            aovs.PushBack(e, a);
        });
        if (!aovs.Empty()) {
            o.AddMember("aovs", aovs, a);
        }
        rapidjson::Value lgs(rapidjson::kArrayType);
        BlendForEachList<ViewLayerLightgroup>(vl.lightgroups, "ViewLayerLightgroup",
                [&](ViewLayerLightgroup &lg) {
                    rapidjson::Value s(lg.name, a);
                    lgs.PushBack(s, a);
                });
        if (!lgs.Empty()) {
            o.AddMember("lightgroups", lgs, a);
        }

        rapidjson::Value lcs(rapidjson::kArrayType);
        BlendEmitLayerCollections(vl.layer_collections, lcs, a);
        if (!lcs.Empty()) {
            o.AddMember("layer_collections", lcs, a);
        }

        // Object bases: one per object that is part of this layer (excluded collections have none).
        rapidjson::Value bases(rapidjson::kArrayType);
        bool layerFlagsKnown = true;
        BlendForEachList<Base>(vl.object_bases, "Base", [&](Base &b) {
            rapidjson::Value e(rapidjson::kObjectType);
            BlendEmitPresentName(e, a, b.present, "object", b.objectName);
            BlendEmitPresentInt(e, a, b.present, "flag", b.flag);
            BlendEmitPresentInt(e, a, b.present, "flag_from_collection", b.flag_from_collection);
            BlendEmitPresentInt(e, a, b.present, "flag_legacy", b.flag_legacy);
            BlendEmitPresentInt(e, a, b.present, "local_view_bits", b.local_view_bits);
            BlendEmitPresentInt(e, a, b.present, "local_collections_bits", b.local_collections_bits);
            // Collection-derived bits are authoritative; object restrictions are applied below.
            const bool haveBits = b.present.count("flag_from_collection") != 0 || b.present.count("flag") != 0;
            if (!haveBits) {
                layerFlagsKnown = false;
            } else {
                const int bits = b.present.count("flag_from_collection") != 0 ? b.flag_from_collection : b.flag;
                BlendJsonAddBool(e, a, "enabled_viewport", (bits & kBaseEnabledViewport) != 0);
                BlendJsonAddBool(e, a, "enabled_render_collection", (bits & kBaseEnabledRender) != 0);
                BlendJsonAddBool(e, a, "selectable", (bits & kBaseSelectable) != 0);
                BlendJsonAddBool(e, a, "holdout", (bits & kBaseHoldout) != 0);
                BlendJsonAddBool(e, a, "indirect_only", (bits & kBaseIndirectOnly) != 0);
                BlendJsonAddBool(e, a, "from_dupli", (bits & kBaseFromDupli) != 0);
                BlendJsonAddBool(e, a, "from_set", (bits & kBaseFromSet) != 0);
                bool objHidden = false;
                if (b.object && b.object->hasVisibilityFlag && b.object->visibilityFlagIsModern) {
                    objHidden = (b.object->visibility_flag & kObHideRender) != 0;
                }
                // Blender BKE_base_eval_flags: collection render enable minus Object.hide_render.
                const bool effective = (bits & kBaseEnabledRender) != 0 && !objHidden;
                BlendJsonAddBool(e, a, "render", effective && useRender);
                if (effective && useRender && b.object) {
                    renderedIn[b.object.get()].push_back(layerName);
                }
            }
            bases.PushBack(e, a);
        });
        if (useRender) {
            anyRenderLayer = true;
            if (!layerFlagsKnown) {
                flagsKnown = false;
            }
        }
        if (!bases.Empty()) {
            o.AddMember("object_bases", bases, a);
        }
        vlDoc.PushBack(o, a);
    });
    const bool haveViewLayers = !vlDoc.Empty();
    conv.blendSceneViewLayers = std::move(vlDoc);

    // Per-object refinement: renderable only when an enabled render layer actually renders it.
    if (haveViewLayers && anyRenderLayer && flagsKnown) {
        for (auto &kv : conv.objectCollectionInfo) {
            auto it = renderedIn.find(kv.first);
            if (it != renderedIn.end()) {
                kv.second.renderLayers = it->second;
            }
            const bool prior = kv.second.hasRenderable ? kv.second.renderable : true;
            kv.second.hasRenderable = true;
            kv.second.renderable = prior && !kv.second.renderLayers.empty();
        }
    }

    // Pre-2.8 render layers (Scene.r.layers).
    rapidjson::Document rlDoc;
    rlDoc.SetArray();
    auto &ra = rlDoc.GetAllocator();
    BlendForEachList<SceneRenderLayer>(in.r.layers, "SceneRenderLayer", [&](SceneRenderLayer &rl) {
        rapidjson::Value o(rapidjson::kObjectType);
        if (rl.present.count("name") != 0) {
            BlendJsonAddString(o, ra, "name", rl.name);
        }
        BlendEmitPresentName(o, ra, rl.present, "mat_override", rl.mat_override);
        BlendEmitPresentName(o, ra, rl.present, "world_override", rl.world_override);
        BlendEmitPresentName(o, ra, rl.present, "light_override", rl.light_override);
        const struct {
            const char *key;
            const char *layers;
            int value;
        } lays[] = { { "lay", "lay_layers", rl.lay }, { "lay_zmask", "lay_zmask_layers", rl.lay_zmask },
            { "lay_exclude", "lay_exclude_layers", rl.lay_exclude } };
        for (const auto &l : lays) {
            if (rl.present.count(l.key) != 0) {
                BlendJsonAddInt(o, ra, l.key, l.value);
                BlendLayBitsToIndices(o, ra, l.layers, l.value);
            }
        }
        BlendEmitPresentInt(o, ra, rl.present, "layflag", rl.layflag);
        BlendEmitPresentInt(o, ra, rl.present, "passflag", rl.passflag);
        BlendEmitPresentInt(o, ra, rl.present, "pass_xor", rl.pass_xor);
        BlendEmitPresentInt(o, ra, rl.present, "samples", rl.samples);
        BlendEmitPresentFloat(o, ra, rl.present, "pass_alpha_threshold", rl.pass_alpha_threshold);
        rapidjson::Value p;
        if (BlendIdPropGroupToObject(rl.prop.get(), p, ra)) {
            o.AddMember("prop", p, ra);
        }
        if (rl.present.count("freestyleConfig") != 0) {
            rapidjson::Value fc(rapidjson::kObjectType);
            BlendEmitFreestyleConfig(rl.freestyleConfig, fc, ra);
            o.AddMember("freestyleConfig", fc, ra);
        }
        rlDoc.PushBack(o, ra);
    });
    conv.blendSceneRenderLayersLegacy = std::move(rlDoc);
}

/**
 * BLEND_scene.dna.ids.<CODE>.<ID name>: every DNA field (file SDNA) of the animation / physics /
 * rest-pose data that defines mesh stand position and first-frame state: Object.adt/pose/
 * defbase/parent/transforms/rigidbody_object/rigidbody_constraint/soft/pd/particlesystem and
 * Armature/Hook/geometry/physics
 * modifiers, Scene.r/physics_settings/rigidbody_world/adt, complete Action (AC), Armature (AR),
 * Key (KE) datablocks and AnimData of any other ID. Object.type and Object.data (ID name; ID code in
 * the added `dataType`) identify the object's data block. See BlenderDnaDump.h for the value mapping.
 */
static void BlendBuildReferencedMaterials(ConversionData &conv);

static void BlendBuildDnaDump(ConversionData &conv, const Scene &scene) {
    using namespace Assimp::Blender;
    rapidjson::Document doc;
    doc.SetObject();
    auto &a = doc.GetAllocator();
    rapidjson::Value ids(rapidjson::kObjectType);

    static const std::set<std::string> kObjFields = { "id", "adt", "pose", "rigidbody_object",
        "rigidbody_constraint", "soft", "pd", "particlesystem", "modifiers", "type", "data",
        "defbase", "parent", "parentinv", "parsubstr", "partype", "obmat", "loc", "dloc", "scale", "dscale",
        "rot", "drot", "quat", "dquat", "rotAxis", "drotAxis", "rotAngle", "drotAngle", "rotmode" };
    static const std::set<std::string> kSceneFields = { "id", "adt", "r", "physics_settings", "rigidbody_world", "eevee", "hydra" };
    static const std::set<std::string> kAdtOnly = { "id", "adt" };

    const auto t0 = std::chrono::steady_clock::now();
    BlendDnaDumper dumper(conv.db);
    dumper.SetBufferSink([&conv](uint64_t key, const std::string &name, unsigned numElements, unsigned numComponents,
                                 unsigned componentType, std::vector<uint8_t> &&bytes) {
        const auto it = conv.physicsBufferByAddress.find(key);
        if (it != conv.physicsBufferByAddress.end()) {
            return it->second;
        }
        ConversionData::PhysicsBuffer buf;
        const int index = static_cast<int>(conv.physicsBuffers.size());
        buf.name = "pointcache/" + std::to_string(index) + "/" + name;
        buf.numElements = numElements;
        buf.numComponents = numComponents;
        buf.componentType = componentType;
        buf.bytes = std::move(bytes);
        conv.physicsBuffers.push_back(std::move(buf));
        conv.physicsBufferByAddress.emplace(key, index);
        return index;
    });
    for (const FileBlockHead &b : conv.db.entries) {
        if (!BlendDnaDumper::IsIdBlock(b) || b.dna_index >= conv.db.dna.structures.size()) {
            continue;
        }
        const std::string code = b.id.substr(0, 2);
        const Structure &st = conv.db.dna[b.dna_index];
        const std::string name = dumper.ReadIdName(b, 0);
        if (name.empty()) {
            continue;
        }
        rapidjson::Value v;
        try {
            if (code == "OB") {
                v = dumper.DumpIdBlock(b, &kObjFields, a);
                const std::string dataCode = dumper.IdCodeOfPointerField(b, "*data");
                if (v.IsObject() && !dataCode.empty()) {
                    v.AddMember("dataType", rapidjson::Value(dataCode.c_str(), a), a);
                }
            } else if (code == "SC") {
                v = dumper.DumpIdBlock(b, &kSceneFields, a);
            } else if (code == "AC" || code == "AR" || code == "KE" || code == "PA" || code == "MB" || code == "MA" || code == "TE") {
                v = dumper.DumpIdBlock(b, nullptr, a);
            } else if (st.Get("id") != nullptr) {
                v = dumper.DumpIdBlock(b, &kAdtOnly, a);
            } else {
                continue;
            }
        } catch (const std::exception &) {
            continue;
        }
        if (!v.IsObject() || v.MemberCount() == 0) {
            continue;
        }
        if (!ids.HasMember(code.c_str())) {
            ids.AddMember(rapidjson::Value(code.c_str(), a), rapidjson::Value(rapidjson::kObjectType), a);
        }
        ids[code.c_str()].AddMember(rapidjson::Value(name.c_str(), a), v, a);
    }
    doc.AddMember("ids", ids, a);
    rapidjson::Value poseSemantics(rapidjson::kObjectType);
    poseSemantics.AddMember("restPoseMatrices",
            rapidjson::Value("AR.bonebase[].arm_mat", a), a);
    poseSemantics.AddMember("storedPoseMatrices",
            rapidjson::Value("OB.pose.chanbase[].chan_mat/pose_mat", a), a);
    poseSemantics.AddMember("evaluatedPoseEmitted", false, a);
    poseSemantics.AddMember("storedPoseFrame",
            rapidjson::Value("not guaranteed to match the current scene frame", a), a);
    if (scene.r.present.count("cfra") != 0) {
        poseSemantics.AddMember("sceneFrameCurrent", scene.r.cfra, a);
    }
    if (scene.r.present.count("subframe") != 0) {
        poseSemantics.AddMember("sceneSubframe", scene.r.subframe, a);
    }
    doc.AddMember("poseSemantics", poseSemantics, a);
    conv.blendSceneDna = std::move(doc);
    ASSIMP_LOG_INFO("BLEND: DNA dump took ",
            std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count(), " ms");
}

/** When DNA dup_group/instance_collection is null, bind prototypes to a owning Collection. */
static std::string BlendResolveCollectionForPrototypes(
        const Scene &in,
        const std::vector<std::string> &protoNames) {
    if (protoNames.empty() || !in.master_collection) {
        return {};
    }
    std::vector<std::pair<std::string, std::vector<std::string>>> cols;
    BlendPtrVisit collections;
    BlendIndexCollections(in.master_collection.get(), cols, collections);
    std::string best;
    size_t bestExtra = static_cast<size_t>(-1);
    for (const auto &col : cols) {
        size_t hits = 0;
        const std::unordered_set<std::string> members(col.second.begin(), col.second.end());
        for (const std::string &pn : protoNames) {
            if (members.count(pn) != 0) {
                ++hits;
            }
        }
        if (hits != protoNames.size()) {
            continue;
        }
        const size_t extra = col.second.size() - hits;
        if (best.empty() || extra < bestExtra) {
            best = col.first;
            bestExtra = extra;
        }
    }
    return best;
}

static void BlendEmitFloatArray(rapidjson::Value &obj, rapidjson::Document::AllocatorType &a,
        const char *key, const std::vector<float> &v) {
    if (key == nullptr) {
        return;
    }
    BlendJsonAddMember(obj, a, key, BlendJsonMakeFloatArray(a, v));
}

static void BlendEmitIntArray(rapidjson::Value &obj, rapidjson::Document::AllocatorType &a,
        const char *key, const std::vector<int> &v) {
    if (key == nullptr) {
        return;
    }
    BlendJsonAddMember(obj, a, key, BlendJsonMakeIntArray(a, v));
}

static const aiNode *BlendFindNodeByName(const aiNode *n, const char *name) {
    if (!n || name == nullptr) {
        return nullptr;
    }
    if (n->mName == aiString(name)) {
        return n;
    }
    for (unsigned int ci = 0; ci < n->mNumChildren; ++ci) {
        if (const aiNode *f = BlendFindNodeByName(n->mChildren[ci], name)) {
            return f;
        }
    }
    return nullptr;
}

// ------------------------------------------------------------------------------------------------
void BlenderImporter::ParseSubCollection(const Blender::Scene &in, aiNode *root,
        const std::shared_ptr<Collection> &collection, ConversionData &conv_data) {
    // Kept for API stability: build Object.parent hierarchy from all objects in this
    // collection tree (same as ConvertBlendFile master_collection path).
    std::vector<Object *> all;
    BlendPtrVisit collections;
    BlendCollectCollectionObjects(collection.get(), all, collections);
    std::set<const Object *> allSet(all.begin(), all.end());
    std::deque<const Object *> no_parents;
    for (Object *ob : all) {
        if (BlendCastObject(ob) == nullptr) {
            continue;
        }
        if (ob->parent != nullptr && allSet.count(ob->parent) != 0) {
            conv_data.objects.insert(ob);
        } else {
            no_parents.push_back(ob);
        }
    }
    root->mNumChildren = static_cast<unsigned int>(no_parents.size());
    if (root->mNumChildren == 0) {
        root->mChildren = nullptr;
        return;
    }
    root->mChildren = new aiNode *[root->mNumChildren]();
    unsigned int nRoot = 0;
    for (unsigned int i = 0; i < root->mNumChildren; ++i) {
        aiNode *child = ConvertNode(in, no_parents[i], conv_data, aiMatrix4x4());
        if (child == nullptr) {
            continue;
        }
        root->mChildren[nRoot] = child;
        root->mChildren[nRoot]->mParent = root;
        ++nRoot;
    }
    root->mNumChildren = nRoot;
}

// ------------------------------------------------------------------------------------------------

/** Emit Asset Browser strings onto aiMetadata (Presence; aiString caps at AI_MAXLEN). */
void BlendEmitAssetBrowserMetadata(aiMetadata *&meta, const Assimp::Blender::AssetMetaData *asset,
        bool alsoSourceCopyright) {
    if (asset == nullptr) {
        return;
    }
    auto addStr = [&](const char *key, const std::string &val) {
        if (val.empty()) {
            return;
        }
        if (meta == nullptr) {
            meta = new aiMetadata();
        }
        // aiString(std::string) truncates to AI_MAXLEN-1.
        meta->Add(key, aiString(val));
    };
    addStr("Asset.Author", asset->author);
    addStr("Asset.Description", asset->description);
    addStr("Asset.Copyright", asset->copyright);
    addStr("Asset.License", asset->license);
    if (alsoSourceCopyright && !asset->copyright.empty()) {
        addStr(AI_METADATA_SOURCE_COPYRIGHT, asset->copyright);
    }
}

void BlenderImporter::ConvertBlendFile(aiScene *out, const Scene &in, const FileDatabase &file,
        const char *blenderVersion, const std::string &pFile, IOSystem *pIOHandler) {
    ConversionData conv(file);
    conv.io = pIOHandler;
    {
        const size_t slash = pFile.find_last_of("/\\");
        if (slash != std::string::npos) {
            conv.blendDirectory.assign(pFile, 0, slash);
        }
        // Host root for Image rematerialize (linked libs keep their own blendDirectory).
        conv.hostBlendDirectory = conv.blendDirectory;
    }

    {
        BlendIndexDnaStructs<Library>(file, "Library", conv.hostLibraries);
        for (const auto &lib : conv.hostLibraries) {
            if (!lib) {
                continue;
            }
            // Same as texture paths: emit BlendNormalizeRelativePath result (no leading //).
            const std::string norm = BlendNormalizeRelativePath(BlendLibraryDnaPath(*lib));
            if (!norm.empty()) {
                conv.hostLibraryFilenames.push_back(norm);
            }
        }
    }

    // 0al16: collection membership / renderable / view_settings Presence (before ConvertNode).
    BlendBuildCollectionPresence(in, conv);
    BlendBuildViewLayers(in, conv);
    BlendBuildDnaDump(conv, in);

    aiNode *root = out->mRootNode = new aiNode("<BlenderRoot>");
    // Blender 2.8+: objects live in master_collection. Hierarchy must follow Object.parent
    // (glTF/exporter style) - not flat Collection membership.
    if (in.master_collection) {
        ParseSubCollection(in, root, in.master_collection, conv);
    } else {
        std::deque<const Object *> no_parents;
        BlendPtrVisit bases;
        for (std::shared_ptr<Base> cur = BlendCastBasePtr(in.base.first); cur && bases.enter(cur.get()); cur = BlendCastBasePtr(cur->next)) {
            const Object *obj = BlendCastObject(cur->object.get());
            if (obj != nullptr) {
                if (!obj->parent) {
                    no_parents.push_back(obj);
                } else {
                    conv.objects.insert(obj);
                }
            }
        }
        BlendPtrVisit basact;
        for (std::shared_ptr<Base> cur = BlendCastBasePtr(in.basact); cur && basact.enter(cur.get()); cur = BlendCastBasePtr(cur->next)) {
            const Object *obj = BlendCastObject(cur->object.get());
            if (obj != nullptr) {
                if (obj->parent) {
                    conv.objects.insert(obj);
                }
            }
        }

        if (no_parents.empty()) {
            ThrowException("Expected at least one object with no parent");
        }

        root->mNumChildren = static_cast<unsigned int>(no_parents.size());
        root->mChildren = new aiNode *[root->mNumChildren]();
        unsigned int nRoot = 0;
        for (unsigned int i = 0; i < root->mNumChildren; ++i) {
            aiNode *child = ConvertNode(in, no_parents[i], conv, aiMatrix4x4());
            if (child == nullptr) {
                continue;
            }
            root->mChildren[nRoot] = child;
            root->mChildren[nRoot]->mParent = root;
            ++nRoot;
        }
        root->mNumChildren = nRoot;
    }

    BuildMaterials(conv);

    {
        const unsigned matBase = static_cast<unsigned>(conv.materials->size());
        for (aiMaterial *mat : conv.linkedBuiltMaterials) {
            conv.materials->push_back(mat);
        }
        conv.linkedBuiltMaterials.clear();
        for (rapidjson::Document &body : conv.linkedMaterialSidecarJson) {
            conv.materialSidecarJson.push_back(std::move(body));
        }
        conv.linkedMaterialSidecarJson.clear();
        for (aiMesh *mesh : conv.meshes.get()) {
            if (mesh != nullptr && conv.linkedMeshes.count(mesh) != 0 &&
                    mesh->mMaterialIndex != static_cast<unsigned int>(-1)) {
                mesh->mMaterialIndex += matBase;
            }
        }
    }

    // 0al4: ParticleSettings.mtex[] -> typed $tex.file + meta (after mesh mats exist for UV resolve).
    BlendEmitParticleTypedMTexMaterials(conv);
    BlendEmitWorldEnv(in, conv);
    BlendEmitLineStyleNetworks(conv);

    // Presence: emit every packed Image ID block, not only those reached via materials.
    std::vector<std::shared_ptr<Image>> ownedPackedImages;
    BlendEmitAllPackedImages(conv, ownedPackedImages);
    BlendBuildReferencedMaterials(conv);

    if (conv.meshes->size()) {
        out->mMeshes = new aiMesh *[out->mNumMeshes = static_cast<unsigned int>(conv.meshes->size())];
        std::copy(conv.meshes->begin(), conv.meshes->end(), out->mMeshes);
        conv.meshes.dismiss();
    }

    if (conv.lights->size()) {
        out->mLights = new aiLight *[out->mNumLights = static_cast<unsigned int>(conv.lights->size())];
        std::copy(conv.lights->begin(), conv.lights->end(), out->mLights);
        conv.lights.dismiss();
    }

    if (conv.cameras->size()) {
        out->mCameras = new aiCamera *[out->mNumCameras = static_cast<unsigned int>(conv.cameras->size())];
        std::copy(conv.cameras->begin(), conv.cameras->end(), out->mCameras);
        conv.cameras.dismiss();
    }

    if (conv.materials->size()) {
        out->mMaterials = new aiMaterial *[out->mNumMaterials = static_cast<unsigned int>(conv.materials->size())];
        std::copy(conv.materials->begin(), conv.materials->end(), out->mMaterials);
        conv.materials.dismiss();
    }

    if (conv.textures->size()) {
        out->mTextures = new aiTexture *[out->mNumTextures = static_cast<unsigned int>(conv.textures->size())];
        std::copy(conv.textures->begin(), conv.textures->end(), out->mTextures);
        conv.textures.dismiss();
    }

    bool haveFps = false;
    float fps = 0.f;
    if (in.r.hasFrsSec) {
        haveFps = true;
        if (in.r.hasFrsSecBase && in.r.frs_sec_base != 0.f) {
            fps = static_cast<float>(in.r.frs_sec) / in.r.frs_sec_base;
        } else {
            fps = in.r.frs_sec;
        }
    }

    // Object TRS + Armature pose.bones + ShapeKey morph + MeshCache MDD -> typed anim.
    // mTicksPerSecond only when RenderData.frs_sec Present (authored 0 is 0).
    // Unread: leave ABI unspecified; do not emit sidecar FPS as 0.
    {
        std::vector<aiAnimation *> anims;
        Assimp::Blender::BlendConvertObjectAnimations(anims, conv);
        Assimp::Blender::BlendConvertShapeKeyAnimations(anims, conv);
        anims.insert(anims.end(), conv.pendingMeshAnims.begin(), conv.pendingMeshAnims.end());
        conv.pendingMeshAnims.clear();
        if (haveFps) {
            for (aiAnimation *anim : anims) {
                if (anim != nullptr) {
                    anim->mTicksPerSecond = fps;
                }
            }
        }
        if (!anims.empty()) {
            out->mNumAnimations = static_cast<unsigned int>(anims.size());
            out->mAnimations = new aiAnimation *[out->mNumAnimations];
            std::copy(anims.begin(), anims.end(), out->mAnimations);
        }
    }

    // acknowledge that the scene might come out incomplete
    // by Assimp's definition of `complete`: blender scenes
    // can consist of thousands of cameras or lights with
    // not a single mesh between them.
    if (!out->mNumMeshes) {
        out->mFlags |= AI_SCENE_FLAGS_INCOMPLETE;
    }

    // C0-S8 sidecars (doc/Sidecar.md BLEND). Always emit scene bag when Scene DNA loaded.
    // Typed: header SourceAsset_* + optional Scene Asset Browser fields (AssetMetaData).
    if (out->mMetaData == nullptr) {
        out->mMetaData = new aiMetadata();
    }

    // aiMesh::mNormals is specified as unit length; modifier emulation (Mirror/Subsurf) can leave averaged normals shorter.
    for (unsigned int mi = 0; mi < out->mNumMeshes; ++mi) {
        aiMesh *am = out->mMeshes[mi];
        if (am == nullptr || am->mNormals == nullptr) {
            continue;
        }
        for (unsigned int v = 0; v < am->mNumVertices; ++v) {
            const ai_real len = am->mNormals[v].Length();
            if (len > ai_real(1e-8) && std::abs(len - ai_real(1)) > ai_real(1e-5)) {
                am->mNormals[v] /= len;
            }
        }
    }

    // Typed bounding box over the final (post-modifier) geometry.
    for (unsigned int mi = 0; mi < out->mNumMeshes; ++mi) {
        aiMesh *am = out->mMeshes[mi];
        if (am == nullptr || am->mNumVertices == 0 || am->mVertices == nullptr) {
            continue;
        }
        aiVector3D lo = am->mVertices[0], hi = am->mVertices[0];
        for (unsigned int v = 1; v < am->mNumVertices; ++v) {
            const aiVector3D &p = am->mVertices[v];
            lo = aiVector3D(std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z));
            hi = aiVector3D(std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z));
        }
        am->mAABB.mMin = lo;
        am->mAABB.mMax = hi;
    }

    // S1 mesh CustomData layers + DNA srcVert buffer (MDD / Mesh Cache bind).
    for (unsigned int mi = 0; mi < out->mNumMeshes; ++mi) {
        // A1: Armature input. Without modifiers after the Armature modifier the emitted mesh is the input.
        if (mi < conv.meshSidecarJson.size() && out->mMeshes[mi] != nullptr && out->mMeshes[mi]->mNumBones > 0) {
            rapidjson::Document &jd = conv.meshSidecarJson[mi];
            if (jd.IsObject() && jd.HasMember("BLEND_skinningBinding") && jd["BLEND_skinningBinding"].IsObject()) {
                rapidjson::Value &bind = jd["BLEND_skinningBinding"];
                auto &al = jd.GetAllocator();
                if (!bind.HasMember("armatureInput") && bind.HasMember("modifierIndex") && bind["modifierIndex"].IsInt()) {
                    const int armIdx = bind["modifierIndex"].GetInt();
                    bool deferredAfter = false;
                    bool deferredBefore = false;
                    if (bind.HasMember("weightTransfers") && bind["weightTransfers"].IsArray()) {
                        for (const auto &wt : bind["weightTransfers"].GetArray()) {
                            if (!wt.IsObject() || !wt.HasMember("modifierIndex") || !wt["modifierIndex"].IsInt()) {
                                continue;
                            }
                            const int wi = wt["modifierIndex"].GetInt();
                            const char *st = (wt.HasMember("status") && wt["status"].IsString()) ?
                                                     wt["status"].GetString() :
                                                     "";
                            const bool deferred = BlendCStrEq(st, "deferred_host") ||
                                                  BlendCStrEq(st, "not_evaluated");
                            if (wi > armIdx && deferred) {
                                deferredAfter = true;
                            }
                            if (wi < armIdx && deferred) {
                                deferredBefore = true;
                            }
                        }
                    }
                    rapidjson::Value ai(rapidjson::kObjectType);
                    ai.AddMember("armatureModifierIndex", armIdx, al);
                    ai.AddMember("space", "mesh_local", al);
                    ai.AddMember("baseVertexCount", out->mMeshes[mi]->mNumVertices, al);
                    ai.AddMember("baseFaceCount", out->mMeshes[mi]->mNumFaces, al);
                    ai.AddMember("emittedMeshIsDnaBase", true, al);
                    ai.AddMember("topologySource", "aiMesh", al);
                    // Assimp does not evaluate Mirror/Subsurf: live verts are the DNA mesh.
                    // Host-bake: preArmature (e.g. Mirror) -> skin this vertex set -> postArmature (Subsurf).
                    ai.AddMember("status", "complete", al);
                    ai.AddMember("kind", "emitted_mesh", al);
                    if (deferredBefore || deferredAfter) {
                        ai.AddMember("note",
                                "emitted aiMesh is the DNA mesh (Assimp did not expand Mirror/Subsurf); "
                                "Host applies preArmature then skin then postArmature",
                                al);
                    } else {
                        ai.AddMember("note",
                                "the emitted aiMesh vertices are the Armature modifier input (no topology-changing modifier after it)",
                                al);
                    }
                    bind.AddMember("armatureInput", ai, al);
                }
            }
        }
        const bool hasJson = mi < conv.meshSidecarJson.size() && BlendJsonHasContent(conv.meshSidecarJson[mi]);
        const bool hasSrcVert = mi < conv.meshSrcVertDna.size() && !conv.meshSrcVertDna[mi].empty();
        const auto extraIt = out->mMeshes[mi] != nullptr ? conv.meshExtraBuffers.find(out->mMeshes[mi]) : conv.meshExtraBuffers.end();
        const bool hasExtra = extraIt != conv.meshExtraBuffers.end();
        if (!hasJson && !hasSrcVert && !hasExtra) {
            continue;
        }
        auto *sc = new aiMeshSidecar();
        if (hasJson) {
            sc->mExtensionsJson = BlendDupJson(conv.meshSidecarJson[mi], sc->mExtensionsJsonLength);
        }
        const bool emitSrcVert = hasSrcVert && out->mMeshes[mi] != nullptr &&
                                 conv.meshSrcVertDna[mi].size() == static_cast<size_t>(out->mMeshes[mi]->mNumVertices);
        // Per-corner buffers are only valid while modifier emulation kept the vertex count.
        const auto extraValid = [&](const ConversionData::MeshExtraBuffer &eb) {
            const aiMesh *m = out->mMeshes[mi];
            if (eb.name == "faceSmooth") {
                return m != nullptr && eb.numElements == m->mNumFaces;
            }
            const bool perCorner = eb.name == "customLoopNormal" || eb.name == "sharpEdge" || eb.name == "cornerEdge" ||
                               eb.name == "loopEdgeCrease" || eb.name == "loopVertexCrease";
            return !perCorner || (m != nullptr && eb.numElements == m->mNumVertices);
        };
        size_t validExtra = 0;
        if (hasExtra) {
            for (const auto &eb : extraIt->second) {
                validExtra += extraValid(eb) ? 1 : 0;
            }
        }
        const size_t numBuffers = (emitSrcVert ? 1 : 0) + validExtra;
        if (numBuffers > 0) {
            sc->mNumBuffers = static_cast<unsigned>(numBuffers);
            sc->mBuffers = new aiSidecarBuffer[numBuffers];
            size_t bi = 0;
            if (emitSrcVert) {
                const std::vector<int32_t> &sv = conv.meshSrcVertDna[mi];
                aiSidecarBuffer &buf = sc->mBuffers[bi++];
                buf.mName.Set("srcVert");
                buf.mNumElements = static_cast<unsigned>(sv.size());
                buf.mNumComponents = 1;
                buf.mComponentType = static_cast<unsigned>(aiSidecarComponentType_UnsignedInt);
                buf.mByteLength = sv.size() * sizeof(uint32_t);
                buf.mData = new uint8_t[buf.mByteLength];
                uint32_t *dst = reinterpret_cast<uint32_t *>(buf.mData);
                for (size_t i = 0; i < sv.size(); ++i) {
                    dst[i] = static_cast<uint32_t>(sv[i]);
                }
            }
            if (hasExtra) {
                for (const auto &eb : extraIt->second) {
                    if (!extraValid(eb)) {
                        continue;
                    }
                    aiSidecarBuffer &buf = sc->mBuffers[bi++];
                    buf.mName.Set(eb.name);
                    buf.mNumElements = eb.numElements;
                    buf.mNumComponents = eb.numComponents;
                    buf.mComponentType = eb.componentType;
                    buf.mByteLength = eb.bytes.size();
                    buf.mData = new uint8_t[buf.mByteLength > 0 ? buf.mByteLength : 1];
                    if (!eb.bytes.empty()) {
                        std::memcpy(buf.mData, eb.bytes.data(), eb.bytes.size());
                    }
                }
            }
        }
        AttachMeshSidecar(out, mi, sc);
    }

    // S3 material bag: BLEND_shader (+ BLEND_shader_principled when C6 flatten succeeded)
    for (unsigned int mati = 0; mati < out->mNumMaterials; ++mati) {
        rapidjson::Document body;
        if (mati < conv.materialSidecarJson.size() && BlendJsonHasContent(conv.materialSidecarJson[mati])) {
            body = std::move(conv.materialSidecarJson[mati]);
        } else {
            body.SetObject();
            auto &ba = body.GetAllocator();
            BlendJsonAddInt(body, ba, "schemaVersion", 1);
            rapidjson::Value source(rapidjson::kObjectType);
            BlendJsonAddString(source, ba, "format", "blend");
            rapidjson::Value sk("source", ba);
            body.AddMember(sk, source, ba);
            rapidjson::Value sh(rapidjson::kObjectType);
            if (mati < conv.materials_raw.size() && conv.materials_raw[mati]) {
                BlendJsonAddStringN(sh, ba, "name", conv.materials_raw[mati]->id.name + 2, MaxNameLen - 2);
            }
            rapidjson::Value k("BLEND_shader", ba);
            body.AddMember(k, sh, ba);
        }
        auto *msc = new aiMaterialSidecar();
        msc->mExtensionsJson = BlendDupJson(body, msc->mExtensionsJsonLength);
        AttachMaterialSidecar(out, mati, msc);
    }

    // S5/S6 physics: modifiers + soft/rigid DNA + particles + KHR-shaped rigid when fields exist
    if (conv.physicsRigidNodes.empty()) {
        conv.skippedCategories.push_back("BLEND_physics_rigidbody_object_pointer");
    }
    conv.skippedCategories.push_back("BLEND_shader_network_full_nodegraph");
    // C5: only blanket-skip Action/NLA when nothing was collected into anim sidecar
    // and no typed aiAnimation exists for those channels.
    if (conv.animPointerChannels.empty() && conv.driverChannels.empty() && out->mNumAnimations == 0) {
        // Still avoid silent drop: specific skip only when we truly have no Action DNA walk result.
        // Water Caustics has PlaneAction -> channels; this branch then does not fire.
        conv.skippedCategories.push_back("BLEND_action_nla_animation_sidecar");
    }
    // Sculpt cloth brushes (cloth_brushes_demo) - Brush DNA inventory into BLEND_physics_cloth.
    BlendCollectClothBrushPresence(conv, &in);
    const bool hasPhys = !conv.physicsSoftNodes.empty() || !conv.physicsClothNodes.empty() ||
                         !conv.physicsFluidNodes.empty() || !conv.physicsSmokeNodes.empty() ||
                         !conv.physicsRigidNodes.empty() || !conv.physicsParticleNodes.empty() ||
                         !conv.physicsJointNodes.empty() || !conv.physicsBlastNodes.empty() ||
                         !conv.physicsOceanNodes.empty() || !conv.physicsDynamicPaintNodes.empty() ||
                         !conv.physicsNodesModifierNodes.empty() ||
                         !conv.meshCacheNodes.empty() ||
                         !conv.physicsCollisionNodes.empty() || !conv.physicsCurveNodes.empty() ||
                         !conv.physicsSolidifyNodes.empty() ||
                         !conv.khrBodies.empty() || !conv.khrJoints.empty() ||
                         !conv.pointInstancers.empty();
    if (hasPhys) {
        std::unordered_map<std::string, int> nameToIndex;
        int nextIdx = 0;
        BlendBuildHierarchyIndexMap(out->mRootNode, nameToIndex, nextIdx);

        rapidjson::Document pjson = BlendJsonNewObject();
        auto &pha = pjson.GetAllocator();
        BlendJsonAddInt(pjson, pha, "schemaVersion", 1);
        {
            rapidjson::Value source(rapidjson::kObjectType);
            BlendJsonAddString(source, pha, "format", "blend");
            if (blenderVersion != nullptr && blenderVersion[0] != '\0') {
                BlendJsonAddString(source, pha, "blender_version", blenderVersion);
            }
            BlendJsonAddMember(pjson, pha, "source", std::move(source));
        }
        BlendAttachDumpedPointCaches(conv);
        BlendAttachTypedMemCaches(conv);
        BlendEmitPhysicsInvBag(pjson, pha, "BLEND_physics_softbody", conv.physicsSoftNodes, nameToIndex);
        BlendEmitPhysicsInvBag(pjson, pha, "BLEND_physics_cloth", conv.physicsClothNodes, nameToIndex);
        BlendEmitPhysicsInvBag(pjson, pha, "BLEND_modifier_nodes", conv.physicsNodesModifierNodes, nameToIndex);
        BlendEmitPhysicsInvBag(pjson, pha, "BLEND_physics_fluid", conv.physicsFluidNodes, nameToIndex);
        BlendEmitPhysicsInvBag(pjson, pha, "BLEND_physics_smoke", conv.physicsSmokeNodes, nameToIndex);
        BlendEmitPhysicsInvBag(pjson, pha, "BLEND_physics_rigidbody", conv.physicsRigidNodes, nameToIndex);
        if (conv.rigidWorldPointCache.IsObject() && pjson.HasMember("BLEND_physics_rigidbody")) {
            rapidjson::Value world(conv.rigidWorldPointCache, pha);
            BlendEmitPhysicsNodeStatus(world, pha, 0);
            pjson["BLEND_physics_rigidbody"].AddMember("world", world, pha);
        }
        BlendEmitPhysicsInvBag(pjson, pha, "BLEND_physics_particles", conv.physicsParticleNodes, nameToIndex);
        BlendEmitPhysicsInvBag(pjson, pha, "BLEND_physics_constraints", conv.physicsJointNodes, nameToIndex);
        BlendEmitPhysicsInvBag(pjson, pha, "BLEND_physics_blast", conv.physicsBlastNodes, nameToIndex);
        BlendEmitPhysicsInvBag(pjson, pha, "BLEND_modifier_ocean", conv.physicsOceanNodes, nameToIndex);
        BlendEmitPhysicsInvBag(pjson, pha, "BLEND_modifier_dynamic_paint", conv.physicsDynamicPaintNodes, nameToIndex);
        BlendEmitPhysicsInvBag(pjson, pha, "BLEND_modifier_solidify", conv.physicsSolidifyNodes, nameToIndex);
        // 0al: Mesh Cache / Mesh Sequence Cache / MDD / Alembic - paths + bind only.
        BlendEmitPhysicsInvBag(pjson, pha, "BLEND_mesh_cache", conv.meshCacheNodes, nameToIndex);
        BlendEmitPhysicsInvBag(pjson, pha, "BLEND_physics_collision", conv.physicsCollisionNodes, nameToIndex);
        BlendEmitPhysicsInvBag(pjson, pha, "BLEND_modifier_curve", conv.physicsCurveNodes, nameToIndex);
        // C13 PointInstancer (particle collection/object) - full detail in Physics heap bag.
        if (!conv.pointInstancers.empty()) {
            bool anyUnresolvedArrays = false;
            rapidjson::Value piNodes(rapidjson::kArrayType);
            for (size_t pi = 0; pi < conv.pointInstancers.size(); ++pi) {
                ConversionData::PointInstancerPending &inst = conv.pointInstancers[pi];
                if (inst.collectionName.empty()) {
                    inst.collectionName = BlendResolveCollectionForPrototypes(in, inst.prototypeNames);
                }
                rapidjson::Value node(rapidjson::kObjectType);
                BlendJsonAddString(node, pha, "name",
                        inst.systemName.empty() ? inst.emitterName : inst.systemName);
                BlendJsonAddString(node, pha, "kind", "PointInstancer");
                BlendJsonAddString(node, pha, "source", "BLEND_particle");
                BlendJsonAddString(node, pha, "emitter", inst.emitterName);
                BlendJsonAddString(node, pha, "system", inst.systemName);
                {
                    const auto it = nameToIndex.find(inst.emitterName);
                    if (it != nameToIndex.end()) {
                        BlendJsonAddInt(node, pha, "emitterIndex", it->second);
                    }
                }
                if (!inst.settingsName.empty()) {
                    BlendJsonAddString(node, pha, "settings", inst.settingsName);
                }
                if (!inst.collectionName.empty()) {
                    BlendJsonAddString(node, pha, "collection", inst.collectionName);
                }
                if (!inst.instanceObjectName.empty()) {
                    BlendJsonAddString(node, pha, "instanceObject", inst.instanceObjectName);
                }
                BlendJsonAddInt(node, pha, "ren_as", inst.ren_as);
                BlendJsonAddInt(node, pha, "from", inst.from);
                BlendJsonAddInt(node, pha, "distr", inst.distr);
                BlendJsonAddInt(node, pha, "flag", inst.flag);
                BlendJsonAddInt(node, pha, "totpart", inst.totpart);
                BlendJsonAddInt(node, pha, "seed", inst.seed);
                BlendJsonAddDouble(node, pha, "size", inst.size);
                BlendJsonAddDouble(node, pha, "randsize", inst.randsize);
                BlendJsonAddDouble(node, pha, "jitfac", inst.jitfac);
                if (inst.hasPartType) {
                    BlendJsonAddInt(node, pha, "part_type", inst.part_type);
                }
                if (!inst.part_kind.empty()) {
                    BlendJsonAddString(node, pha, "part_kind", inst.part_kind);
                }
                if (!inst.ren_as_kind.empty()) {
                    BlendJsonAddString(node, pha, "ren_as_kind", inst.ren_as_kind);
                }
                if (!inst.from_kind.empty()) {
                    BlendJsonAddString(node, pha, "from_kind", inst.from_kind);
                }
                if (!inst.distr_kind.empty()) {
                    BlendJsonAddString(node, pha, "distr_kind", inst.distr_kind);
                }
                BlendJsonAddBool(node, pha, "flagTrand", (inst.flag & (1 << 7)) != 0);
                BlendJsonAddBool(node, pha, "flagEdistr", (inst.flag & (1 << 8)) != 0);
                if (inst.hasPhystype) {
                    BlendJsonAddInt(node, pha, "phystype", inst.phystype);
                }
                if (inst.hasDrawAs) {
                    BlendJsonAddInt(node, pha, "draw_as", inst.draw_as);
                }
                if (inst.hasDraw) {
                    BlendJsonAddInt(node, pha, "draw", inst.draw);
                    BlendJsonAddBool(node, pha, "drawRandGr", (inst.draw & (1 << 10)) != 0);
                }
                if (inst.hasUserjit) {
                    BlendJsonAddInt(node, pha, "userjit", inst.userjit);
                }
                if (inst.hasGridRes) {
                    BlendJsonAddInt(node, pha, "grid_res", inst.grid_res);
                }
                if (inst.hasGridRand) {
                    BlendJsonAddDouble(node, pha, "grid_rand", inst.grid_rand);
                }
                if (inst.hasRandlife) {
                    BlendJsonAddDouble(node, pha, "randlife", inst.randlife);
                }
                if (inst.hasRandlength) {
                    BlendJsonAddDouble(node, pha, "randlength", inst.randlength);
                }
                if (inst.hasHairStep) {
                    BlendJsonAddInt(node, pha, "hair_step", inst.hair_step);
                }
                if (inst.hasDrawStep) {
                    BlendJsonAddInt(node, pha, "draw_step", inst.draw_step);
                }
                if (inst.hasRenStep) {
                    BlendJsonAddInt(node, pha, "ren_step", inst.ren_step);
                }
                if (inst.hasHairLength) {
                    BlendJsonAddDouble(node, pha, "normfac", inst.normfac);
                    BlendJsonAddDouble(node, pha, "hair_length", inst.normfac * 4.f);
                }
                if (inst.hasRotmode) {
                    BlendJsonAddInt(node, pha, "rotmode", inst.rotmode);
                }
                if (inst.hasAvemode) {
                    BlendJsonAddInt(node, pha, "avemode", inst.avemode);
                }
                if (inst.hasPhasefac) {
                    BlendJsonAddDouble(node, pha, "phasefac", inst.phasefac);
                }
                if (inst.hasRandphasefac) {
                    BlendJsonAddDouble(node, pha, "randphasefac", inst.randphasefac);
                }
                if (inst.hasAvefac) {
                    BlendJsonAddDouble(node, pha, "avefac", inst.avefac);
                }
                if (inst.hasRandrotfac) {
                    BlendJsonAddDouble(node, pha, "randrotfac", inst.randrotfac);
                }
                if (inst.hasTanphase) {
                    BlendJsonAddDouble(node, pha, "tanphase", inst.tanphase);
                }
                if (inst.hasEmitterObjectScale) {
                    BlendJsonAddFloat3(node, pha, "emitterObjectScale", inst.emitterObjectScale[0],
                            inst.emitterObjectScale[1], inst.emitterObjectScale[2]);
                }
                if (const aiNode *enode = BlendFindNodeByName(out->mRootNode, inst.emitterName.c_str())) {
                    if (enode->mNumMeshes > 0) {
                        BlendJsonAddUint(node, pha, "emitterMeshIndex", enode->mMeshes[0]);
                        if (enode->mNumMeshes > 1) {
                            rapidjson::Value idxs(rapidjson::kArrayType);
                            for (unsigned emi = 0; emi < enode->mNumMeshes; ++emi) {
                                idxs.PushBack(enode->mMeshes[emi], pha);
                            }
                            BlendJsonAddMember(node, pha, "emitterMeshIndices", std::move(idxs));
                        }
                    }
                }
                rapidjson::Value prototypes(rapidjson::kArrayType);
                for (size_t pr = 0; pr < inst.prototypeNames.size(); ++pr) {
                    const std::string &pn = inst.prototypeNames[pr];
                    rapidjson::Value proto(rapidjson::kObjectType);
                    BlendJsonAddString(proto, pha, "name", pn);
                    if (pr < inst.prototypeIndices.size()) {
                        BlendJsonAddInt(proto, pha, "dupliIndex", inst.prototypeIndices[pr]);
                    }
                    if (pr < inst.prototypeCounts.size()) {
                        BlendJsonAddInt(proto, pha, "count", inst.prototypeCounts[pr]);
                    }
                    const auto nit = nameToIndex.find(pn);
                    if (nit != nameToIndex.end()) {
                        BlendJsonAddInt(proto, pha, "nodeIndex", nit->second);
                        if (const aiNode *pnode = BlendFindNodeByName(out->mRootNode, pn.c_str())) {
                            if (pnode->mNumMeshes > 0) {
                                BlendJsonAddUint(proto, pha, "meshIndex", pnode->mMeshes[0]);
                            }
                        }
                    }
                    prototypes.PushBack(proto, pha);
                }
                BlendJsonAddMember(node, pha, "prototypes", std::move(prototypes));
                if (inst.arraysResolved) {
                    BlendJsonAddBool(node, pha, "arraysResolved", true);
                    if (!inst.arraysSource.empty()) {
                        BlendJsonAddString(node, pha, "arraysSource", inst.arraysSource);
                    }
                    if (!inst.positionsSpace.empty()) {
                        BlendJsonAddString(node, pha, "positionsSpace", inst.positionsSpace);
                    }
                    if (inst.arraysSource == "dna_particles" && inst.part_type != ParticleSettings::Type_Hair) {
                        BlendJsonAddString(node, pha, "orientsSpace", "world");
                        BlendJsonAddString(node, pha, "scalesMeaning", "particle_size");
                    }
                    if (!inst.scalesSpace.empty()) {
                        BlendJsonAddString(node, pha, "scalesSpace", inst.scalesSpace);
                    }
                    BlendEmitFloatArray(node, pha, "positions", inst.positions);
                    BlendEmitFloatArray(node, pha, "orients", inst.orients);
                    BlendEmitFloatArray(node, pha, "scales", inst.scales);
                    if (!inst.protoIndices.empty()) {
                        BlendEmitIntArray(node, pha, "protoIndices", inst.protoIndices);
                    }
                } else {
                    BlendJsonAddBool(node, pha, "arraysResolved", false);
                    anyUnresolvedArrays = true;
                    rapidjson::Value hostEval(rapidjson::kObjectType);
                    BlendJsonAddString(hostEval, pha, "arraysOwner", "host");
                    if (inst.needsHairPathEvaluation) {
                        BlendJsonAddString(hostEval, pha, "recipe", "hair_path_v1");
                        BlendJsonAddString(hostEval, pha, "input", "BLEND_physics_particles.settings.hairPaths");
                    } else {
                        BlendJsonAddString(hostEval, pha, "recipe", "face_area_seed_v1");
                        BlendJsonAddString(hostEval, pha, "positionsSpace", "emitterLocal");
                        BlendJsonAddString(hostEval, pha, "scalesSpace", "emitterLocal");
                        BlendJsonAddString(hostEval, pha, "scalesProxy", "size_times_hair_length");
                        BlendJsonAddString(hostEval, pha, "scalesBlender", "size_times_pathcache_len");
                        BlendJsonAddString(hostEval, pha, "orientsProxy", "face_normal_quat");
                        BlendJsonAddString(hostEval, pha, "orientsBlender", "pathcache_pamat");
                        BlendJsonAddString(hostEval, pha, "rngNote",
                                "Assimp HashU32 interim; Blender psys_frand(seed,index) tables");
                        BlendJsonAddString(hostEval, pha, "protoPick", "index_mod_count_unless_drawRandGr");
                        if (inst.from == 1) {
                            BlendJsonAddString(hostEval, pha, "emitFrom", "face");
                        }
                    }
                    BlendJsonAddMember(node, pha, "hostEval", std::move(hostEval));
                }
                if (inst.hasPointCache) {
                    rapidjson::Value pc(rapidjson::kObjectType);
                    if (inst.hasPointCacheFlag) {
                        BlendJsonAddInt(pc, pha, "flag", inst.pointCacheFlag);
                    }
                    if (inst.hasPointCacheStep) {
                        BlendJsonAddInt(pc, pha, "step", inst.pointCacheStep);
                    }
                    if (inst.hasPointCacheStartframe) {
                        BlendJsonAddInt(pc, pha, "startframe", inst.pointCacheStartframe);
                    }
                    if (inst.hasPointCacheEndframe) {
                        BlendJsonAddInt(pc, pha, "endframe", inst.pointCacheEndframe);
                    }
                    if (inst.hasPointCacheTotpoint) {
                        BlendJsonAddInt(pc, pha, "totpoint", inst.pointCacheTotpoint);
                    }
                    if (inst.hasPointCacheIndex) {
                        BlendJsonAddInt(pc, pha, "index", inst.pointCacheIndex);
                    }
                    if (inst.hasPointCacheCompression) {
                        BlendJsonAddInt(pc, pha, "compression", static_cast<int>(inst.pointCacheCompression));
                    }
                    if (inst.hasPointCacheName) {
                        BlendJsonAddString(pc, pha, "name", inst.pointCacheName);
                    }
                    if (inst.hasPointCachePath) {
                        BlendJsonAddString(pc, pha, "pathDna", inst.pointCachePath);
                        const std::string resolved =
                                BlendEmitExternalImagePath(conv, inst.pointCachePath.c_str());
                        BlendJsonAddString(pc, pha, "cachePath", resolved);
                        BlendJsonAddString(pc, pha, "path", resolved);
                        if (inst.pointCachePath.size() >= 2 && inst.pointCachePath[0] == '/' &&
                                inst.pointCachePath[1] == '/') {
                            BlendJsonAddBool(pc, pha, "cachePathBlendRelative", true);
                        }
                        BlendJsonAddString(pc, pha, "cacheKind", "bphys");
                        BlendJsonAddString(pc, pha, "matrixSpace", "particles");
                    } else {
                        conv.skippedCategories.push_back(
                                std::string("BLEND_point_cache_no_path:") +
                                (inst.systemName.empty() ? inst.emitterName : inst.systemName));
                    }
                    BlendJsonAddMember(node, pha, "pointCache", std::move(pc));
                }
                piNodes.PushBack(node, pha);
            }
            rapidjson::Value piBag(rapidjson::kObjectType);
            BlendJsonAddMember(piBag, pha, "nodes", std::move(piNodes));
            BlendJsonAddMember(pjson, pha, "BLEND_point_instancers", std::move(piBag));
            if (anyUnresolvedArrays) {
                conv.skippedCategories.push_back("BLEND_particle_instance_arrays");
            }
        }
        if (!conv.khrBodies.empty() || !conv.khrJoints.empty()) {
            BlendEmitKhrPhysics(pjson, pha, conv, nameToIndex, out);
        }
        auto *psc = new aiPhysicsSidecar();
        psc->mExtensionsJson = BlendDupJson(pjson, psc->mExtensionsJsonLength);
        if (!conv.physicsBuffers.empty()) {
            psc->mNumBuffers = static_cast<unsigned int>(conv.physicsBuffers.size());
            psc->mBuffers = new aiSidecarBuffer[psc->mNumBuffers];
            for (unsigned int i = 0; i < psc->mNumBuffers; ++i) {
                const ConversionData::PhysicsBuffer &src = conv.physicsBuffers[i];
                aiSidecarBuffer &dst = psc->mBuffers[i];
                dst.mName.Set(src.name);
                dst.mNumElements = src.numElements;
                dst.mNumComponents = src.numComponents;
                dst.mComponentType = src.componentType;
                dst.mByteLength = src.bytes.size();
                dst.mData = new uint8_t[dst.mByteLength];
                std::memcpy(dst.mData, src.bytes.data(), dst.mByteLength);
            }
        }
        AttachPhysicsSidecar(out, psc);
    }

    // C5 Animation sidecar: modifier/pointer FCurves + DNA Drivers (ChannelDriver).
    auto fillFloatBuf = [](aiSidecarBuffer &buf, const std::string &name, const std::vector<float> &data) {
        buf.mName.Set(name);
        buf.mNumElements = static_cast<unsigned>(data.size());
        buf.mNumComponents = 1;
        buf.mComponentType = static_cast<unsigned>(aiSidecarComponentType_Float);
        buf.mByteLength = data.size() * sizeof(float);
        buf.mData = new uint8_t[buf.mByteLength];
        if (!data.empty()) {
            std::memcpy(buf.mData, data.data(), buf.mByteLength);
        }
    };
    if (!conv.animPointerChannels.empty()) {
        struct PointerGroup {
            std::string actionName;
            const Object *object;
            const bAction *action;
            std::vector<size_t> channels;
        };
        std::vector<PointerGroup> groups;
        for (size_t ci = 0; ci < conv.animPointerChannels.size(); ++ci) {
            const auto &channel = conv.animPointerChannels[ci];
            const std::string name = channel.actionName.empty() ? "Action" : channel.actionName;
            auto group = std::find_if(groups.begin(), groups.end(), [&](const PointerGroup &g) {
                return g.object == channel.object && g.action == channel.action && g.actionName == name;
            });
            if (group == groups.end()) {
                groups.push_back({ name, channel.object, channel.action, {} });
                group = groups.end() - 1;
            }
            group->channels.push_back(ci);
        }
        for (const PointerGroup &group : groups) {
            const std::vector<size_t> &chs = group.channels;
            const aiAnimation *matched = nullptr;
            unsigned matches = 0;
            if (group.action != nullptr) {
                for (const auto &source : conv.typedActionSources) {
                    if (source.object == group.object && source.action == group.action) {
                        matched = source.animation;
                        ++matches;
                    }
                }
            }
            unsigned aidx = out->mNumAnimations;
            if (matches == 1) {
                for (unsigned i = 0; i < out->mNumAnimations; ++i) {
                    if (out->mAnimations[i] == matched) {
                        aidx = i;
                        break;
                    }
                }
            }

            const unsigned nBuf = static_cast<unsigned>(chs.size() * 2u);
            auto *asc = new aiAnimationSidecar();
            asc->mNumBuffers = nBuf;
            asc->mBuffers = new aiSidecarBuffer[nBuf];
            rapidjson::Document ajson = BlendJsonNewObject();
            auto &aa = ajson.GetAllocator();
            BlendJsonAddInt(ajson, aa, "schemaVersion", 1);
            {
                rapidjson::Value source(rapidjson::kObjectType);
                BlendJsonAddString(source, aa, "format", "blend");
                BlendJsonAddMember(ajson, aa, "source", std::move(source));
            }
            rapidjson::Value pointer(rapidjson::kObjectType);
            BlendJsonAddString(pointer, aa, "action", group.actionName);
            rapidjson::Value channels(rapidjson::kArrayType);
            for (size_t i = 0; i < chs.size(); ++i) {
                const auto &ch = conv.animPointerChannels[chs[i]];
                const unsigned biTimes = static_cast<unsigned>(i * 2u);
                const unsigned biVals = biTimes + 1u;
                const std::string tName = "ch" + std::to_string(i) + "_times";
                const std::string vName = "ch" + std::to_string(i) + "_values";
                fillFloatBuf(asc->mBuffers[biTimes], tName, ch.times);
                fillFloatBuf(asc->mBuffers[biVals], vName, ch.values);
                rapidjson::Value co(rapidjson::kObjectType);
                BlendJsonAddString(co, aa, "node", ch.nodeName);
                BlendJsonAddString(co, aa, "rnaPath", ch.rnaPath);
                BlendJsonAddInt(co, aa, "arrayIndex", ch.arrayIndex);
                const std::string pointerPath = "/nodes/" + ch.nodeName + "/" + ch.rnaPath;
                BlendJsonAddString(co, aa, "pointer", pointerPath);
                BlendJsonAddString(co, aa, "inputBuffer", tName);
                BlendJsonAddString(co, aa, "outputBuffer", vName);
                BlendJsonAddInt(co, aa, "outputComponents", 1);
                BlendJsonAddString(co, aa, "interpolation", "LINEAR");
                channels.PushBack(co, aa);
            }
            BlendJsonAddMember(pointer, aa, "channels", std::move(channels));
            BlendJsonAddMember(ajson, aa, "BLEND_animation_pointer", std::move(pointer));
            asc->mExtensionsJson = BlendDupJson(ajson, asc->mExtensionsJsonLength);
            if (aidx < out->mNumAnimations) {
                AttachAnimationSidecar(out, aidx, asc);
            } else {
                AttachUnboundAnimationSidecar(out, aiString(group.actionName), asc);
            }
        }
    }
    // A5 Action identity: every typed Action animation states where its Action is referenced
    // (active slot, NLA strip, stash track) so Hosts can play exactly one clip per Action.
    for (const auto &source : conv.typedActionSources) {
        unsigned aidx = out->mNumAnimations;
        for (unsigned i = 0; i < out->mNumAnimations; ++i) {
            if (out->mAnimations[i] == source.animation) {
                aidx = i;
                break;
            }
        }
        if (aidx >= out->mNumAnimations || source.action == nullptr || source.object == nullptr) {
            continue;
        }
        rapidjson::Document ajson;
        auto *existing = const_cast<aiAnimationSidecar *>(aiGetAnimationSidecar(out, aidx));
        if (existing != nullptr && existing->mExtensionsJson != nullptr) {
            ajson.Parse(existing->mExtensionsJson, existing->mExtensionsJsonLength);
        }
        if (!ajson.IsObject()) {
            ajson = BlendJsonNewObject();
            auto &sa = ajson.GetAllocator();
            BlendJsonAddInt(ajson, sa, "schemaVersion", 1);
            rapidjson::Value src(rapidjson::kObjectType);
            BlendJsonAddString(src, sa, "format", "blend");
            BlendJsonAddMember(ajson, sa, "source", std::move(src));
        }
        auto &aa = ajson.GetAllocator();
        rapidjson::Value identity(rapidjson::kObjectType);
        BlendJsonAddStringN(identity, aa, "action", source.action->id.name + 2, MaxNameLen - 2);
        BlendJsonAddStringN(identity, aa, "ownerObject", source.object->id.name + 2, MaxNameLen - 2);
        bool isActive = false;
        rapidjson::Value occurrences(rapidjson::kArrayType);
        for (const auto &occ : source.occurrences) {
            rapidjson::Value o(rapidjson::kObjectType);
            BlendJsonAddString(o, aa, "source", occ.source);
            if (occ.source == "active") {
                isActive = true;
            } else {
                BlendJsonAddString(o, aa, "trackName", occ.trackName);
                BlendJsonAddString(o, aa, "stripName", occ.stripName);
                BlendJsonAddInt(o, aa, "trackIndex", occ.trackIndex);
                if (occ.hasTrackFlag) {
                    BlendJsonAddInt(o, aa, "trackFlag", occ.trackFlag);
                }
                if (occ.hasStripFlag) {
                    BlendJsonAddInt(o, aa, "stripFlag", occ.stripFlag);
                }
                BlendJsonAddDouble(o, aa, "stripStart", occ.stripStart);
                BlendJsonAddDouble(o, aa, "stripEnd", occ.stripEnd);
                BlendJsonAddDouble(o, aa, "repeat", occ.repeat);
                BlendJsonAddDouble(o, aa, "scale", occ.scale);
            }
            BlendJsonAddDouble(o, aa, "influence", occ.influence);
            BlendJsonAddInt(o, aa, "blendMode", occ.blendMode);
            BlendJsonAddInt(o, aa, "extendMode", occ.extendMode);
            occurrences.PushBack(o, aa);
        }
        BlendJsonAddBool(identity, aa, "isActiveAction", isActive);
        BlendJsonAddMember(identity, aa, "occurrences", std::move(occurrences));
        BlendJsonAddMember(ajson, aa, "BLEND_actionIdentity", std::move(identity));
        if (existing != nullptr) {
            delete[] existing->mExtensionsJson;
            existing->mExtensionsJson = BlendDupJson(ajson, existing->mExtensionsJsonLength);
        } else {
            auto *asc = new aiAnimationSidecar();
            asc->mExtensionsJson = BlendDupJson(ajson, asc->mExtensionsJsonLength);
            AttachAnimationSidecar(out, aidx, asc);
        }
    }
    if (!conv.driverChannels.empty()) {
        // Group by owner Object name (Presence).
        std::map<std::string, std::vector<size_t>> byOwner;
        for (size_t ci = 0; ci < conv.driverChannels.size(); ++ci) {
            const std::string &on = conv.driverChannels[ci].ownerName;
            byOwner[on.empty() ? std::string("_") : on].push_back(ci);
        }
        // Optional key buffers for driver generator FCurves.
        size_t nKeyPairs = 0;
        for (const auto &ch : conv.driverChannels) {
            if (!ch.keyTimes.empty()) {
                ++nKeyPairs;
            }
        }
        auto *asc = new aiAnimationSidecar();
        asc->mNumBuffers = static_cast<unsigned>(nKeyPairs * 2u);
        asc->mBuffers = (asc->mNumBuffers > 0) ? new aiSidecarBuffer[asc->mNumBuffers] : nullptr;
        rapidjson::Document ajson = BlendJsonNewObject();
        auto &aa = ajson.GetAllocator();
        BlendJsonAddInt(ajson, aa, "schemaVersion", 1);
        {
            rapidjson::Value source(rapidjson::kObjectType);
            BlendJsonAddString(source, aa, "format", "blend");
            BlendJsonAddMember(ajson, aa, "source", std::move(source));
        }
        rapidjson::Value owners(rapidjson::kArrayType);
        unsigned bufIdx = 0;
        size_t keyPairIdx = 0;
        for (const auto &kv : byOwner) {
            const auto &chs = kv.second;
            const auto &first = conv.driverChannels[chs[0]];
            rapidjson::Value owner(rapidjson::kObjectType);
            BlendJsonAddString(owner, aa, "idCode", first.ownerIdCode);
            BlendJsonAddString(owner, aa, "idName", first.ownerName);
            rapidjson::Value drivers(rapidjson::kArrayType);
            for (size_t i = 0; i < chs.size(); ++i) {
                const auto &ch = conv.driverChannels[chs[i]];
                rapidjson::Value drv(rapidjson::kObjectType);
                if (!ch.rnaPath.empty()) {
                    BlendJsonAddString(drv, aa, "rnaPath", ch.rnaPath);
                }
                BlendJsonAddInt(drv, aa, "arrayIndex", ch.arrayIndex);
                BlendJsonAddInt(drv, aa, "type", ch.type);
                if (const char *tn = BlendDriverTypeName(ch.type)) {
                    BlendJsonAddString(drv, aa, "typeName", tn);
                }
                BlendJsonAddInt(drv, aa, "flag", ch.flag);
                if (ch.hasInfluence) {
                    BlendJsonAddDouble(drv, aa, "influence", ch.influence);
                }
                if (!ch.expression.empty()) {
                    BlendJsonAddString(drv, aa, "expression", ch.expression);
                }
                if (!ch.variables.empty()) {
                    rapidjson::Value variables(rapidjson::kArrayType);
                    for (size_t vi = 0; vi < ch.variables.size(); ++vi) {
                        const auto &ve = ch.variables[vi];
                        rapidjson::Value var(rapidjson::kObjectType);
                        if (!ve.name.empty()) {
                            BlendJsonAddString(var, aa, "name", ve.name);
                        }
                        BlendJsonAddInt(var, aa, "type", ve.type);
                        if (const char *vn = BlendDriverVarTypeName(ve.type)) {
                            BlendJsonAddString(var, aa, "typeName", vn);
                        }
                        if (ve.flag != 0) {
                            BlendJsonAddInt(var, aa, "flag", ve.flag);
                        }
                        if (!ve.targets.empty()) {
                            rapidjson::Value targets(rapidjson::kArrayType);
                            for (size_t ti = 0; ti < ve.targets.size(); ++ti) {
                                const auto &te = ve.targets[ti];
                                rapidjson::Value tgt(rapidjson::kObjectType);
                                if (!te.idCode.empty()) {
                                    BlendJsonAddString(tgt, aa, "idCode", te.idCode);
                                }
                                if (!te.idName.empty()) {
                                    BlendJsonAddString(tgt, aa, "idName", te.idName);
                                }
                                if (te.idtype != 0) {
                                    BlendJsonAddInt(tgt, aa, "idtype", te.idtype);
                                }
                                if (!te.rnaPath.empty()) {
                                    BlendJsonAddString(tgt, aa, "rnaPath", te.rnaPath);
                                }
                                if (!te.bone.empty()) {
                                    BlendJsonAddString(tgt, aa, "bone", te.bone);
                                }
                                BlendJsonAddInt(tgt, aa, "transformChannel", te.transChan);
                                if (const char *cn = BlendDriverTransChanName(te.transChan)) {
                                    BlendJsonAddString(tgt, aa, "transformChannelName", cn);
                                }
                                if (te.flag != 0) {
                                    BlendJsonAddInt(tgt, aa, "flag", te.flag);
                                }
                                if (te.hasOptions) {
                                    BlendJsonAddInt(tgt, aa, "options", te.options);
                                }
                                if (te.hasFallback) {
                                    BlendJsonAddDouble(tgt, aa, "fallbackValue", te.fallbackValue);
                                }
                                if (te.hasContextProperty) {
                                    BlendJsonAddInt(tgt, aa, "contextProperty", te.contextProperty);
                                }
                                if (te.hasRotationMode) {
                                    BlendJsonAddInt(tgt, aa, "rotationMode", static_cast<int>(te.rotationMode));
                                }
                                targets.PushBack(tgt, aa);
                            }
                            BlendJsonAddMember(var, aa, "targets", std::move(targets));
                        }
                        variables.PushBack(var, aa);
                    }
                    BlendJsonAddMember(drv, aa, "variables", std::move(variables));
                }
                if (!ch.keyTimes.empty()) {
                    const std::string tName = "drv" + std::to_string(keyPairIdx) + "_times";
                    const std::string vName = "drv" + std::to_string(keyPairIdx) + "_values";
                    fillFloatBuf(asc->mBuffers[bufIdx], tName, ch.keyTimes);
                    fillFloatBuf(asc->mBuffers[bufIdx + 1u], vName, ch.keyValues);
                    bufIdx += 2u;
                    ++keyPairIdx;
                    BlendJsonAddString(drv, aa, "keyInputBuffer", tName);
                    BlendJsonAddString(drv, aa, "keyOutputBuffer", vName);
                }
                drivers.PushBack(drv, aa);
            }
            BlendJsonAddMember(owner, aa, "drivers", std::move(drivers));
            owners.PushBack(owner, aa);
        }
        rapidjson::Value bag(rapidjson::kObjectType);
        BlendJsonAddMember(bag, aa, "owners", std::move(owners));
        BlendJsonAddMember(ajson, aa, "BLEND_drivers", std::move(bag));
        asc->mExtensionsJson = BlendDupJson(ajson, asc->mExtensionsJsonLength);
        AttachUnboundAnimationSidecar(out, aiString("BLEND_drivers"), asc);
    }

    // Scene DNA already loaded: active camera / world (Presence - no invent).
    const char *sceneCameraName = nullptr;
    int sceneCameraIndex = -1;
    if (in.camera && in.camera->id.name[0] != '\0') {
        sceneCameraName = in.camera->id.name + 2;
        for (unsigned int ci = 0; ci < out->mNumCameras; ++ci) {
            if (BlendCStrEq(sceneCameraName, out->mCameras[ci]->mName.C_Str(), MaxNameLen - 2)) {
                sceneCameraIndex = static_cast<int>(ci);
                break;
            }
        }
    }

    // Scene sidecar root - RapidJSON Writer (escape / commas / nesting).
    // Nested bags are owned RapidJSON Documents (CopyFrom, no string parse).
    rapidjson::Document sceneDoc;
    sceneDoc.SetObject();
    auto &sa = sceneDoc.GetAllocator();
    BlendJsonAddInt(sceneDoc, sa, "schemaVersion", 1);

    {
        rapidjson::Value source(rapidjson::kObjectType);
        BlendJsonAddString(source, sa, "format", "blend");
        if (blenderVersion != nullptr && blenderVersion[0] != '\0') {
            const std::string generator = std::string("Blender ") + blenderVersion;
            BlendJsonAddString(source, sa, "generator", generator);
            out->mMetaData->Add(AI_METADATA_SOURCE_FORMAT_VERSION, aiString(blenderVersion));
            out->mMetaData->Add(AI_METADATA_SOURCE_GENERATOR, aiString(generator));
        }
        BlendJsonAddInt(source, sa, "formatVersion", file.file_format_version);
        BlendJsonAddInt(source, sa, "blenderFileVersion", file.blender_file_version);
        if (in.unit.present.count("scale_length") != 0) {
            BlendJsonAddDouble(source, sa, "metersPerUnit", in.unit.scale_length);
        }
        // 0al70: full UnitSettings Presence under source.unit.
        if (!in.unit.present.empty()) {
            rapidjson::Value unit(rapidjson::kObjectType);
            BlendEmitUnitSettings(unit, sa, in.unit);
            if (!unit.ObjectEmpty()) {
                BlendJsonAddMember(source, sa, "unit", std::move(unit));
            }
        }
        if (haveFps) {
            BlendJsonAddDouble(source, sa, "timeCodesPerSecond", fps);
            BlendJsonAddDouble(source, sa, "framesPerSecond", fps);
        }
        if (in.r.hasSfra) {
            BlendJsonAddDouble(source, sa, "startTimeCode", static_cast<double>(in.r.sfra));
        }
        if (in.r.hasEfra) {
            BlendJsonAddDouble(source, sa, "endTimeCode", static_cast<double>(in.r.efra));
        }
        {
            rapidjson::Value k("source", sa);
            sceneDoc.AddMember(k, source, sa);
        }
    }

    {
        // Optional BLEND_file bag for host logs (container honesty)
        rapidjson::Value bf(rapidjson::kObjectType);
        BlendJsonAddInt(bf, sa, "formatVersion", file.file_format_version);
        BlendJsonAddInt(bf, sa, "blenderFileVersion", file.blender_file_version);
        rapidjson::Value k("BLEND_file", sa);
        sceneDoc.AddMember(k, bf, sa);
    }

    {
        rapidjson::Value blendScene(rapidjson::kObjectType);
        if (in.id.name[0] != '\0') {
            BlendJsonAddStringN(blendScene, sa, "name", in.id.name + 2, MaxNameLen - 2);
        }
        if (sceneCameraName != nullptr) {
            BlendJsonAddStringN(blendScene, sa, "camera", sceneCameraName, MaxNameLen - 2);
            if (sceneCameraIndex >= 0) {
                BlendJsonAddInt(blendScene, sa, "cameraIndex", sceneCameraIndex);
            }
        }
        if (in.world && in.world->id.name[0] != '\0') {
            BlendJsonAddStringN(blendScene, sa, "world", in.world->id.name + 2, MaxNameLen - 2);
        }
        BlendJsonAddCopied(blendScene, sa, "worldEnv", conv.worldEnv);
        BlendJsonAddCopied(blendScene, sa, "worldShaderNetwork", conv.worldShaderNetwork);
        // DNA RenderData.hair_type only (strand/strip/cylinder) — not CyclesCurveRenderSettings.
        if (in.r.hasHairType) {
            BlendJsonAddInt(blendScene, sa, "hair_type", static_cast<int>(in.r.hair_type));
            const char *hairKind = nullptr;
            switch (in.r.hair_type) {
            case RenderData::Hair_Strand: hairKind = "strand"; break;
            case RenderData::Hair_Strip: hairKind = "strip"; break;
            case RenderData::Hair_Cylinder: hairKind = "cylinder"; break;
            default: break;
            }
            if (hairKind != nullptr) {
                BlendJsonAddString(blendScene, sa, "hair_type_kind", hairKind);
            }
        }
        // 0al13: real cycles_curves_shape from Scene.id.properties["cycles_curves"].
        BlendAppendSceneCyclesCurves(in, blendScene, sa);
        // Engine IDProps (cycles / cycles_curves / hydra_storm / …) + DNA eevee/hydra.
        BlendEmitEngineIdPropGroups(in.id.properties.get(), blendScene, sa);
        // 0al62: Cycles RNA fills from version_update.py when IDProp keys absent.
        BlendEmitSceneCyclesWithVersioning(blendScene, sa, conv.db, in.r);
        if (in.hasEevee) {
            BlendEmitSceneEeveeDna(in.eevee, blendScene, sa);
        }
        if (in.hasHydra) {
            BlendEmitSceneHydraDna(in.hydra, blendScene, sa);
        }
        // 0al16: color management + collection tree / list.
        if (in.hasViewSettings) {
            rapidjson::Value vs(rapidjson::kObjectType);
            if (in.view_settings.hasViewTransform && in.view_settings.view_transform[0] != '\0') {
                BlendJsonAddString(vs, sa, "view_transform", in.view_settings.view_transform);
            }
            if (in.view_settings.hasLook && in.view_settings.look[0] != '\0') {
                BlendJsonAddString(vs, sa, "look", in.view_settings.look);
            }
            if (in.view_settings.hasExposure) {
                BlendJsonAddDouble(vs, sa, "exposure", in.view_settings.exposure);
            }
            if (in.view_settings.hasGamma) {
                BlendJsonAddDouble(vs, sa, "gamma", in.view_settings.gamma);
            }
            if (!vs.ObjectEmpty()) {
                rapidjson::Value k("view_settings", sa);
                blendScene.AddMember(k, vs, sa);
            }
        }
        // 0al70: Scene PhysicsSettings + ColorManaged display/colorspace Presence.
        if (in.hasPhysicsSettings) {
            rapidjson::Value ps(rapidjson::kObjectType);
            BlendEmitPhysicsSettings(ps, sa, in.physics_settings);
            if (!ps.ObjectEmpty()) {
                BlendJsonAddMember(blendScene, sa, "physics_settings", std::move(ps));
            }
        }
        if (in.hasDisplaySettings) {
            rapidjson::Value ds(rapidjson::kObjectType);
            BlendEmitColorManagedDisplaySettings(ds, sa, in.display_settings);
            if (!ds.ObjectEmpty()) {
                BlendJsonAddMember(blendScene, sa, "display_settings", std::move(ds));
            }
        }
        if (in.hasSequencerColorspaceSettings) {
            rapidjson::Value cs(rapidjson::kObjectType);
            BlendEmitColorManagedColorspaceSettings(cs, sa, in.sequencer_colorspace_settings);
            if (!cs.ObjectEmpty()) {
                BlendJsonAddMember(blendScene, sa, "sequencer_colorspace_settings", std::move(cs));
            }
        }
        if (in.hasLinearColorspaceSettings) {
            rapidjson::Value cs(rapidjson::kObjectType);
            BlendEmitColorManagedColorspaceSettings(cs, sa, in.linear_colorspace_settings);
            if (!cs.ObjectEmpty()) {
                BlendJsonAddMember(blendScene, sa, "linear_colorspace_settings", std::move(cs));
            }
        }
        if (in.hasLay) {
            BlendJsonAddInt(blendScene, sa, "lay", in.lay);
        }
        BlendJsonAddCopied(blendScene, sa, "collections", conv.blendSceneCollections);
        BlendJsonAddCopied(blendScene, sa, "collectionTree", conv.blendSceneCollectionTree);
        if (!conv.blendSceneViewLayers.Empty()) {
            BlendJsonAddCopied(blendScene, sa, "viewLayers", conv.blendSceneViewLayers);
        }
        if (conv.blendSceneDna.IsObject() && conv.blendSceneDna.MemberCount() > 0) {
            BlendJsonAddCopied(blendScene, sa, "dna", conv.blendSceneDna);
        }
        if (conv.blendSceneRefMaterials.IsArray() && conv.blendSceneRefMaterials.Size() > 0) {
            BlendJsonAddCopied(blendScene, sa, "referencedMaterials", conv.blendSceneRefMaterials);
        }
        if (!conv.blendSceneRenderLayersLegacy.Empty()) {
            BlendJsonAddCopied(blendScene, sa, "renderLayersLegacy", conv.blendSceneRenderLayersLegacy);
        }
        {
            const auto &rp = in.r.present;
            if (rp.count("cfra") != 0) BlendJsonAddInt(blendScene, sa, "frame_current", in.r.cfra);
            if (rp.count("subframe") != 0) BlendJsonAddDouble(blendScene, sa, "subframe", in.r.subframe);
            if (rp.count("framelen") != 0) BlendJsonAddDouble(blendScene, sa, "framelen", in.r.framelen);
            if (rp.count("frame_step") != 0) BlendJsonAddInt(blendScene, sa, "frame_step", in.r.frame_step);
            if (rp.count("psfra") != 0) BlendJsonAddInt(blendScene, sa, "preview_frame_start", in.r.psfra);
            if (rp.count("pefra") != 0) BlendJsonAddInt(blendScene, sa, "preview_frame_end", in.r.pefra);
            if (rp.count("actlay") != 0) BlendJsonAddInt(blendScene, sa, "active_render_layer", in.r.actlay);
        }
        if (in.world) {
            rapidjson::Value worldEng(rapidjson::kObjectType);
            BlendEmitEngineIdPropGroups(in.world->id.properties.get(), worldEng, sa);
            if (!worldEng.ObjectEmpty()) {
                rapidjson::Value k("worldEngine", sa);
                blendScene.AddMember(k, worldEng, sa);
            }
        }
        {
            rapidjson::Value k("BLEND_scene", sa);
            sceneDoc.AddMember(k, blendScene, sa);
        }
    }

    // S4 cameras / lights (typed already; bag for host inject inventory)
    {
        rapidjson::Value cameras(rapidjson::kArrayType);
        for (unsigned int ci = 0; ci < out->mNumCameras; ++ci) {
            const char *cname = out->mCameras[ci]->mName.C_Str();
            rapidjson::Value cam(rapidjson::kObjectType);
            BlendJsonAddUint(cam, sa, "index", ci);
            BlendJsonAddString(cam, sa, "name", cname);
            if (sceneCameraName != nullptr && BlendCStrEq(sceneCameraName, cname, MaxNameLen - 2)) {
                BlendJsonAddBool(cam, sa, "sceneCamera", true);
            }
            const auto itEx = conv.cameraSidecarExtras.find(cname);
            if (itEx != conv.cameraSidecarExtras.end() && BlendJsonHasContent(itEx->second)) {
                BlendJsonMergeExtras(cam, sa, itEx->second);
            }
            cameras.PushBack(cam, sa);
        }
        {
            rapidjson::Value k("cameras", sa);
            sceneDoc.AddMember(k, cameras, sa);
        }
    }
    {
        rapidjson::Value lights(rapidjson::kArrayType);
        for (unsigned int li = 0; li < out->mNumLights; ++li) {
            rapidjson::Value light(rapidjson::kObjectType);
            BlendJsonAddUint(light, sa, "index", li);
            BlendJsonAddString(light, sa, "name", out->mLights[li]->mName.C_Str());
            const auto itL = conv.lightSidecarExtras.find(out->mLights[li]->mName.C_Str());
            if (itL != conv.lightSidecarExtras.end() && BlendJsonHasContent(itL->second)) {
                BlendJsonMergeExtras(light, sa, itL->second);
            }
            lights.PushBack(light, sa);
        }
        {
            rapidjson::Value k("lights", sa);
            sceneDoc.AddMember(k, lights, sa);
        }
    }
    {
        rapidjson::Value lineStyles(rapidjson::kArrayType);
        for (const rapidjson::Document &entry : conv.lineStyleJsonEntries) {
            if (BlendJsonHasContent(entry)) {
                lineStyles.PushBack(rapidjson::Value(entry, sa), sa);
            }
        }
        {
            rapidjson::Value k("lineStyles", sa);
            sceneDoc.AddMember(k, lineStyles, sa);
        }
    }
    {
        rapidjson::Value volumes(rapidjson::kArrayType);
        for (const rapidjson::Document &entry : conv.volumeJsonEntries) {
            if (BlendJsonHasContent(entry)) {
                volumes.PushBack(rapidjson::Value(entry, sa), sa);
            }
        }
        {
            rapidjson::Value k("volumes", sa);
            sceneDoc.AddMember(k, volumes, sa);
        }
    }
    // C13 detail lives in Physics bag (heap). Scene JSON is heap via aiSceneSidecar
    // (not aiString / AI_MAXLEN - Cityscapes volumes[] + worldEnv exceed 1023).
    {
        rapidjson::Value pis(rapidjson::kArrayType);
        if (!conv.pointInstancers.empty()) {
            rapidjson::Value pi(rapidjson::kObjectType);
            BlendJsonAddUint(pi, sa, "count", static_cast<unsigned int>(conv.pointInstancers.size()));
            BlendJsonAddString(pi, sa, "bag", "BLEND_point_instancers");
            pis.PushBack(pi, sa);
        }
        {
            rapidjson::Value k("pointInstancers", sa);
            sceneDoc.AddMember(k, pis, sa);
        }
    }
    {
        rapidjson::Value composition(rapidjson::kObjectType);
        rapidjson::Value k("composition", sa);
        sceneDoc.AddMember(k, composition, sa);
    }
    {
        rapidjson::Value skipped(rapidjson::kArrayType);
        for (const std::string &cat : conv.skippedCategories) {
            rapidjson::Value v;
            v.SetString(cat.c_str(), static_cast<rapidjson::SizeType>(cat.size()), sa);
            skipped.PushBack(v, sa);
        }
        {
            rapidjson::Value k("skipped", sa);
            sceneDoc.AddMember(k, skipped, sa);
        }
    }

    {
        const std::string sceneJson = BlendJsonSerialize(sceneDoc);
        auto *ssc = new aiSceneSidecar();
        ssc->mExtensionsJson = BlendDupJson(sceneJson, ssc->mExtensionsJsonLength);
        AttachSceneSidecar(out, ssc);
    }
    out->mMetaData->Add(AI_METADATA_SOURCE_FORMAT, aiString("blend"));
    // Presence: DNA AssetMetaData on Scene ID (not Text datablocks).
    BlendEmitAssetBrowserMetadata(out->mMetaData, in.id.asset_data.get(), true);
    for (size_t i = 0; i < conv.hostLibraryFilenames.size(); ++i) {
        char key[64];
        std::snprintf(key, sizeof(key), "BLEND.library.%zu.filename", i);
        out->mMetaData->Add(key, aiString(conv.hostLibraryFilenames[i]));
    }
    size_t li = 0;
    for (const auto &kv : conv.linkedBlends) {
        if (!kv.second) {
            continue;
        }
        char key[64];
        std::snprintf(key, sizeof(key), "BLEND.library.%zu.resolved", li);
        out->mMetaData->Add(key, aiString(kv.second->resolvedPath));
        ++li;
    }
    const bool flag = true;
    if (aiSceneHasMeshSidecar(out)) {
        out->mMetaData->Add(AI_METADATA_MESH_SIDECAR, flag);
    }
    if (aiSceneHasMaterialSidecar(out)) {
        out->mMetaData->Add(AI_METADATA_MATERIAL_SIDECAR, flag);
    }
    if (aiSceneHasPhysicsSidecar(out)) {
        out->mMetaData->Add(AI_METADATA_PHYSICS_SIDECAR, flag);
    }
    if (aiSceneHasSceneSidecar(out)) {
        out->mMetaData->Add(AI_METADATA_SCENE_SIDECAR, flag);
    }
}

// ------------------------------------------------------------------------------------------------
/** BI DNA eMTex_MapTo bit -> Assimp type + usage (multi-bit: one emit per influence). */
struct BlendMTexMapHit {
    aiTextureType type{ aiTextureType_UNKNOWN };
    const char *usage{ "unmapped" };
    bool bumpScale{ false };
};

static void BlendCollectMTexMapHits(const MTex *tex, std::vector<BlendMTexMapHit> &out) {
    out.clear();
    if (tex == nullptr) {
        return;
    }
    const int map = static_cast<int>(tex->mapto);
    auto add = [&](int bit, aiTextureType type, const char *usage, bool bump = false) {
        if ((map & bit) == 0) {
            return;
        }
        BlendMTexMapHit h;
        h.type = type;
        h.usage = usage;
        h.bumpScale = bump;
        out.push_back(h);
    };
    // Blender 2.79 RNA labels (DNA_material_types.h MAP_*).
    add(MTex::MapType_COL, aiTextureType_DIFFUSE, "diffuse");
    if ((map & MTex::MapType_NORM) != 0) {
        BlendMTexMapHit h;
        const bool normalmap = (tex->tex && (tex->tex->imaflag & Tex::ImageFlags_NORMALMAP) != 0);
        h.type = normalmap ? aiTextureType_NORMALS : aiTextureType_HEIGHT;
        h.usage = normalmap ? "normal" : "height";
        h.bumpScale = true;
        out.push_back(h);
    }
    add(MTex::MapType_COLSPEC, aiTextureType_SPECULAR, "specularColor");
    add(MTex::MapType_COLMIR, aiTextureType_REFLECTION, "mirrorColor");
    // Diffuse reflectivity intensity - no dedicated Assimp type.
    add(MTex::MapType_REF, aiTextureType_UNKNOWN, "diffuseReflectivity");
    // Specular intensity (not hardness).
    add(MTex::MapType_SPEC, aiTextureType_SPECULAR, "specular");
    add(MTex::MapType_EMIT, aiTextureType_EMISSIVE, "emission");
    add(MTex::MapType_ALPHA, aiTextureType_OPACITY, "opacity");
    // Hardness = shininess.
    add(MTex::MapType_HAR, aiTextureType_SHININESS, "hardness");
    add(MTex::MapType_RAYMIRR, aiTextureType_REFLECTION, "rayMirror");
    add(MTex::MapType_TRANSLU, aiTextureType_TRANSMISSION, "translucency");
    add(MTex::MapType_AMB, aiTextureType_AMBIENT, "ambient");
    add(MTex::MapType_DISPLACE, aiTextureType_DISPLACEMENT, "displacement");
    add(MTex::MapType_WARP, aiTextureType_UNKNOWN, "warp");
    if (out.empty()) {
        BlendMTexMapHit h;
        h.type = aiTextureType_UNKNOWN;
        h.usage = "unmapped";
        out.push_back(h);
    }
}

void BlenderImporter::ResolveImage(aiMaterial *out, const Material *mat, const MTex *tex, const Image *img,
        ConversionData &conv_data, int mtexSlot) {
    aiString name;
    if (!BlendEnsureEmbeddedImage(img, conv_data, name)) {
        return;
    }

    std::vector<BlendMTexMapHit> hits;
    BlendCollectMTexMapHits(tex, hits);

    const unsigned matIndex = BlendMaterialRawIndex(conv_data, mat);
    const int uvIndex = BlendFindUvIndex(conv_data, matIndex, tex->uvname);
    const int mapBits = static_cast<int>(tex->mapto);
    bool bumpEmitted = false;

    auto emitOne = [&](aiTextureType texture_type, const char *usage) {
        const unsigned slot = conv_data.next_texture[texture_type]++;
        out->AddProperty(&name, AI_MATKEY_TEXTURE(texture_type, slot));
        BlendEmitUvWsrc(out, texture_type, slot, uvIndex);
        BlendEmitUvTransformFromMTex(out, texture_type, slot, *tex);
        BlendEmitTexUsageMeta(out, texture_type, slot, usage, mapBits, true, tex->uvname);
        if (mtexSlot >= 0) {
            out->AddProperty(&mtexSlot, 1, "$tex.blend.mtexSlot", texture_type, slot);
        }
        // Mesh binding hint: material raw index used by aiMesh::mMaterialIndex.
        const int mi = static_cast<int>(matIndex);
        out->AddProperty(&mi, 1, "$tex.blend.matIndex", texture_type, slot);
    };

    for (const BlendMTexMapHit &h : hits) {
        emitOne(h.type, h.usage);
        if (h.bumpScale && !bumpEmitted) {
            out->AddProperty(&tex->norfac, 1, AI_MATKEY_BUMPSCALING);
            bumpEmitted = true;
        }
        // Typed PBR slot: BI COL maps are also BASE_COLOR for Host Looks.
        if (h.type == aiTextureType_DIFFUSE && (mapBits & MTex::MapType_COL) != 0) {
            emitOne(aiTextureType_BASE_COLOR, "baseColor");
        }
    }
}

// ------------------------------------------------------------------------------------------------
void BlenderImporter::ResolveTexture(aiMaterial *out, const Material *mat, const MTex *tex, ConversionData &conv_data,
        int mtexSlot) {
    const Tex *rtex = tex->tex.get();
    if (!rtex || !rtex->type) {
        return;
    }

    // Only Type_IMAGE becomes a real $tex.file / embedded aiTexture.
    // Procedural BI types (EnvMap, Clouds, ...) are not inventable paths (presence):
    // skip the slot and record honesty in skipped[].
    switch (rtex->type) {
    case Tex::Type_CLOUDS:
    case Tex::Type_WOOD:
    case Tex::Type_MARBLE:
    case Tex::Type_MAGIC:
    case Tex::Type_BLEND:
    case Tex::Type_STUCCI:
    case Tex::Type_NOISE:
    case Tex::Type_PLUGIN:
    case Tex::Type_MUSGRAVE:
    case Tex::Type_VORONOI:
    case Tex::Type_DISTNOISE:
    case Tex::Type_ENVMAP:
    case Tex::Type_POINTDENSITY:
    case Tex::Type_VOXELDATA: {
        const char *disp = GetTextureTypeDisplayString(rtex->type);
        LogWarn("BLEND: skipping procedural texture type ", disp,
                " (no Image datablock; not inventing $tex.file)");
        std::string sk = "BLEND_texture_procedural_";
        sk += disp;
        conv_data.skippedCategories.push_back(sk);
        break;
    }

    case Tex::Type_IMAGE:
        if (!rtex->ima) {
            LogError("A texture claims to be an Image, but no image reference is given");
            break;
        }
        ResolveImage(out, mat, tex, rtex->ima.get(), conv_data, mtexSlot);
        break;

    default:
        ai_assert(false);
    };
}

// ------------------------------------------------------------------------------------------------
void BlenderImporter::BuildDefaultMaterial(Blender::ConversionData &conv_data) {
    // Assimp DefaultMaterial policy (BaseImporter / ScenePreprocessor):
    // name AI_DEFAULT_MATERIAL_NAME + diffuse (0.6,0.6,0.6). Needed here because
    // ScenePreprocessor only injects when mNumMaterials==0; Blender often has other
    // mats while some meshes still lack a slot.
    unsigned int index = static_cast<unsigned int>(-1);
    for (aiMesh *mesh : conv_data.meshes.get()) {
        if (mesh->mMaterialIndex == static_cast<unsigned int>(-1)) {

            if (index == static_cast<unsigned int>(-1)) {
                std::shared_ptr<Material> p(new Material());
                const size_t len = sizeof(AI_DEFAULT_MATERIAL_NAME) - 1;
                ai_assert(len < sizeof(p->id.name) - 2);
                memcpy(p->id.name + 2, AI_DEFAULT_MATERIAL_NAME, len);

                // Note: MSVC11 does not zero-initialize Material here, although it should.
                // Marker stub only - BuildMaterials emits Assimp-minimal keys (no blend.* invent).
                p->r = p->g = p->b = 0.6f;

                index = static_cast<unsigned int>(conv_data.materials_raw.size());
                conv_data.materials_raw.push_back(p);
                LogInfo("Adding Assimp default material '", AI_DEFAULT_MATERIAL_NAME, "'");
            }
            mesh->mMaterialIndex = index;
        }
    }
}

void BlenderImporter::AddBlendParams(aiMaterial *result, const Material *source) {
    aiColor3D diffuseColor(source->r, source->g, source->b);
    result->AddProperty(&diffuseColor, 1, "$mat.blend.diffuse.color", 0, 0);

    float diffuseIntensity = source->ref;
    result->AddProperty(&diffuseIntensity, 1, "$mat.blend.diffuse.intensity", 0, 0);

    int diffuseShader = source->diff_shader;
    result->AddProperty(&diffuseShader, 1, "$mat.blend.diffuse.shader", 0, 0);

    // No invent for missing DNA ramp fields (presence).

    aiColor3D specularColor(source->specr, source->specg, source->specb);
    result->AddProperty(&specularColor, 1, "$mat.blend.specular.color", 0, 0);

    float specularIntensity = source->spec;
    result->AddProperty(&specularIntensity, 1, "$mat.blend.specular.intensity", 0, 0);

    int specularShader = source->spec_shader;
    result->AddProperty(&specularShader, 1, "$mat.blend.specular.shader", 0, 0);

    int specularHardness = source->har;
    result->AddProperty(&specularHardness, 1, "$mat.blend.specular.hardness", 0, 0);

    int transparencyUse = source->mode & MA_TRANSPARENCY ? 1 : 0;
    result->AddProperty(&transparencyUse, 1, "$mat.blend.transparency.use", 0, 0);

    int transparencyMethod = source->mode & MA_RAYTRANSP ? 2 : (source->mode & MA_ZTRANSP ? 1 : 0);
    result->AddProperty(&transparencyMethod, 1, "$mat.blend.transparency.method", 0, 0);

    float transparencyAlpha = source->alpha;
    result->AddProperty(&transparencyAlpha, 1, "$mat.blend.transparency.alpha", 0, 0);

    float transparencySpecular = source->spectra;
    result->AddProperty(&transparencySpecular, 1, "$mat.blend.transparency.specular", 0, 0);

    float transparencyFresnel = source->fresnel_tra;
    result->AddProperty(&transparencyFresnel, 1, "$mat.blend.transparency.fresnel", 0, 0);

    float transparencyBlend = source->fresnel_tra_i;
    result->AddProperty(&transparencyBlend, 1, "$mat.blend.transparency.blend", 0, 0);

    float transparencyIor = source->ang;
    result->AddProperty(&transparencyIor, 1, "$mat.blend.transparency.ior", 0, 0);

    float transparencyFilter = source->filter;
    result->AddProperty(&transparencyFilter, 1, "$mat.blend.transparency.filter", 0, 0);

    float transparencyFalloff = source->tx_falloff;
    result->AddProperty(&transparencyFalloff, 1, "$mat.blend.transparency.falloff", 0, 0);

    float transparencyLimit = source->tx_limit;
    result->AddProperty(&transparencyLimit, 1, "$mat.blend.transparency.limit", 0, 0);

    int transparencyDepth = source->ray_depth_tra;
    result->AddProperty(&transparencyDepth, 1, "$mat.blend.transparency.depth", 0, 0);

    float transparencyGlossAmount = source->gloss_tra;
    result->AddProperty(&transparencyGlossAmount, 1, "$mat.blend.transparency.glossAmount", 0, 0);

    float transparencyGlossThreshold = source->adapt_thresh_tra;
    result->AddProperty(&transparencyGlossThreshold, 1, "$mat.blend.transparency.glossThreshold", 0, 0);

    int transparencyGlossSamples = source->samp_gloss_tra;
    result->AddProperty(&transparencyGlossSamples, 1, "$mat.blend.transparency.glossSamples", 0, 0);

    int mirrorUse = source->mode & MA_RAYMIRROR ? 1 : 0;
    result->AddProperty(&mirrorUse, 1, "$mat.blend.mirror.use", 0, 0);

    float mirrorReflectivity = source->ray_mirror;
    result->AddProperty(&mirrorReflectivity, 1, "$mat.blend.mirror.reflectivity", 0, 0);

    aiColor3D mirrorColor(source->mirr, source->mirg, source->mirb);
    result->AddProperty(&mirrorColor, 1, "$mat.blend.mirror.color", 0, 0);

    float mirrorFresnel = source->fresnel_mir;
    result->AddProperty(&mirrorFresnel, 1, "$mat.blend.mirror.fresnel", 0, 0);

    float mirrorBlend = source->fresnel_mir_i;
    result->AddProperty(&mirrorBlend, 1, "$mat.blend.mirror.blend", 0, 0);

    int mirrorDepth = source->ray_depth;
    result->AddProperty(&mirrorDepth, 1, "$mat.blend.mirror.depth", 0, 0);

    float mirrorMaxDist = source->dist_mir;
    result->AddProperty(&mirrorMaxDist, 1, "$mat.blend.mirror.maxDist", 0, 0);

    int mirrorFadeTo = source->fadeto_mir;
    result->AddProperty(&mirrorFadeTo, 1, "$mat.blend.mirror.fadeTo", 0, 0);

    float mirrorGlossAmount = source->gloss_mir;
    result->AddProperty(&mirrorGlossAmount, 1, "$mat.blend.mirror.glossAmount", 0, 0);

    float mirrorGlossThreshold = source->adapt_thresh_mir;
    result->AddProperty(&mirrorGlossThreshold, 1, "$mat.blend.mirror.glossThreshold", 0, 0);

    int mirrorGlossSamples = source->samp_gloss_mir;
    result->AddProperty(&mirrorGlossSamples, 1, "$mat.blend.mirror.glossSamples", 0, 0);

    float mirrorGlossAnisotropic = source->aniso_gloss_mir;
    result->AddProperty(&mirrorGlossAnisotropic, 1, "$mat.blend.mirror.glossAnisotropic", 0, 0);
}

/** Collects MA names referenced via "mat"/"ma"/"material" ID-pointer fields of the dumped non-MA IDs. */
static void BlendCollectMaterialRefs(const rapidjson::Value &v, bool underMatKey, std::set<std::string> &out) {
    if (v.IsString()) {
        if (underMatKey) {
            out.insert(v.GetString());
        }
    } else if (v.IsArray()) {
        for (const rapidjson::Value &e : v.GetArray()) {
            BlendCollectMaterialRefs(e, underMatKey, out);
        }
    } else if (v.IsObject()) {
        for (auto m = v.MemberBegin(); m != v.MemberEnd(); ++m) {
            const std::string k = m->name.GetString();
            BlendCollectMaterialRefs(m->value, k == "mat" || k == "ma" || k == "material", out);
        }
    }
}

/**
 * Materials referenced by other dumped IDs (e.g. MetaBall.mat, Object/Mesh mat slots) but not
 * imported as aiMaterial: emit the same material sidecar (shader network, engine properties) keyed
 * by the MA identity, independent of mesh/tessellation. Imported and unreferenced MAs are skipped.
 */
static void BlendBuildReferencedMaterials(ConversionData &conv) {
    std::set<std::string> refs;
    if (conv.blendSceneDna.IsObject() && conv.blendSceneDna.HasMember("ids")) {
        const rapidjson::Value &ids = conv.blendSceneDna["ids"];
        for (auto code = ids.MemberBegin(); code != ids.MemberEnd(); ++code) {
            if (std::string(code->name.GetString()) != "MA") {
                BlendCollectMaterialRefs(code->value, false, refs);
            }
        }
    }
    if (refs.empty()) {
        return;
    }
    using namespace Assimp::Blender;
    const auto it = conv.db.dna.indices.find("Material");
    if (it == conv.db.dna.indices.end()) {
        return;
    }
    const Structure &ss = conv.db.dna.structures[it->second];
    DNA::FactoryPair builders = conv.db.dna.GetBlobToStructureConverter(ss, conv.db);
    if (!builders.first || !builders.second) {
        return;
    }
    rapidjson::Document arr;
    arr.SetArray();
    auto &a = arr.GetAllocator();
    for (const FileBlockHead &bl : conv.db.entries) {
        if (bl.id != "MA" || bl.dna_index != it->second) {
            continue;
        }
        std::shared_ptr<Material> mat;
        conv.db.cache(mat).get(ss, mat, bl.address, 0);
        if (!mat) {
            const auto pold = conv.db.reader->GetCurrentPos();
            const Pointer prevScope = conv.db.active_id_scope;
            conv.db.reader->SetCurrentPos(bl.start);
            conv.db.active_id_scope = bl.address;
            std::shared_ptr<ElemBase> base = (ss.*builders.first)();
            mat = std::static_pointer_cast<Material>(base);
            conv.db.cache(mat).set(ss, mat, bl.address, 0);
            (ss.*builders.second)(base, conv.db);
            BlendElemBindConvertedHull(*base, ss.name.c_str(), ss.name.c_str());
            conv.db.active_id_scope = prevScope;
            conv.db.reader->SetCurrentPos(pold);
        }
        if (!mat || refs.count(mat->id.name + 2) == 0 ||
                std::find(conv.materials_raw.begin(), conv.materials_raw.end(), mat) != conv.materials_raw.end()) {
            continue;
        }
        const BlendNodeGraph *graph = mat->nodetree ? &BlendGraphCacheGet(conv, *mat->nodetree) : nullptr;
        const BlendShaderFlat flat = graph != nullptr ?
                                             BlendFlattenMaterialNodes(*mat, *graph, &conv.db) :
                                             BlendFlattenMaterialNodes(*mat);
        std::vector<BlendMapInventoryEntry> inventory;
        if (graph != nullptr) {
            BlendCollectTexImageInventory(*graph, *graph, inventory);
        }
        rapidjson::Document body = BlendBuildMaterialSidecarJson(*mat, flat, conv, inventory, graph);
        rapidjson::Value e(rapidjson::kObjectType);
        BlendJsonAddStringN(e, a, "name", mat->id.name + 2, MaxNameLen - 2);
        BlendJsonAddBool(e, a, "useNodes", mat->nodetree != nullptr);
        BlendJsonAddCopied(e, a, "sidecar", body);
        arr.PushBack(e, a);
    }
    conv.blendSceneRefMaterials = std::move(arr);
}

void BlenderImporter::BuildMaterials(ConversionData &conv_data) {
    conv_data.materials->reserve(conv_data.materials_raw.size());
    conv_data.materialSidecarJson.reserve(conv_data.materials_raw.size());

    BuildDefaultMaterial(conv_data);

    for (size_t matRawIndex = 0; matRawIndex < conv_data.materials_raw.size(); ++matRawIndex) {
        const std::shared_ptr<Material> &mat = conv_data.materials_raw[matRawIndex];
        // Sparse mesh->mat slots can push empty shared_ptrs; skip them.
        if (!mat) {
            continue;
        }

        // reset per material global counters
        for (size_t i = 0; i < sizeof(conv_data.next_texture) / sizeof(conv_data.next_texture[0]); ++i) {
            conv_data.next_texture[i] = 0;
        }

        aiMaterial *mout = new aiMaterial();
        conv_data.materials->push_back(mout);

        // set material name
        aiString name;
        name.Set(mat->id.name + 2, MaxNameLen - 2); // skip over the name prefix 'MA'
        mout->AddProperty(&name, AI_MATKEY_NAME);

        // MA_BL_CULL_BACKFACE (1 << 2) authored in Material::blend_flag: culling on = single sided.
        if (mat->hasBlendFlag) {
            const int twoSided = (mat->blend_flag & (1 << 2)) ? 0 : 1;
            mout->AddProperty(&twoSided, 1, AI_MATKEY_TWOSIDED);
        }

        // Assimp DefaultMaterial policy (ScenePreprocessor): name + diffuse 0.6 only.
        // Do not invent $mat.blend.* / Ka / Ks / procedural $tex.file for this placeholder.
        if (BlendCStrEq(mat->id.name + 2, AI_DEFAULT_MATERIAL_NAME, MaxNameLen - 2)) {
            aiColor3D clr(0.6f, 0.6f, 0.6f);
            mout->AddProperty(&clr, 1, AI_MATKEY_COLOR_DIFFUSE);
            conv_data.materialSidecarJson.emplace_back();
            continue;
        }

        // C6: flatten + inventory + shader network share one cached BlendNodeGraph.
        const BlendNodeGraph *materialGraphPtr = nullptr;
        if (mat->nodetree) {
            materialGraphPtr = &BlendGraphCacheGet(conv_data, *mat->nodetree);
        }
        const BlendShaderFlat flat = materialGraphPtr != nullptr ?
                                             BlendFlattenMaterialNodes(*mat, *materialGraphPtr, &conv_data.db) :
                                             BlendFlattenMaterialNodes(*mat);
        if (flat.ok) {
            BlendApplyFlatToMaterial(mout, flat, conv_data, static_cast<unsigned>(matRawIndex));
        } else {
            // basic material colors (Blender Internal / no flattenable nodes)
            aiColor3D col(mat->r, mat->g, mat->b);
            if (mat->r || mat->g || mat->b) {

                // Usually, zero diffuse color means no diffuse color at all in the equation.
                // So we omit this member to express this intent.
                mout->AddProperty(&col, 1, AI_MATKEY_COLOR_DIFFUSE);

                if (mat->emit) {
                    aiColor3D emit_col(mat->emit * mat->r, mat->emit * mat->g, mat->emit * mat->b);
                    mout->AddProperty(&emit_col, 1, AI_MATKEY_COLOR_EMISSIVE);
                }
            }

            col = aiColor3D(mat->specr, mat->specg, mat->specb);
            mout->AddProperty(&col, 1, AI_MATKEY_COLOR_SPECULAR);

            // is hardness/shininess set?
            if (mat->har) {
                const float har = mat->har;
                mout->AddProperty(&har, 1, AI_MATKEY_SHININESS);
            }

            // Modern DNA metallic/roughness on Material itself (EEVEE) when no nodes.
            if (mat->metallic > 0.f) {
                mout->AddProperty(&mat->metallic, 1, AI_MATKEY_METALLIC_FACTOR);
            }
            if (mat->roughness > 0.f) {
                mout->AddProperty(&mat->roughness, 1, AI_MATKEY_ROUGHNESS_FACTOR);
            }
        }

        aiColor3D col = aiColor3D(mat->ambr, mat->ambg, mat->ambb);
        mout->AddProperty(&col, 1, AI_MATKEY_COLOR_AMBIENT);

        // is mirror enabled?
        if (mat->mode & MA_RAYMIRROR) {
            const float ray_mirror = mat->ray_mirror;
            mout->AddProperty(&ray_mirror, 1, AI_MATKEY_REFLECTIVITY);
        }

        col = aiColor3D(mat->mirr, mat->mirg, mat->mirb);
        mout->AddProperty(&col, 1, AI_MATKEY_COLOR_REFLECTIVE);

        for (size_t i = 0; i < sizeof(mat->mtex) / sizeof(mat->mtex[0]); ++i) {
            if (!mat->mtex[i]) {
                continue;
            }

            ResolveTexture(mout, mat.get(), mat->mtex[i].get(), conv_data, static_cast<int>(i));
        }

        // Grease Pencil materials: DNA Material.gp_style -> fill/stroke Images (often packed).
        if (mat->gp_style) {
            const unsigned matIndex = static_cast<unsigned>(matRawIndex);
            BlendTexMap gpMap;
            if (mat->gp_style->ima) {
                gpMap.img = mat->gp_style->ima.get();
                BlendAttachNodeImage(mout, gpMap, aiTextureType_BASE_COLOR, conv_data, matIndex, "baseColor");
                BlendAttachNodeImage(mout, gpMap, aiTextureType_DIFFUSE, conv_data, matIndex, "baseColor");
            }
            if (mat->gp_style->sima) {
                gpMap.img = mat->gp_style->sima.get();
                BlendAttachNodeImage(mout, gpMap, aiTextureType_DIFFUSE, conv_data, matIndex);
            }
        }

        AddBlendParams(mout, mat.get());

        // DNA Material.blend_method / alpha_threshold → glTF-shaped Presence Host already reads.
        // No invent: omit when SDNA field absent; never set mode from "tex has alpha".
        if (mat->hasBlendMethod) {
            // DNA eMaterial_BlendMethod: SOLID=0, CLIP=3, HASHED=4, BLEND=5.
            const char *dnaName = nullptr;
            const char *gltfMode = nullptr;
            switch (static_cast<unsigned char>(mat->blend_method)) {
            case 0: // MA_BM_SOLID
                dnaName = "OPAQUE";
                gltfMode = "OPAQUE";
                break;
            case 3: // MA_BM_CLIP
                dnaName = "CLIP";
                gltfMode = "MASK";
                break;
            case 4: // MA_BM_HASHED
                dnaName = "HASHED";
                gltfMode = "BLEND";
                break;
            case 5: // MA_BM_BLEND
                dnaName = "BLEND";
                gltfMode = "BLEND";
                break;
            default:
                break;
            }
            if (dnaName != nullptr) {
                const aiString blendMethod(dnaName);
                mout->AddProperty(&blendMethod, "$mat.blend.blendMethod", 0, 0);
            }
            if (gltfMode != nullptr) {
                const aiString alphaMode(gltfMode);
                mout->AddProperty(&alphaMode, AI_MATKEY_GLTF_ALPHAMODE);
            }
            if (gltfMode != nullptr && BlendCStrEq(gltfMode, "MASK") && mat->hasAlphaThreshold) {
                mout->AddProperty(&mat->alpha_threshold, 1, AI_MATKEY_GLTF_ALPHACUTOFF);
            }
        }

        std::vector<BlendMapInventoryEntry> inventory;
        if (materialGraphPtr != nullptr) {
            BlendCollectTexImageInventory(*materialGraphPtr, *materialGraphPtr, inventory);
            // Linked inventory maps -> typed $tex.* + usage meta; drop when fully typed.
            BlendEmitInventoryTypedMaps(mout, flat, inventory, conv_data,
                    static_cast<unsigned>(matRawIndex), *materialGraphPtr);
        }
        conv_data.materialSidecarJson.push_back(
                BlendBuildMaterialSidecarJson(*mat, flat, conv_data, inventory, materialGraphPtr));
        // Typed Presence gate for HostEval (mirrors bag eval / hostProcedural).
        if (materialGraphPtr != nullptr) {
            BlendEmitShaderNetworkHostEvalMatKeys(mout, *materialGraphPtr);
        }
        if (flat.hasVolumeColor || flat.hasVolumeDensity || flat.hasVolumeDensityDefault ||
                flat.hasVolumeDensityLinked || flat.hasVolumeDensityAttribute || flat.hasVolumeAnisotropy ||
                flat.hasVolumeAbsorptionColor || flat.hasVolumeEmissionColor ||
                flat.hasVolumeEmissionStrength) {
            if (conv_data.materialHasPrincipledVolume.size() < conv_data.materials_raw.size()) {
                conv_data.materialHasPrincipledVolume.resize(conv_data.materials_raw.size(), 0);
            }
            const unsigned mi = static_cast<unsigned>(conv_data.materials->size() - 1u);
            if (mi < conv_data.materialHasPrincipledVolume.size()) {
                conv_data.materialHasPrincipledVolume[mi] = 1;
            }
            rapidjson::Document vj = BlendJsonNewObject();
            auto &va = vj.GetAllocator();
            BlendJsonAddUint(vj, va, "materialIndex", mi);
            BlendJsonAddStringN(vj, va, "name", mat->id.name + 2, MaxNameLen - 2);
            BlendJsonAddString(vj, va, "source", "Principled Volume");
            if (flat.hasVolumeDensity) {
                BlendJsonAddDouble(vj, va, "density", flat.volumeDensity);
            }
            if (flat.hasVolumeDensityLinked) {
                BlendJsonAddBool(vj, va, "densityLinked", true);
            }
            if (flat.hasVolumeDensityDefault) {
                BlendJsonAddDouble(vj, va, "densityDefault", flat.volumeDensityDefault);
            }
            if (flat.hasVolumeColor) {
                BlendJsonAddFloat4(vj, va, "color", flat.volumeColor[0], flat.volumeColor[1],
                        flat.volumeColor[2], flat.volumeColor[3]);
            }
            if (flat.hasVolumeDensityAttribute) {
                BlendJsonAddString(vj, va, "densityAttribute", flat.volumeDensityAttribute);
            }
            if (flat.hasVolumeAnisotropy) {
                BlendJsonAddDouble(vj, va, "anisotropy", flat.volumeAnisotropy);
            }
            if (flat.hasVolumeAbsorptionColor) {
                BlendJsonAddFloat4(vj, va, "absorptionColor", flat.volumeAbsorptionColor[0],
                        flat.volumeAbsorptionColor[1], flat.volumeAbsorptionColor[2],
                        flat.volumeAbsorptionColor[3]);
            }
            if (flat.hasVolumeEmissionStrength) {
                BlendJsonAddDouble(vj, va, "emissionStrength", flat.volumeEmissionStrength);
            }
            if (flat.hasVolumeEmissionColor) {
                BlendJsonAddFloat4(vj, va, "emissionColor", flat.volumeEmissionColor[0],
                        flat.volumeEmissionColor[1], flat.volumeEmissionColor[2],
                        flat.volumeEmissionColor[3]);
            }
            conv_data.volumeJsonEntries.push_back(std::move(vj));
        }
        if (mat->nodetree && !flat.ok) {
            conv_data.skippedCategories.push_back("BLEND_shader_nodegraph");
        }
    }
}

// ------------------------------------------------------------------------------------------------
void BlenderImporter::CheckActualType(const ElemBase *dt, const char *check) {
    ai_assert(dt);
    if (!BlendElemConvertedHullIs(*dt, check)) {
        const char *have = dt->converted_hull != nullptr ? dt->converted_hull : dt->dna_type;
        ThrowException("Expected object at ", std::hex, dt, " converted hull `", check,
                "`, but have `", have ? have : "?", "` instead");
    }
}

// ------------------------------------------------------------------------------------------------
void BlenderImporter::NotSupportedObjectType(const Object *obj, const char *type) {
    LogWarn("Object `", obj->id.name, "` - type is unsupported: `", type, "`, skipping");
}

namespace {

/** Effective material for a face slot: OBJECT vs DATA link from DNA matbits/colbits. */
std::shared_ptr<Material> BlendEffectiveSlotMaterial(const Object *obj, const Mesh *mesh, int slot,
        const char **outLink) {
    if (outLink != nullptr) {
        *outLink = nullptr;
    }
    if (slot < 0 || mesh == nullptr) {
        return nullptr;
    }
    bool objectLink = false;
    bool linkKnown = false;
    if (obj != nullptr && obj->hasMatbits && static_cast<size_t>(slot) < obj->matbits.size()) {
        objectLink = (obj->matbits[static_cast<size_t>(slot)] != 0);
        linkKnown = true;
    } else if (obj != nullptr && obj->hasColbits) {
        objectLink = (obj->colbits & static_cast<short>(1 << slot)) != 0;
        linkKnown = true;
    }
    if (outLink != nullptr && linkKnown) {
        *outLink = objectLink ? "OBJECT" : "DATA";
    }
    if (linkKnown && objectLink) {
        if (obj != nullptr && static_cast<size_t>(slot) < obj->mat.size()) {
            return obj->mat[static_cast<size_t>(slot)];
        }
        return nullptr;
    }
    // DATA link, or unresolved link: prefer Mesh.mat then Object.mat (no invent of link label).
    if (static_cast<size_t>(slot) < mesh->mat.size() && mesh->mat[static_cast<size_t>(slot)]) {
        return mesh->mat[static_cast<size_t>(slot)];
    }
    if (obj != nullptr && static_cast<size_t>(slot) < obj->mat.size()) {
        return obj->mat[static_cast<size_t>(slot)];
    }
    return nullptr;
}

} // namespace

// ------------------------------------------------------------------------------------------------
void BlenderImporter::ConvertMesh(const Scene & /*in*/, const Object *obj, const Mesh *mesh,
        ConversionData &conv_data, TempArray<std::vector, aiMesh> &temp) {
    // TODO: Resolve various problems with BMesh triangulation before re-enabling.
    //       See issues #400, #373, #318  #315 and #132.
#if defined(TODO_FIX_BMESH_CONVERSION)
    BlenderBMeshConverter BMeshConverter(mesh);
    if (BMeshConverter.ContainsBMesh()) {
        mesh = BMeshConverter.TriangulateBMesh();
    }
#endif

    typedef std::pair<const int, size_t> MyPair;
    if ((!mesh->totface && !mesh->totloop) || !mesh->totvert) {
        return;
    }

    // some sanity checks
    if (static_cast<size_t>(mesh->totface) > mesh->mface.size()) {
        ThrowException("Number of faces is larger than the corresponding array");
    }

    // Classic *mvert/*mloop may be empty depending on Blender file version:
    // CustomData generic attrs (~2.90-4.x) or AttributeStorage (~4.5+/5.x).
    bool hydratedGeometry = false;
    if (static_cast<size_t>(mesh->totvert) > mesh->mvert.size() ||
            (mesh->totloop > 0 && static_cast<size_t>(mesh->totloop) > mesh->mloop.size()) ||
            (mesh->totpoly > 0 && static_cast<size_t>(mesh->totpoly) > mesh->mpoly.size())) {
        Mesh *mutableMesh = const_cast<Mesh *>(mesh);
        if (!HydrateMeshGeometry(*mutableMesh, conv_data.db)) {
            LogWarn("mesh '", mesh->id.name + 2,
                    "' has no classic arrays and geometry hydrate failed "
                    "(file_version=",
                    conv_data.db.blender_file_version,
                    " totvert=", mesh->totvert, " mvert=", mesh->mvert.size(),
                    " totloop=", mesh->totloop, " mloop=", mesh->mloop.size(), ")");
            return;
        }
        hydratedGeometry = true;
        LogInfo("hydrated mesh '", mesh->id.name + 2,
                "' (file_version=", conv_data.db.blender_file_version,
                " verts=", mesh->mvert.size(),
                " loops=", mesh->mloop.size(), " polys=", mesh->mpoly.size(), ")");
    }
    {
        Mesh *mutableMesh = const_cast<Mesh *>(mesh);
        Assimp::Blender::BlendHydrateMeshDeformVerts(*mutableMesh);
    }
    if (static_cast<size_t>(mesh->totvert) > mesh->mvert.size() ||
            (mesh->totloop > 0 && static_cast<size_t>(mesh->totloop) > mesh->mloop.size()) ||
            (mesh->totpoly > 0 && static_cast<size_t>(mesh->totpoly) > mesh->mpoly.size())) {
        return;
    }

    const auto vertIndexInRange = [mesh](int idx) -> bool {
        return idx >= 0 && idx < mesh->totvert && static_cast<size_t>(idx) < mesh->mvert.size();
    };
    const auto polyLoopsInRange = [mesh](const MPoly &poly) -> bool {
        if (poly.loopstart < 0 || poly.totloop < 0) {
            return false;
        }
        const size_t start = static_cast<size_t>(poly.loopstart);
        const size_t n = static_cast<size_t>(poly.totloop);
        return start <= mesh->mloop.size() && n <= mesh->mloop.size() - start;
    };

    // collect per-submesh numbers
    std::map<int, size_t> per_mat;
    std::map<int, size_t> per_mat_verts;
    for (int i = 0; i < mesh->totface; ++i) {

        const MFace &mf = mesh->mface[i];
        if (!vertIndexInRange(mf.v1) || !vertIndexInRange(mf.v2) || !vertIndexInRange(mf.v3) ||
                (mf.v4 != 0 && !vertIndexInRange(mf.v4))) {
            ThrowException("Vertex index out of range");
        }
        per_mat[mf.mat_nr]++;
        per_mat_verts[mf.mat_nr] += mf.v4 ? 4 : 3;
    }

    for (int i = 0; i < mesh->totpoly; ++i) {
        const MPoly &mp = mesh->mpoly[i];
        if (!polyLoopsInRange(mp)) {
            ThrowException("Polygon loop range is out of bounds");
        }
        per_mat[mp.mat_nr]++;
        per_mat_verts[mp.mat_nr] += static_cast<size_t>(mp.totloop);
    }

    // ... and allocate the corresponding meshes
    const size_t old = temp->size();
    temp->reserve(temp->size() + per_mat.size());

    // Presence dump: object → mesh → slot → material (Outliner-comparable).
    {
        const char *objName = (obj != nullptr && obj->id.name[0] != '\0') ? (obj->id.name + 2) : "";
        const char *meshName = mesh->id.name[0] != '\0' ? (mesh->id.name + 2) : "";
        int totSlot = 0;
        for (const auto &it : per_mat) {
            if (it.first + 1 > totSlot) {
                totSlot = it.first + 1;
            }
        }
        if (obj != nullptr && obj->totcol > totSlot) {
            totSlot = obj->totcol;
        }
        if (static_cast<int>(mesh->mat.size()) > totSlot) {
            totSlot = static_cast<int>(mesh->mat.size());
        }
        const char *dominantLink = nullptr;
        for (int s = 0; s < totSlot; ++s) {
            const char *linkLabel = nullptr;
            BlendEffectiveSlotMaterial(obj, mesh, s, &linkLabel);
            if (linkLabel != nullptr) {
                dominantLink = linkLabel;
                break;
            }
        }
        std::ostringstream head;
        head << "matSlots object='" << objName << "' mesh='" << meshName
             << "' totSlot=" << totSlot;
        if (dominantLink != nullptr) {
            head << " link=" << dominantLink;
        }
        LogInfo(head.str());
        for (const auto &it : per_mat) {
            const char *linkLabel = nullptr;
            std::shared_ptr<Material> mat = BlendEffectiveSlotMaterial(obj, mesh, it.first, &linkLabel);
            const char *matName = (mat && mat->id.name[0] != '\0') ? (mat->id.name + 2) : "";
            std::ostringstream line;
            line << "  slot[" << it.first << "] mat='" << matName << "' faceCount=" << it.second;
            if (linkLabel != nullptr) {
                line << " link=" << linkLabel;
            }
            LogInfo(line.str());
        }
    }

    std::map<size_t, size_t> mat_num_to_mesh_idx;
    // Per sub-mesh: Assimp vertex order -> DNA totvert index (UV-split duplicates share iDna).
    std::vector<std::vector<int32_t>> srcVertLocal;
    srcVertLocal.resize(temp->size()); // preserve prior meshes' slots; new ones push below
    for (MyPair &it : per_mat) {

        mat_num_to_mesh_idx[it.first] = temp->size();
        temp->push_back(new aiMesh());
        srcVertLocal.resize(temp->size());
        srcVertLocal.back().reserve(per_mat_verts[it.first]);

        aiMesh *out = temp->back();
        out->mVertices = new aiVector3D[per_mat_verts[it.first]];
        out->mNormals = new aiVector3D[per_mat_verts[it.first]];

        // out->mNumFaces = 0
        // out->mNumVertices = 0
        out->mFaces = new aiFace[it.second]();

        // all sub-meshes created from this mesh are named equally. this allows
        // curious users to recover the original adjacency.
        out->mName.Set(mesh->id.name + 2, MaxNameLen - 2);
        // skip over the name prefix 'ME'

        // Effective material: Object.matbits/colbits select OBJECT vs DATA slot.
        {
            const char *linkLabel = nullptr;
            std::shared_ptr<Material> mat = BlendEffectiveSlotMaterial(obj, mesh, it.first, &linkLabel);
            if (!mat && it.first >= 0) {
                // A slot inside the DNA material array whose pointer is null is an authored
                // empty slot; only an index beyond the array is an unresolved reference.
                const size_t slotIdx = static_cast<size_t>(it.first);
                const bool authoredEmpty = slotIdx < mesh->mat.size() ||
                                           (obj != nullptr && slotIdx < obj->mat.size());
                if (authoredEmpty) {
                    LogInfo("mesh '", mesh->id.name + 2, "' material slot ", it.first,
                            " is empty (no material assigned); using default");
                } else {
                    LogWarn("mesh '", mesh->id.name + 2, "' material slot ", it.first,
                            " unresolved; using default");
                }
            }
            if (!mat) {
                out->mMaterialIndex = static_cast<unsigned int>(-1);
            } else {
                const std::deque<std::shared_ptr<Material>>::iterator has = std::find(
                        conv_data.materials_raw.begin(),
                        conv_data.materials_raw.end(), mat);

                if (has != conv_data.materials_raw.end()) {
                    out->mMaterialIndex = static_cast<unsigned int>(std::distance(conv_data.materials_raw.begin(), has));
                } else {
                    out->mMaterialIndex = static_cast<unsigned int>(conv_data.materials_raw.size());
                    conv_data.materials_raw.push_back(mat);
                }
            }
            (void)linkLabel;
        }
    }

    for (int i = 0; i < mesh->totface; ++i) {

        const MFace &mf = mesh->mface[i];

        aiMesh *const out = temp[mat_num_to_mesh_idx[mf.mat_nr]];
        aiFace &f = out->mFaces[out->mNumFaces++];

        f.mIndices = new unsigned int[f.mNumIndices = mf.v4 ? 4 : 3];
        aiVector3D *vo = out->mVertices + out->mNumVertices;
        aiVector3D *vn = out->mNormals + out->mNumVertices;

        // XXX we can't fold this easily, because we are restricted
        // to the member names from the BLEND file (v1,v2,v3,v4)
        // which are assigned by the genblenddna.py script and
        // cannot be changed without breaking the entire
        // import process.

        std::vector<int32_t> &srcVert = srcVertLocal[mat_num_to_mesh_idx[mf.mat_nr]];
        if (!vertIndexInRange(mf.v1)) {
            ThrowException("Vertex index v1 out of range");
        }
        const MVert *v = &mesh->mvert[mf.v1];
        vo->x = v->co[0];
        vo->y = v->co[1];
        vo->z = v->co[2];
        vn->x = v->no[0];
        vn->y = v->no[1];
        vn->z = v->no[2];
        srcVert.push_back(mf.v1);
        f.mIndices[0] = out->mNumVertices++;
        ++vo;
        ++vn;

        //  if (f.mNumIndices >= 2) {
        if (!vertIndexInRange(mf.v2)) {
            ThrowException("Vertex index v2 out of range");
        }
        v = &mesh->mvert[mf.v2];
        vo->x = v->co[0];
        vo->y = v->co[1];
        vo->z = v->co[2];
        vn->x = v->no[0];
        vn->y = v->no[1];
        vn->z = v->no[2];
        srcVert.push_back(mf.v2);
        f.mIndices[1] = out->mNumVertices++;
        ++vo;
        ++vn;

        if (!vertIndexInRange(mf.v3)) {
            ThrowException("Vertex index v3 out of range");
        }
        //  if (f.mNumIndices >= 3) {
        v = &mesh->mvert[mf.v3];
        vo->x = v->co[0];
        vo->y = v->co[1];
        vo->z = v->co[2];
        vn->x = v->no[0];
        vn->y = v->no[1];
        vn->z = v->no[2];
        srcVert.push_back(mf.v3);
        f.mIndices[2] = out->mNumVertices++;
        ++vo;
        ++vn;

        if (mf.v4 != 0 && !vertIndexInRange(mf.v4)) {
            ThrowException("Vertex index v4 out of range");
        }
        //  if (f.mNumIndices >= 4) {
        if (mf.v4) {
            v = &mesh->mvert[mf.v4];
            vo->x = v->co[0];
            vo->y = v->co[1];
            vo->z = v->co[2];
            vn->x = v->no[0];
            vn->y = v->no[1];
            vn->z = v->no[2];
            srcVert.push_back(static_cast<int32_t>(mf.v4));
            f.mIndices[3] = out->mNumVertices++;
            ++vo;
            ++vn;

            out->mPrimitiveTypes |= aiPrimitiveType_POLYGON;
        } else
            out->mPrimitiveTypes |= aiPrimitiveType_TRIANGLE;

        //  }
        //  }
        //  }
    }

    for (int i = 0; i < mesh->totpoly; ++i) {

        const MPoly &mf = mesh->mpoly[i];
        if (!polyLoopsInRange(mf)) {
            ThrowException("Polygon loop range is out of bounds");
        }

        aiMesh *const out = temp[mat_num_to_mesh_idx[mf.mat_nr]];
        ConversionData::MeshPolySource &polySource = conv_data.meshPolySources[out];
        polySource.mesh = mesh;
        polySource.polys.push_back(i);
        aiFace &f = out->mFaces[out->mNumFaces++];

        f.mIndices = new unsigned int[f.mNumIndices = static_cast<unsigned int>(mf.totloop)];
        aiVector3D *vo = out->mVertices + out->mNumVertices;
        aiVector3D *vn = out->mNormals + out->mNumVertices;

        // XXX we can't fold this easily, because we are restricted
        // to the member names from the BLEND file (v1,v2,v3,v4)
        // which are assigned by the genblenddna.py script and
        // cannot be changed without breaking the entire
        // import process.
        for (int j = 0; j < mf.totloop; ++j) {
            const MLoop &loop = mesh->mloop[mf.loopstart + j];

            if (loop.v < 0 || loop.v >= mesh->totvert) {
                LogWarn("mesh '", mesh->id.name + 2,
                        "' has out-of-range corner vertex index; skipping mesh");
                while (temp->size() > old) {
                    delete temp->back();
                    temp->pop_back();
                }
                return;
            }

            const MVert &v = mesh->mvert[loop.v];

            vo->x = v.co[0];
            vo->y = v.co[1];
            vo->z = v.co[2];
            vn->x = v.no[0];
            vn->y = v.no[1];
            vn->z = v.no[2];
            srcVertLocal[mat_num_to_mesh_idx[mf.mat_nr]].push_back(loop.v);
            f.mIndices[j] = out->mNumVertices++;

            ++vo;
            ++vn;
        }
        if (mf.totloop == 3) {
            out->mPrimitiveTypes |= aiPrimitiveType_TRIANGLE;
        } else {
            out->mPrimitiveTypes |= aiPrimitiveType_POLYGON;
        }
    }

    // Blender 3.6+ stores no MVert.no (hydrated meshes none either; MVert.no is only a placeholder). No authored
    // normals -> no aiMesh::mNormals; the Host can run Assimp's GenNormals post-process.
    const Structure *mvertDna = conv_data.db.dna.Get("MVert");
    const bool mvertHasNormals = mvertDna != nullptr && mvertDna->Get("no") != nullptr;
    if ((hydratedGeometry || !mvertHasNormals) && mesh->totface == 0 && mesh->totpoly > 0) {
        for (size_t mi = old; mi < temp->size(); ++mi) {
            delete[] temp[mi]->mNormals;
            temp[mi]->mNormals = nullptr;
        }
    }

    // Named UV maps: CustomData CD_MLOOPUV / CD_PROP_FLOAT2 + AttributeStorage.
    std::vector<BlendUVLayer> uvLayers;
    CollectMeshUVLayers(*mesh, conv_data.db, uvLayers, AI_MAX_NUMBER_OF_TEXTURECOORDS);

    // collect texture coordinates, they're stored in a separate per-face buffer
    if (mesh->mtface || !uvLayers.empty() || !mesh->mloopuv.empty()) {
        if (mesh->totface > 0 && mesh->totface > static_cast<int>(mesh->mtface.size()) && mesh->mtface.size() > 0) {
            ThrowException("Number of UV faces is larger than the corresponding UV face array (#1)");
        }
        // If only mtface (no loop UVs), allocate a single channel.
        const unsigned int numUV = !uvLayers.empty() ? static_cast<unsigned int>(uvLayers.size()) : 1u;
        for (std::vector<aiMesh *>::iterator it = temp->begin() + old; it != temp->end(); ++it) {
            ai_assert(0 != (*it)->mNumVertices);
            ai_assert(0 != (*it)->mNumFaces);
            for (unsigned int u = 0; u < numUV; ++u) {
                (*it)->mTextureCoords[u] = new aiVector3D[(*it)->mNumVertices];
                (*it)->mNumUVComponents[u] = 2;
                if (u < uvLayers.size() && !uvLayers[u].name.empty()) {
                    (*it)->SetTextureCoordsName(u, aiString(uvLayers[u].name));
                }
            }
            (*it)->mNumFaces = (*it)->mNumVertices = 0;
        }

        for (int i = 0; i < mesh->totface; ++i) {
            if (mesh->mtface.empty()) {
                break;
            }
            const MTFace *v = &mesh->mtface[i];

            aiMesh *const out = temp[mat_num_to_mesh_idx[mesh->mface[i].mat_nr]];
            const aiFace &f = out->mFaces[out->mNumFaces++];

            aiVector3D *vo = &out->mTextureCoords[0][out->mNumVertices];
            for (unsigned int j = 0; j < f.mNumIndices; ++j, ++vo, ++out->mNumVertices) {
                vo->x = v->uv[j][0];
                vo->y = v->uv[j][1];
            }
        }

        for (int i = 0; i < mesh->totpoly; ++i) {
            const MPoly &v = mesh->mpoly[i];
            if (!polyLoopsInRange(v)) {
                ThrowException("Polygon loop range is out of bounds");
            }
            aiMesh *const out = temp[mat_num_to_mesh_idx[v.mat_nr]];
            const aiFace &f = out->mFaces[out->mNumFaces++];

            if (!uvLayers.empty()) {
                for (unsigned int u = 0; u < numUV; ++u) {
                    aiVector3D *vo = &out->mTextureCoords[u][out->mNumVertices];
                    const BlendUVLayer &layer = uvLayers[u];
                    for (unsigned int j = 0; j < f.mNumIndices; ++j, ++vo) {
                        const size_t li = static_cast<size_t>(v.loopstart) + static_cast<size_t>(j);
                        if (li * 2 + 1 >= layer.uv.size()) {
                            ThrowException("UV loop index is out of bounds");
                        }
                        vo->x = layer.uv[li * 2 + 0];
                        vo->y = layer.uv[li * 2 + 1];
                        vo->z = 0.f;
                    }
                }
                out->mNumVertices += f.mNumIndices;
            } else if (!mesh->mloopuv.empty()) {
                aiVector3D *vo = &out->mTextureCoords[0][out->mNumVertices];
                for (unsigned int j = 0; j < f.mNumIndices; ++j, ++vo, ++out->mNumVertices) {
                    const size_t li = static_cast<size_t>(v.loopstart) + static_cast<size_t>(j);
                    if (li >= mesh->mloopuv.size()) {
                        ThrowException("UV loop index is out of bounds");
                    }
                    const MLoopUV &uv = mesh->mloopuv[li];
                    vo->x = uv.uv[0];
                    vo->y = uv.uv[1];
                }
            } else {
                // mtface-only path already advanced counters in the totface loop;
                // poly without UV data: keep vertex index alignment with positions.
                out->mNumVertices += f.mNumIndices;
            }
        }
    }

    // collect texture coordinates, old-style (marked as deprecated in current blender sources)
    if (mesh->tface) {
        if (mesh->totface > static_cast<int>(mesh->tface.size())) {
            ThrowException("Number of faces is larger than the corresponding UV face array (#2)");
        }
        for (std::vector<aiMesh *>::iterator it = temp->begin() + old; it != temp->end(); ++it) {
            ai_assert(0 != (*it)->mNumVertices);
            ai_assert(0 != (*it)->mNumFaces);

            (*it)->mTextureCoords[0] = new aiVector3D[(*it)->mNumVertices];
            (*it)->mNumFaces = (*it)->mNumVertices = 0;
        }

        for (int i = 0; i < mesh->totface; ++i) {
            const TFace *v = &mesh->tface[i];

            aiMesh *const out = temp[mat_num_to_mesh_idx[mesh->mface[i].mat_nr]];
            const aiFace &f = out->mFaces[out->mNumFaces++];

            aiVector3D *vo = &out->mTextureCoords[0][out->mNumVertices];
            for (unsigned int j = 0; j < f.mNumIndices; ++j, ++vo, ++out->mNumVertices) {
                vo->x = v->uv[j][0];
                vo->y = v->uv[j][1];
            }
        }
    }

    // collect vertex colors, stored separately as well
    if (mesh->mcol || mesh->mloopcol) {
        if (mesh->totface > static_cast<int>((mesh->mcol.size() / 4))) {
            ThrowException("Number of faces is larger than the corresponding color face array");
        }
        for (std::vector<aiMesh *>::iterator it = temp->begin() + old; it != temp->end(); ++it) {
            ai_assert(0 != (*it)->mNumVertices);
            ai_assert(0 != (*it)->mNumFaces);

            (*it)->mColors[0] = new aiColor4D[(*it)->mNumVertices];
            (*it)->mNumFaces = (*it)->mNumVertices = 0;
        }

        for (int i = 0; i < mesh->totface; ++i) {

            aiMesh *const out = temp[mat_num_to_mesh_idx[mesh->mface[i].mat_nr]];
            const aiFace &f = out->mFaces[out->mNumFaces++];

            aiColor4D *vo = &out->mColors[0][out->mNumVertices];
            for (unsigned int n = 0; n < f.mNumIndices; ++n, ++vo, ++out->mNumVertices) {
                const MCol *col = &mesh->mcol[(i << 2) + n];

                vo->r = col->r;
                vo->g = col->g;
                vo->b = col->b;
                vo->a = col->a;
            }
            for (unsigned int n = f.mNumIndices; n < 4; ++n)
                ;
        }

        for (int i = 0; i < mesh->totpoly; ++i) {
            const MPoly &v = mesh->mpoly[i];
            if (!polyLoopsInRange(v)) {
                ThrowException("Polygon loop range is out of bounds");
            }
            aiMesh *const out = temp[mat_num_to_mesh_idx[v.mat_nr]];
            const aiFace &f = out->mFaces[out->mNumFaces++];

            aiColor4D *vo = &out->mColors[0][out->mNumVertices];
            const ai_real scaleZeroToOne = 1.f / 255.f;
            for (unsigned int j = 0; j < f.mNumIndices; ++j, ++vo, ++out->mNumVertices) {
                const size_t li = static_cast<size_t>(v.loopstart) + static_cast<size_t>(j);
                if (li >= mesh->mloopcol.size()) {
                    ThrowException("Color loop index is out of bounds");
                }
                const MLoopCol &col = mesh->mloopcol[li];
                vo->r = ai_real(col.r) * scaleZeroToOne;
                vo->g = ai_real(col.g) * scaleZeroToOne;
                vo->b = ai_real(col.b) * scaleZeroToOne;
                vo->a = ai_real(col.a) * scaleZeroToOne;
            }
        }
    }

    // Generic color attributes (Blender 3.2+): typed aiMesh::mColors sets, corner or point domain.
    if (!(mesh->mcol || mesh->mloopcol) && mesh->totface == 0 && mesh->totpoly > 0) {
        std::vector<BlendColorLayer> colorLayers;
        CollectMeshColorLayers(*mesh, conv_data.db, colorLayers);
        if (!colorLayers.empty()) {
            std::map<aiMesh *, unsigned int> colorCursor;
            for (size_t mi = old; mi < temp->size(); ++mi) {
                for (size_t c = 0; c < colorLayers.size(); ++c) {
                    temp[mi]->mColors[c] = new aiColor4D[temp[mi]->mNumVertices];
                }
            }
            for (int i = 0; i < mesh->totpoly; ++i) {
                const MPoly &mp = mesh->mpoly[static_cast<size_t>(i)];
                aiMesh *const out = temp[mat_num_to_mesh_idx[mp.mat_nr]];
                for (int j = 0; j < mp.totloop; ++j) {
                    const size_t li = static_cast<size_t>(mp.loopstart + j);
                    const size_t vi = static_cast<size_t>(mesh->mloop[li].v);
                    const unsigned int oi = colorCursor[out]++;
                    for (size_t c = 0; c < colorLayers.size(); ++c) {
                        const BlendColorLayer &L = colorLayers[c];
                        const float *p = &L.rgba[(L.corner ? li : vi) * 4];
                        out->mColors[c][oi] = aiColor4D(p[0], p[1], p[2], p[3]);
                    }
                }
            }
        }
    }

    // Legacy MFace meshes (pre-2.8): faceSmooth (MFace.flag ME_SMOOTH), cornerEdge (MEdge matching the
    // corner's v[k]->v[k+1] pair) and sharpEdge (MEdge.flag ME_SHARP) in aiFace / aiMesh vertex order.
    if (mesh->totface > 0 && static_cast<size_t>(mesh->totface) <= mesh->mface.size()) {
        const bool haveEdges = mesh->totedge > 0 && static_cast<size_t>(mesh->totedge) <= mesh->medge.size();
        std::unordered_map<uint64_t, uint32_t> edgeOf;
        const auto edgeKey = [](int a, int b) {
            const uint32_t lo = static_cast<uint32_t>(std::min(a, b)), hi = static_cast<uint32_t>(std::max(a, b));
            return (static_cast<uint64_t>(lo) << 32) | hi;
        };
        if (haveEdges) {
            for (int e = 0; e < mesh->totedge; ++e) {
                edgeOf.emplace(edgeKey(mesh->medge[static_cast<size_t>(e)].v1, mesh->medge[static_cast<size_t>(e)].v2), static_cast<uint32_t>(e));
            }
        }
        std::map<aiMesh *, std::vector<uint8_t>> fsBuf, seBuf;
        std::map<aiMesh *, std::vector<uint32_t>> ceBuf;
        std::map<aiMesh *, std::vector<float>> ecBuf;
        for (int i = 0; i < mesh->totface; ++i) {
            const MFace &mf = mesh->mface[static_cast<size_t>(i)];
            aiMesh *const out = temp[mat_num_to_mesh_idx[mf.mat_nr]];
            fsBuf[out].push_back((mf.flag & 1) ? 1 : 0);
            const int vs[4] = { mf.v1, mf.v2, mf.v3, mf.v4 };
            const int n = mf.v4 ? 4 : 3;
            for (int k = 0; haveEdges && k < n; ++k) {
                const auto it = edgeOf.find(edgeKey(vs[k], vs[(k + 1) % n]));
                const bool found = it != edgeOf.end();
                ceBuf[out].push_back(found ? it->second : 0xFFFFFFFFu);
                seBuf[out].push_back(found && (mesh->medge[it->second].flag & (1 << 9)) ? 1 : 0);
                if (found && conv_data.db.blender_file_version < 300) {
                    ecBuf[out].push_back(
                            static_cast<float>(static_cast<unsigned char>(mesh->medge[it->second].crease)) / 255.f);
                }
            }
        }
        const auto pushBuf = [&](aiMesh *m, const char *name, aiSidecarComponentType ct, const void *data, size_t bytes, size_t elems) {
            ConversionData::MeshExtraBuffer buf;
            buf.name = name;
            buf.numComponents = 1;
            buf.componentType = static_cast<unsigned>(ct);
            buf.bytes.resize(bytes);
            std::memcpy(buf.bytes.data(), data, bytes);
            buf.numElements = static_cast<unsigned>(elems);
            conv_data.meshExtraBuffers[m].push_back(std::move(buf));
        };
        for (auto &kv : fsBuf) {
            pushBuf(kv.first, "faceSmooth", aiSidecarComponentType_UnsignedByte, kv.second.data(), kv.second.size(), kv.second.size());
        }
        for (auto &kv : ceBuf) {
            pushBuf(kv.first, "cornerEdge", aiSidecarComponentType_UnsignedInt, kv.second.data(), kv.second.size() * sizeof(uint32_t), kv.second.size());
        }
        for (auto &kv : seBuf) {
            pushBuf(kv.first, "sharpEdge", aiSidecarComponentType_UnsignedByte, kv.second.data(), kv.second.size(), kv.second.size());
        }
        if (haveEdges && conv_data.db.blender_file_version < 300) {
            for (auto &kv : ecBuf) {
                if (kv.first != nullptr && kv.second.size() == kv.first->mNumVertices) {
                    pushBuf(kv.first, "loopEdgeCrease", aiSidecarComponentType_Float, kv.second.data(),
                            kv.second.size() * sizeof(float), kv.second.size());
                }
            }
        }
    }

    // Authored sharp_edge / custom loop normals as raw per-corner sidecar buffers (aiMesh vertex order = DNA loop order).
    // Not evaluated: custom normals stay Blender's short2 corner-space data.
    if (mesh->totface == 0 && mesh->totpoly > 0 && !mesh->mloop.empty()) {
        // Authored per-face smooth flag (aiFace order = DNA polygon order per material split) and corner->edge map.
        BlendMeshSubdivAttrs sa;
        if (ReadMeshSubdivAttrs(*mesh, conv_data.db, sa)) {
            std::map<aiMesh *, std::vector<uint8_t>> fsBuf;
            std::map<aiMesh *, std::vector<uint32_t>> ceBuf;
            std::map<aiMesh *, std::vector<float>> ecBuf, vcBuf;
            for (int i = 0; i < mesh->totpoly; ++i) {
                const MPoly &mp = mesh->mpoly[static_cast<size_t>(i)];
                aiMesh *const out = temp[mat_num_to_mesh_idx[mp.mat_nr]];
                if (sa.faceSmoothKnown && static_cast<size_t>(i) < sa.faceSmooth.size()) {
                    fsBuf[out].push_back(sa.faceSmooth[static_cast<size_t>(i)] ? 1 : 0);
                }
                for (int j = 0; j < mp.totloop && sa.cornerEdgeKnown; ++j) {
                    const size_t li = static_cast<size_t>(mp.loopstart + j);
                    ceBuf[out].push_back(li < sa.cornerEdge.size() ? static_cast<uint32_t>(sa.cornerEdge[li]) : 0u);
                }
                if (sa.edgeCreaseKnown && sa.cornerEdgeKnown) {
                    for (int j = 0; j < mp.totloop; ++j) {
                        const size_t li = static_cast<size_t>(mp.loopstart + j);
                        const int e = (li < sa.cornerEdge.size()) ? sa.cornerEdge[li] : -1;
                        if (e < 0 || static_cast<size_t>(e) >= sa.edgeCrease.size()) {
                            continue;
                        }
                        ecBuf[out].push_back(sa.edgeCrease[static_cast<size_t>(e)]);
                    }
                }
                if (sa.vertCreaseKnown) {
                    for (int j = 0; j < mp.totloop; ++j) {
                        const size_t li = static_cast<size_t>(mp.loopstart + j);
                        const int v = (li < mesh->mloop.size()) ? mesh->mloop[li].v : -1;
                        if (v < 0 || static_cast<size_t>(v) >= sa.vertCrease.size()) {
                            continue;
                        }
                        vcBuf[out].push_back(sa.vertCrease[static_cast<size_t>(v)]);
                    }
                }
            }
            for (auto &kv : fsBuf) {
                ConversionData::MeshExtraBuffer buf;
                buf.name = "faceSmooth";
                buf.numComponents = 1;
                buf.componentType = static_cast<unsigned>(aiSidecarComponentType_UnsignedByte);
                buf.bytes.assign(kv.second.begin(), kv.second.end());
                buf.numElements = static_cast<unsigned>(kv.second.size());
                conv_data.meshExtraBuffers[kv.first].push_back(std::move(buf));
            }
            for (auto &kv : ceBuf) {
                ConversionData::MeshExtraBuffer buf;
                buf.name = "cornerEdge";
                buf.numComponents = 1;
                buf.componentType = static_cast<unsigned>(aiSidecarComponentType_UnsignedInt);
                buf.bytes.resize(kv.second.size() * sizeof(uint32_t));
                std::memcpy(buf.bytes.data(), kv.second.data(), buf.bytes.size());
                buf.numElements = static_cast<unsigned>(kv.second.size());
                conv_data.meshExtraBuffers[kv.first].push_back(std::move(buf));
            }
            auto pushCrease = [&](std::map<aiMesh *, std::vector<float>> &src, const char *name) {
                for (auto &kv : src) {
                    if (kv.first == nullptr || kv.second.size() != kv.first->mNumVertices) {
                        continue;
                    }
                    ConversionData::MeshExtraBuffer buf;
                    buf.name = name;
                    buf.numComponents = 1;
                    buf.componentType = static_cast<unsigned>(aiSidecarComponentType_Float);
                    buf.bytes.resize(kv.second.size() * sizeof(float));
                    std::memcpy(buf.bytes.data(), kv.second.data(), buf.bytes.size());
                    buf.numElements = static_cast<unsigned>(kv.second.size());
                    conv_data.meshExtraBuffers[kv.first].push_back(std::move(buf));
                }
            };
            pushCrease(ecBuf, "loopEdgeCrease");
            pushCrease(vcBuf, "loopVertexCrease");
        }
        BlendMeshNormalAttrs na;
        if (ReadMeshNormalAttrs(*mesh, conv_data.db, na)) {
            std::map<aiMesh *, std::vector<int16_t>> cnBuf;
            std::map<aiMesh *, std::vector<uint8_t>> seBuf;
            for (int i = 0; i < mesh->totpoly; ++i) {
                const MPoly &mp = mesh->mpoly[static_cast<size_t>(i)];
                aiMesh *const out = temp[mat_num_to_mesh_idx[mp.mat_nr]];
                for (int j = 0; j < mp.totloop; ++j) {
                    const size_t li = static_cast<size_t>(mp.loopstart + j);
                    if (na.customNormalKnown) {
                        cnBuf[out].push_back(na.customNormal[li * 2]);
                        cnBuf[out].push_back(na.customNormal[li * 2 + 1]);
                    }
                    if (na.sharpEdgeKnown) {
                        const int e = mesh->mloop[li].e;
                        seBuf[out].push_back(e >= 0 && e < mesh->totedge ? na.sharpEdge[static_cast<size_t>(e)] : 0);
                    }
                }
            }
            auto push = [&](aiMesh *m, const char *name, unsigned comps, aiSidecarComponentType ct, const void *data, size_t bytes) {
                ConversionData::MeshExtraBuffer buf;
                buf.name = name;
                buf.numComponents = comps;
                buf.componentType = static_cast<unsigned>(ct);
                buf.bytes.resize(bytes);
                std::memcpy(buf.bytes.data(), data, bytes);
                buf.numElements = static_cast<unsigned>(m->mNumVertices);
                conv_data.meshExtraBuffers[m].push_back(std::move(buf));
            };
            for (auto &kv : cnBuf) {
                push(kv.first, "customLoopNormal", 2, aiSidecarComponentType_Short, kv.second.data(), kv.second.size() * sizeof(int16_t));
            }
            for (auto &kv : seBuf) {
                push(kv.first, "sharpEdge", 1, aiSidecarComponentType_UnsignedByte, kv.second.data(), kv.second.size());
            }
        }
    }

    // S1: stash CustomData layer inventory + DNA srcVert map for mesh sidecars.
    {
        rapidjson::Document layers = BuildBlendCustomDataLayersJson(mesh);
        if (conv_data.meshSidecarJson.size() < temp->size()) {
            conv_data.meshSidecarJson.resize(temp->size());
        }
        if (conv_data.meshSrcVertDna.size() < temp->size()) {
            conv_data.meshSrcVertDna.resize(temp->size());
        }
        for (size_t mi = old; mi < temp->size(); ++mi) {
            const aiMesh *am = temp[mi];
            const std::vector<int32_t> &sv = srcVertLocal[mi];
            rapidjson::Document json;
            json.CopyFrom(layers, json.GetAllocator());
            auto &a = json.GetAllocator();
            if (!json.IsObject()) {
                json.SetObject();
                BlendJsonAddInt(json, a, "schemaVersion", 1);
                rapidjson::Value source(rapidjson::kObjectType);
                BlendJsonAddString(source, a, "format", "blend");
                BlendJsonAddMember(json, a, "source", std::move(source));
            }
            {
                // R3 / 0al42: corner topology is already unique (one aiMesh vertex per DNA
                // loop) so sharp_edge fans are Host-ready via sharpEdge + cornerEdge +
                // faceSmooth buffers. CD_CUSTOMLOOPNORMAL short2 stays raw; Host decodes
                // with Blender lnor space (or Assimp GenNormals when absent).
                rapidjson::Value nrm(rapidjson::kObjectType);
                BlendJsonAddBool(nrm, a, "cornerUnique", true);
                BlendJsonAddString(nrm, a, "sharpEdgeFanSplit", "corner_unique");
                if (mesh->hasFlag) {
                    BlendJsonAddInt(nrm, a, "meshFlag", mesh->flag);
                    BlendJsonAddBool(nrm, a, "autoSmoothLegacy", (mesh->flag & (1 << 5)) != 0);
                }
                if (mesh->hasSmoothresh) {
                    BlendJsonAddDouble(nrm, a, "smoothresh", mesh->smoothreshF);
                    BlendJsonAddString(nrm, a, "smoothreshUnit", mesh->smoothreshIsDegrees ? "deg" : "rad");
                }
                BlendMeshNormalAttrs naProbe;
                if (ReadMeshNormalAttrs(*mesh, conv_data.db, naProbe) && naProbe.customNormalKnown) {
                    BlendJsonAddBool(nrm, a, "customLoopNormalPresent", true);
                    BlendJsonAddString(nrm, a, "customLoopNormalFormat", "short2_lnor_space");
                    BlendJsonAddString(nrm, a, "hostEval", "decode_lnor_space_v1");
                }
                BlendJsonAddMember(json, a, "BLEND_normals", std::move(nrm));
            }
            if (!sv.empty() && am != nullptr && sv.size() == static_cast<size_t>(am->mNumVertices)) {
                rapidjson::Value srcVert(rapidjson::kObjectType);
                BlendJsonAddString(srcVert, a, "buffer", "srcVert");
                BlendJsonAddUint(srcVert, a, "count", static_cast<unsigned>(sv.size()));
                BlendJsonAddInt(srcVert, a, "totvert", mesh->totvert);
                BlendJsonAddString(srcVert, a, "componentType", "unsignedInt");
                BlendJsonAddString(srcVert, a, "positionsSpace", "meshLocal");
                BlendJsonAddMember(json, a, "BLEND_srcVert", std::move(srcVert));
                conv_data.meshSrcVertDna[mi] = sv;
            } else if (am != nullptr && am->mNumVertices > 0) {
                rapidjson::Value srcVert(rapidjson::kObjectType);
                BlendJsonAddBool(srcVert, a, "arraysResolved", false);
                BlendJsonAddMember(json, a, "BLEND_srcVert", std::move(srcVert));
                conv_data.skippedCategories.push_back(
                        std::string("BLEND_srcVert_unresolved:") + (mesh->id.name + 2));
            }
            {
                const char *linkLabel = nullptr;
                int slot = -1;
                for (const auto &kv : mat_num_to_mesh_idx) {
                    if (kv.second == mi) {
                        slot = static_cast<int>(kv.first);
                        break;
                    }
                }
                std::shared_ptr<Material> smat =
                        (slot >= 0) ? BlendEffectiveSlotMaterial(obj, mesh, slot, &linkLabel) : nullptr;
                rapidjson::Value mats(rapidjson::kObjectType);
                if (obj != nullptr && obj->id.name[0] != '\0') {
                    BlendJsonAddStringN(mats, a, "objectName", obj->id.name + 2, MaxNameLen - 2);
                }
                if (mesh->id.name[0] != '\0') {
                    BlendJsonAddStringN(mats, a, "meshDataName", mesh->id.name + 2, MaxNameLen - 2);
                }
                if (linkLabel != nullptr) {
                    BlendJsonAddString(mats, a, "matSlotLink", linkLabel);
                }
                if (slot >= 0) {
                    BlendJsonAddInt(mats, a, "slot", slot);
                }
                if (smat && smat->id.name[0] != '\0') {
                    BlendJsonAddStringN(mats, a, "mat", smat->id.name + 2, MaxNameLen - 2);
                }
                auto faceIt = per_mat.find(slot);
                if (faceIt != per_mat.end()) {
                    BlendJsonAddInt(mats, a, "faceCount", faceIt->second);
                }
                BlendJsonAddMember(json, a, "BLEND_mesh_materials", std::move(mats));
            }
            conv_data.meshSidecarJson[mi] = std::move(json);
        }
    }

    // 0al78: authored deform names/weights on every mesh sidecar (DNA vert index).
    if (mesh != nullptr) {
        for (size_t mi = old; mi < temp->size(); ++mi) {
            aiMesh *sub = temp[mi];
            if (sub == nullptr) {
                continue;
            }
            Assimp::Blender::BlendEmitMeshDeformSidecar(sub, obj, *mesh, conv_data);
        }
    }

    // Typed skinning / shape keys. MeshCache MDD is Host-only (srcVert + cachePath).
    if (obj != nullptr) {
        for (size_t mi = old; mi < temp->size(); ++mi) {
            aiMesh *sub = temp[mi];
            if (sub == nullptr) {
                continue;
            }
            std::vector<int> map;
            if (mi < conv_data.meshSrcVertDna.size()) {
                map.assign(conv_data.meshSrcVertDna[mi].begin(), conv_data.meshSrcVertDna[mi].end());
            }
            Assimp::Blender::BlendAttachMeshBones(sub, *obj, *mesh, conv_data, map);
            if (map.empty()) {
                continue;
            }
            Assimp::Blender::BlendAttachShapeKeyTargets(sub, obj, *mesh, map, conv_data);
        }
    }

    return;
}

/**
 * Film DNA Presence on the Camera Object's aiNode (aiCamera has no lens/sensor fields).
 * Keys: $cam.blend.type|lens|sensor_x|sensor_y|ortho_scale|shift_x|shift_y|sensor_fit - emit only when DNA > 0 / typed.
 */
static void BlendEmitCameraFilmNodeMetadata(aiNode *node, const Assimp::Blender::Camera *cam) {
    using namespace Assimp::Blender;
    if (node == nullptr || cam == nullptr) {
        return;
    }
    auto ensure = [&]() {
        if (node->mMetaData == nullptr) {
            node->mMetaData = new aiMetadata();
        }
    };
    if (cam->type == Camera::Type_ORTHO) {
        ensure();
        node->mMetaData->Add("$cam.blend.type", aiString("ORTHO"));
    } else if (cam->type == Camera::Type_PERSP) {
        ensure();
        node->mMetaData->Add("$cam.blend.type", aiString("PERSP"));
    }
    if (cam->lens > 0.f) {
        ensure();
        node->mMetaData->Add("$cam.blend.lens", cam->lens);
    }
    if (cam->sensor_x > 0.f) {
        ensure();
        node->mMetaData->Add("$cam.blend.sensor_x", cam->sensor_x);
    }
    if (cam->sensor_y > 0.f) {
        ensure();
        node->mMetaData->Add("$cam.blend.sensor_y", cam->sensor_y);
    }
    if (cam->ortho_scale > 0.f) {
        ensure();
        node->mMetaData->Add("$cam.blend.ortho_scale", cam->ortho_scale);
    }
    if (cam->hasShift) {
        ensure();
        node->mMetaData->Add("$cam.blend.shift_x", cam->shiftx);
        node->mMetaData->Add("$cam.blend.shift_y", cam->shifty);
    }
    if (cam->hasSensorFit) {
        ensure();
        const char *fit = cam->sensor_fit == 1 ? "HORIZONTAL" : cam->sensor_fit == 2 ? "VERTICAL" :
                                                                                       "AUTO";
        node->mMetaData->Add("$cam.blend.sensor_fit", aiString(fit));
    }
}

// ------------------------------------------------------------------------------------------------
aiCamera *BlenderImporter::ConvertCamera(const Scene & /*in*/, const Object *obj, const Camera *cam, ConversionData &conv_data) {
    std::unique_ptr<aiCamera> out(new aiCamera());
    out->mName.Set(obj->id.name + 2, MaxNameLen - 2);
    out->mPosition = aiVector3D(0.f, 0.f, 0.f);
    out->mUp = aiVector3D(0.f, 1.f, 0.f);
    out->mLookAt = aiVector3D(0.f, 0.f, -1.f);
    // aiCamera ctor defaults stay unless DNA has a matching value (no Assimp
    // formulas). Film DNA (lens/sensor/ortho) has no aiCamera field -> Presence
    // on the Camera aiNode as mMetaData ($cam.blend.*), see ConvertNode.
    // Typed projection only where the authored DNA maps exactly: HORIZONTAL sensor fit makes lens/sensor_x
    // and ortho_scale independent of the render aspect. Other fits depend on the output aspect -> Presence only.
    if (cam->hasSensorFit && cam->sensor_fit == 1) {
        if (cam->type == Camera::Type_ORTHO) {
            if (cam->ortho_scale > 0.f) {
                out->mOrthographicWidth = cam->ortho_scale * 0.5f;
                out->mHorizontalFOV = 0.f;
            }
        } else if (cam->lens > 0.f && cam->sensor_x > 0.f) {
            out->mHorizontalFOV = 2.f * std::atan(cam->sensor_x / (2.f * cam->lens));
        }
    }
    if (cam->clipsta > 0.f) {
        out->mClipPlaneNear = cam->clipsta;
    }
    if (cam->clipend > cam->clipsta && cam->clipend > 0.f) {
        out->mClipPlaneFar = cam->clipend;
    }

    // C8 sidecar: DOF / focus-object bind (not an aiCamera field) — Presence only.
    const Object *focusObj = nullptr;
    bool dofEnabled = false;
    bool haveDofEnabled = false;
    float focusDistance = 0.f;
    bool hasFocusDistance = false;
    float apertureFstop = 0.f;
    bool hasFstop = false;
    int apertureBlades = 0;
    bool hasBlades = false;
    const char *dofSource = nullptr;

    // 0al70: DOF Presence from DNA present-set (no invent from >0 defaults alone).
    // 0al73: enabled follows DNA CameraDOFSettings.flag CAM_DOF_ENABLED; focus_object does not force it.
    if (cam->dof.focus_object || cam->dof.present.count("flag") != 0 ||
            cam->dof.present.count("focus_distance") != 0 || cam->dof.present.count("aperture_fstop") != 0 ||
            cam->dof.present.count("aperture_blades") != 0 || cam->dof.present.count("aperture_ratio") != 0 ||
            cam->dof.present.count("aperture_rotation") != 0 || cam->dof.present.count("focus_subtarget") != 0) {
        dofSource = "Camera.dof";
        if (cam->dof.present.count("flag") != 0) {
            haveDofEnabled = true;
            dofEnabled = (cam->dof.flag & CameraDOFSettings::Flag_Enabled) != 0;
        }
        if (cam->dof.focus_object) {
            focusObj = cam->dof.focus_object;
        }
        if (cam->dof.present.count("focus_distance") != 0) {
            focusDistance = cam->dof.focus_distance;
            hasFocusDistance = true;
        }
        if (cam->dof.present.count("aperture_fstop") != 0) {
            apertureFstop = cam->dof.aperture_fstop;
            hasFstop = true;
        }
        if (cam->dof.present.count("aperture_blades") != 0) {
            apertureBlades = cam->dof.aperture_blades;
            hasBlades = true;
        }
    }
    if (focusObj == nullptr && cam->dof_ob) {
        // Legacy *dof_ob (tiger.blend / pre-2.8).
        dofSource = "Camera.dof_ob";
        focusObj = cam->dof_ob.get();
        haveDofEnabled = true;
        dofEnabled = true;
    }
    const bool haveDofBag = (dofSource != nullptr) || dofEnabled || focusObj != nullptr;
    // gpu_dof only supplements when a DOF bag is already authored (dof / dof_ob / focus).
    // Do not emit from unused gpu_dof defaults alone (e.g. fstop=128 on non-DOF cams).
    if (haveDofBag) {
        if (cam->gpu_dof.focus_distance > 0.f || cam->gpu_dof.fstop > 0.f || cam->gpu_dof.num_blades > 0) {
            if (dofSource == nullptr) {
                dofSource = "Camera.gpu_dof";
            } else if (BlendCStrEq(dofSource, "Camera.dof_ob")) {
                // keep dof_ob as primary source; gpu_dof supplies numeric params
            }
            if (!hasFocusDistance && cam->gpu_dof.focus_distance > 0.f) {
                focusDistance = cam->gpu_dof.focus_distance;
                hasFocusDistance = true;
            }
            if (!hasFstop && cam->gpu_dof.fstop > 0.f) {
                apertureFstop = cam->gpu_dof.fstop;
                hasFstop = true;
            }
            if (!hasBlades && cam->gpu_dof.num_blades > 0) {
                apertureBlades = cam->gpu_dof.num_blades;
                hasBlades = true;
            }
        }
    }

    if (haveDofBag) {
        rapidjson::Document patch;
        patch.SetObject();
        auto &a = patch.GetAllocator();
        rapidjson::Value dof(rapidjson::kObjectType);
        if (dofSource != nullptr) {
            BlendJsonAddString(dof, a, "source", dofSource);
        }
        if (haveDofEnabled) {
            BlendJsonAddBool(dof, a, "enabled", dofEnabled);
        }
        if (focusObj != nullptr && focusObj->id.name[0] != '\0') {
            const char *fname = focusObj->id.name + 2;
            BlendJsonAddString(dof, a, "focusObject", fname);
            const char *ftype = "OTHER";
            if (focusObj->type == Object::Type_CAMERA) {
                ftype = "CAMERA";
            } else if (focusObj->type == Object::Type_EMPTY) {
                ftype = "EMPTY";
            }
            BlendJsonAddString(dof, a, "focusObjectType", ftype);
            // Empty display (how Host knows focus is a DOF target empty, not a cam).
            if (focusObj->type == Object::Type_EMPTY) {
                const char *disp = nullptr;
                switch (static_cast<unsigned char>(focusObj->empty_drawtype)) {
                case 1: disp = "ARROWS"; break;
                case 2: disp = "PLAIN_AXES"; break;
                case 3: disp = "CIRCLE"; break;
                case 4: disp = "SINGLE_ARROW"; break;
                case 5: disp = "CUBE"; break;
                case 6: disp = "SPHERE"; break;
                case 7: disp = "CONE"; break;
                case 8: disp = "IMAGE"; break;
                default: break;
                }
                if (disp != nullptr) {
                    BlendJsonAddString(dof, a, "emptyDisplayType", disp);
                }
                if (focusObj->empty_drawsize > 0.f) {
                    BlendJsonAddDouble(dof, a, "emptyDisplaySize", focusObj->empty_drawsize);
                }
            }
            // Collect focus object for TRS Action -> aiNodeAnim (e.g. focusAction).
            bool seen = false;
            for (const Object *fo : conv_data.camera_focus_objects) {
                if (fo == focusObj) {
                    seen = true;
                    break;
                }
            }
            if (!seen) {
                conv_data.camera_focus_objects.push_back(focusObj);
            }
        }
        if (hasFocusDistance) {
            BlendJsonAddDouble(dof, a, "focusDistance", focusDistance);
        }
        if (hasFstop) {
            BlendJsonAddDouble(dof, a, "apertureFstop", apertureFstop);
        }
        if (hasBlades) {
            BlendJsonAddInt(dof, a, "apertureBlades", apertureBlades);
        }
        // 0al70: remaining CameraDOFSettings DNA under dna{} (aperture_ratio/rotation/focus_subtarget…).
        {
            rapidjson::Value dna(rapidjson::kObjectType);
            BlendEmitCameraDOFSettings(dna, a, cam->dof);
            if (!dna.ObjectEmpty()) {
                BlendJsonAddMember(dof, a, "dna", std::move(dna));
            }
        }
        {
            rapidjson::Value k("BLEND_camera_dof", a);
            patch.AddMember(k, dof, a);
        }
        BlendJsonMergeExtraMap(conv_data.cameraSidecarExtras, out->mName.C_Str(), patch);
    }
    // 0al70: CameraStereoSettings Presence.
    if (cam->hasStereo && !cam->stereo.present.empty()) {
        rapidjson::Document patch;
        patch.SetObject();
        auto &a = patch.GetAllocator();
        rapidjson::Value stereo(rapidjson::kObjectType);
        BlendEmitCameraStereoSettings(stereo, a, cam->stereo);
        if (!stereo.ObjectEmpty()) {
            rapidjson::Value k("BLEND_camera_stereo", a);
            patch.AddMember(k, stereo, a);
            BlendJsonMergeExtraMap(conv_data.cameraSidecarExtras, out->mName.C_Str(), patch);
        }
    }
    // Camera.cycles / cycles_custom IDProps (e.g. aperture_size on pre-DNA DOF).
    BlendMergeEngineIdPropsOntoExtras(conv_data.cameraSidecarExtras, out->mName.C_Str(), cam->id.properties.get());

    return out.release();
}

// ------------------------------------------------------------------------------------------------
aiLight *BlenderImporter::ConvertLight(const Scene & /*in*/, const Object *obj, const Lamp *lamp, ConversionData &conv_data) {
    std::unique_ptr<aiLight> out(new aiLight());
    out->mName.Set(obj->id.name + 2, MaxNameLen - 2);
    BlendFillTypedAiLight(out.get(), lamp, conv_data.db);

    if (lamp->nodetree) {
        rapidjson::Document net = BlendBuildShaderNetworkJson(
                BlendGraphCacheGet(conv_data, *lamp->nodetree), BlendShaderNetRoot::Light, &conv_data.db, &conv_data);
        if (BlendJsonHasContent(net)) {
            rapidjson::Document patch;
            patch.SetObject();
            BlendJsonAddCopied(patch, patch.GetAllocator(), "BLEND_shader_network", net);
            BlendJsonMergeExtraMap(conv_data.lightSidecarExtras, out->mName.C_Str(), patch);
        }
    }
    // Lamp/Light.cycles IDProps (MIS / portal / cast_shadow / …).
    BlendMergeEngineIdPropsOntoExtras(conv_data.lightSidecarExtras, out->mName.C_Str(), lamp->id.properties.get());

    // 0al19: DNA Lamp/Light Presence + typed aiLight inventory on lights[].
    {
        rapidjson::Document patch;
        patch.SetObject();
        BlendEmitLampDnaToPatch(patch, lamp, out.get(), conv_data.db);
        if (!patch.ObjectEmpty()) {
            BlendJsonMergeExtraMap(conv_data.lightSidecarExtras, out->mName.C_Str(), patch);
        }
    }

    return out.release();
}

namespace {

// Minimal Blender-layout mat3/mat4 helpers (column-major, translation in mat[3]).
void BlendZeroM3(float m[3][3]) {
    for (unsigned int i = 0; i < 3; ++i) {
        for (unsigned int j = 0; j < 3; ++j) {
            m[i][j] = 0.f;
        }
    }
}

void BlendIdentityM4(float m[4][4]) {
    for (unsigned int i = 0; i < 4; ++i) {
        for (unsigned int j = 0; j < 4; ++j) {
            m[i][j] = (i == j) ? 1.f : 0.f;
        }
    }
}

void BlendMulM3(float r[3][3], const float a[3][3], const float b[3][3]) {
    float t[3][3];
    for (unsigned int i = 0; i < 3; ++i) {
        for (unsigned int j = 0; j < 3; ++j) {
            t[i][j] = a[0][j] * b[i][0] + a[1][j] * b[i][1] + a[2][j] * b[i][2];
        }
    }
    for (unsigned int i = 0; i < 3; ++i) {
        for (unsigned int j = 0; j < 3; ++j) {
            r[i][j] = t[i][j];
        }
    }
}

void BlendMulM4(float r[4][4], const float a[4][4], const float b[4][4]) {
    float t[4][4];
    for (unsigned int i = 0; i < 4; ++i) {
        for (unsigned int j = 0; j < 4; ++j) {
            t[i][j] = a[0][j] * b[i][0] + a[1][j] * b[i][1] + a[2][j] * b[i][2] + a[3][j] * b[i][3];
        }
    }
    for (unsigned int i = 0; i < 4; ++i) {
        for (unsigned int j = 0; j < 4; ++j) {
            r[i][j] = t[i][j];
        }
    }
}

void BlendSizeToMat3(float m[3][3], const float size[3]) {
    BlendZeroM3(m);
    m[0][0] = size[0];
    m[1][1] = size[1];
    m[2][2] = size[2];
}

void BlendQuatToMat3(float m[3][3], const float q[4]) {
    // Blender quat = (w, x, y, z). Write Blender column-major (m[col][row]) so
    // BlendCopyMat4ToAi's transpose yields Assimp row-major R (P1b: no Rx sign flip).
    const float w = q[0], x = q[1], y = q[2], z = q[3];
    const float n = std::sqrt(w * w + x * x + y * y + z * z);
    const float s = (n > 1e-20f) ? (2.f / (n * n)) : 0.f;
    const float xx = x * x * s, yy = y * y * s, zz = z * z * s;
    const float xy = x * y * s, xz = x * z * s, yz = y * z * s;
    const float wx = w * x * s, wy = w * y * s, wz = w * z * s;
    // Math R[row][col] then store as m[col][row].
    m[0][0] = 1.f - (yy + zz);
    m[1][0] = xy - wz;
    m[2][0] = xz + wy;
    m[0][1] = xy + wz;
    m[1][1] = 1.f - (xx + zz);
    m[2][1] = yz - wx;
    m[0][2] = xz - wy;
    m[1][2] = yz + wx;
    m[2][2] = 1.f - (xx + yy);
}

void BlendAxisAngleToMat3(float m[3][3], const float axis[3], float angle) {
    const float len = std::sqrt(axis[0] * axis[0] + axis[1] * axis[1] + axis[2] * axis[2]);
    float ax = axis[0], ay = axis[1], az = axis[2];
    if (len > 1e-20f) {
        ax /= len;
        ay /= len;
        az /= len;
    }
    const float c = std::cos(angle), s = std::sin(angle), t = 1.f - c;
    // Math R then store Blender column-major m[col][row].
    m[0][0] = t * ax * ax + c;
    m[1][0] = t * ax * ay - s * az;
    m[2][0] = t * ax * az + s * ay;
    m[0][1] = t * ax * ay + s * az;
    m[1][1] = t * ay * ay + c;
    m[2][1] = t * ay * az - s * ax;
    m[0][2] = t * ax * az - s * ay;
    m[1][2] = t * ay * az + s * ax;
    m[2][2] = t * az * az + c;
}

void BlendEulXYZToMat3(float m[3][3], const float eul[3]) {
    // XYZ intrinsic (Blender ROT_MODE_XYZ / default EUL). Other eul orders approximated as XYZ.
    // Matrices in Blender column-major (m[col][row]) for BlendMulM3 / BlendCopyMat4ToAi.
    float Rx[3][3], Ry[3][3], Rz[3][3], t[3][3];
    const float cx = std::cos(eul[0]), sx = std::sin(eul[0]);
    const float cy = std::cos(eul[1]), sy = std::sin(eul[1]);
    const float cz = std::cos(eul[2]), sz = std::sin(eul[2]);
    BlendZeroM3(Rx);
    Rx[0][0] = 1.f;
    Rx[1][1] = cx;
    Rx[2][1] = -sx;
    Rx[1][2] = sx;
    Rx[2][2] = cx;
    BlendZeroM3(Ry);
    Ry[0][0] = cy;
    Ry[2][0] = sy;
    Ry[1][1] = 1.f;
    Ry[0][2] = -sy;
    Ry[2][2] = cy;
    BlendZeroM3(Rz);
    Rz[0][0] = cz;
    Rz[1][0] = -sz;
    Rz[0][1] = sz;
    Rz[1][1] = cz;
    Rz[2][2] = 1.f;
    BlendMulM3(t, Ry, Rx);
    BlendMulM3(m, Rz, t);
}

/** BKE_object_to_mat4 subset: local object matrix from loc/rot/scale (+ deltas). */
void BlendObjectToMat4(const Object &ob, float r_mat[4][4]) {
    float smat[3][3], rmat[3][3], dmat[3][3], tmat[3][3];
    float size[3] = {
        ob.scale[0] * ob.dscale[0],
        ob.scale[1] * ob.dscale[1],
        ob.scale[2] * ob.dscale[2]
    };
    BlendSizeToMat3(smat, size);

    // rotmode: >0 euler, -1 axis-angle, 0 quaternion (DNA_action_types.h).
    if (ob.rotmode > 0) {
        BlendEulXYZToMat3(rmat, ob.rot);
        BlendEulXYZToMat3(dmat, ob.drot);
        BlendMulM3(rmat, dmat, rmat);
    } else if (ob.rotmode == -1) {
        BlendAxisAngleToMat3(rmat, ob.rotAxis, ob.rotAngle);
        BlendAxisAngleToMat3(dmat, ob.drotAxis, ob.drotAngle);
        BlendMulM3(rmat, dmat, rmat);
    } else {
        BlendQuatToMat3(rmat, ob.quat);
        BlendQuatToMat3(dmat, ob.dquat);
        BlendMulM3(rmat, dmat, rmat);
    }

    BlendMulM3(tmat, rmat, smat);
    BlendIdentityM4(r_mat);
    for (unsigned int i = 0; i < 3; ++i) {
        for (unsigned int j = 0; j < 3; ++j) {
            r_mat[i][j] = tmat[i][j];
        }
    }
    r_mat[3][0] = ob.loc[0] + ob.dloc[0];
    r_mat[3][1] = ob.loc[1] + ob.dloc[1];
    r_mat[3][2] = ob.loc[2] + ob.dloc[2];
}

void BlendCopyMat4ToAi(aiMatrix4x4 &out, const float m[4][4]) {
    // Blender m[col][row] -> Assimp row-major, same transpose as historic obmat path.
    out = aiMatrix4x4(
            m[0][0], m[1][0], m[2][0], m[3][0],
            m[0][1], m[1][1], m[2][1], m[3][1],
            m[0][2], m[1][2], m[2][2], m[3][2],
            m[0][3], m[1][3], m[2][3], m[3][3]);
}

} // namespace

namespace Assimp {
namespace Blender {
namespace {

bool BlendGetObjectWorldMatrix(const Object &obj, aiMatrix4x4 &world,
        std::set<const Object *> &visiting) {
    if (!visiting.insert(&obj).second) {
        return false;
    }
    if (!obj.has_world_matrix && obj.parsubstr[0] != '\0') {
        visiting.erase(&obj);
        return false;
    }

    if (obj.has_world_matrix) {
        BlendCopyMat4ToAi(world, obj.obmat);
    } else {
        float localRaw[4][4], adjustedRaw[4][4];
        BlendObjectToMat4(obj, localRaw);
        BlendMulM4(adjustedRaw, obj.parentinv, localRaw);
        aiMatrix4x4 local;
        BlendCopyMat4ToAi(local, adjustedRaw);
        if (obj.parent != nullptr) {
            aiMatrix4x4 parentWorld;
            if (!BlendGetObjectWorldMatrix(*obj.parent, parentWorld, visiting)) {
                visiting.erase(&obj);
                return false;
            }
            world = parentWorld * local;
        } else {
            world = local;
        }
    }

    visiting.erase(&obj);
    return true;
}

} // namespace

bool BlendGetObjectWorldMatrix(const Object &obj, aiMatrix4x4 &world) {
    std::set<const Object *> visiting;
    return BlendGetObjectWorldMatrix(obj, world, visiting);
}

} // namespace Blender
} // namespace Assimp

// ------------------------------------------------------------------------------------------------
namespace {

const char *BlendIdBody(const char *idName) {
    if (idName == nullptr || idName[0] == '\0') {
        return "";
    }
    if (idName[1] != '\0') {
        return idName + 2;
    }
    return idName;
}

void BlendCollectGroupObjects(const Group *g, std::vector<Object *> &out) {
    if (g == nullptr) {
        return;
    }
    BlendPtrVisit groups;
    for (std::shared_ptr<GroupObject> cur = std::dynamic_pointer_cast<GroupObject>(g->gobject); cur && groups.enter(cur.get()); cur = cur->next) {
        if (BlendCastObject(cur->ob) != nullptr) {
            out.push_back(cur->ob);
        }
    }
}

void BlendStealConversionProducts(ConversionData &host, ConversionData &lib) {
    const size_t hostMeshCountBefore = host.meshes->size();
    const size_t libMeshCount = lib.meshes->size();
    const size_t libMatCount = lib.materials->size();

    // DNA Material* parallel to built aiMaterials (BuildMaterials skips null raw only).
    std::vector<const Material *> dnaForBuilt;
    dnaForBuilt.reserve(lib.materials_raw.size());
    for (const std::shared_ptr<Material> &mr : lib.materials_raw) {
        if (!mr) {
            continue;
        }
        dnaForBuilt.push_back(mr.get());
    }

    std::vector<unsigned> matRemap(libMatCount, 0);
    const bool canDnaShare = (dnaForBuilt.size() == libMatCount);
    if (lib.materialSidecarJson.size() < libMatCount) {
        lib.materialSidecarJson.resize(libMatCount);
    }

    if (!canDnaShare) {
        // Sparse/unexpected BuildMaterials layout — keep legacy offset remap (no invent merge).
        const unsigned matPending = static_cast<unsigned>(host.linkedBuiltMaterials.size());
        for (size_t i = 0; i < libMatCount; ++i) {
            matRemap[i] = matPending + static_cast<unsigned>(i);
            host.linkedBuiltMaterials.push_back(lib.materials.get()[i]);
            host.linkedMaterialSidecarJson.push_back(std::move(lib.materialSidecarJson[i]));
        }
        lib.materials.dismiss();
        lib.materialSidecarJson.clear();
    } else {
        for (size_t i = 0; i < libMatCount; ++i) {
            aiMaterial *mat = lib.materials.get()[i];
            const Material *dna = dnaForBuilt[i];
            const auto hit = host.linkedMaterialDnaIndex.find(dna);
            if (hit != host.linkedMaterialDnaIndex.end()) {
                matRemap[i] = hit->second;
                delete mat;
                continue;
            }
            matRemap[i] = static_cast<unsigned>(host.linkedBuiltMaterials.size());
            host.linkedMaterialDnaIndex.emplace(dna, matRemap[i]);
            host.linkedBuiltMaterials.push_back(mat);
            host.linkedMaterialSidecarJson.push_back(std::move(lib.materialSidecarJson[i]));
        }
        lib.materials.dismiss();
        lib.materialSidecarJson.clear();
    }

    for (aiMesh *mesh : lib.meshes.get()) {
        if (mesh != nullptr && mesh->mMaterialIndex != static_cast<unsigned int>(-1)) {
            if (mesh->mMaterialIndex < matRemap.size()) {
                mesh->mMaterialIndex = matRemap[mesh->mMaterialIndex];
            }
        }
        if (mesh != nullptr) {
            host.linkedMeshes.insert(mesh);
        }
        host.meshes->push_back(mesh);
    }
    lib.meshes.dismiss();
    // Keep mesh sidecar bags parallel to stolen meshes (Presence).
    if (host.meshSidecarJson.size() < hostMeshCountBefore) {
        host.meshSidecarJson.resize(hostMeshCountBefore);
    }
    if (host.meshSrcVertDna.size() < hostMeshCountBefore) {
        host.meshSrcVertDna.resize(hostMeshCountBefore);
    }
    if (lib.meshSidecarJson.size() < libMeshCount) {
        lib.meshSidecarJson.resize(libMeshCount);
    }
    if (lib.meshSrcVertDna.size() < libMeshCount) {
        lib.meshSrcVertDna.resize(libMeshCount);
    }
    host.meshSidecarJson.insert(host.meshSidecarJson.end(),
            std::make_move_iterator(lib.meshSidecarJson.begin()),
            std::make_move_iterator(lib.meshSidecarJson.end()));
    lib.meshSidecarJson.clear();
    host.meshSrcVertDna.insert(host.meshSrcVertDna.end(),
            std::make_move_iterator(lib.meshSrcVertDna.begin()),
            std::make_move_iterator(lib.meshSrcVertDna.end()));
    lib.meshSrcVertDna.clear();
    for (aiTexture *tex : lib.textures.get()) {
        host.textures->push_back(tex);
    }
    lib.textures.dismiss();
    for (aiLight *light : lib.lights.get()) {
        host.lights->push_back(light);
    }
    lib.lights.dismiss();
    for (aiCamera *cam : lib.cameras.get()) {
        host.cameras->push_back(cam);
    }
    lib.cameras.dismiss();
}

/** Instance EMPTY Presence for Group/Collection dupli (DNA names only). */
void BlendEmitDupliInstancePresence(aiNode *node, const Object *obj, std::vector<aiNode *> &extraKids) {
    if (node == nullptr || obj == nullptr) {
        return;
    }
    const Collection *collection = obj->instance_collection.get();
    const Group *group = obj->dup_group.get();
    if (collection == nullptr && group == nullptr) {
        return;
    }
    if (node->mMetaData == nullptr) {
        node->mMetaData = new aiMetadata();
    }
    const char *dnaName = "";
    const Library *lib = nullptr;
    const char *markerPrefix = nullptr;
    if (collection != nullptr) {
        dnaName = BlendIdBody(collection->id.name);
        lib = collection->id.lib.get();
        if (dnaName[0] != '\0') {
            node->mMetaData->Add("$node.blend.instanceCollection", aiString(dnaName));
            markerPrefix = "Collection:";
        }
    } else {
        dnaName = BlendIdBody(group->id.name);
        lib = group->id.lib.get();
        if (dnaName[0] != '\0') {
            node->mMetaData->Add("$node.blend.groupName", aiString(dnaName));
            markerPrefix = "Group:";
        }
    }
    if (lib != nullptr) {
        const char *libPath = BlendLibraryDnaPath(*lib);
        if (libPath != nullptr && libPath[0] != '\0') {
            node->mMetaData->Add("$node.blend.library", aiString(libPath));
        }
    }
    if (markerPrefix != nullptr && dnaName[0] != '\0') {
        std::unique_ptr<aiNode> marker(new aiNode(std::string(markerPrefix) + dnaName));
        extraKids.push_back(marker.release());
    }
}

} // namespace

void BlenderImporter::ExpandDupliInstance(const Scene &in, const Object *obj,
        ConversionData &conv_data, std::vector<aiNode *> &extraKids) {
    if (obj == nullptr) {
        return;
    }
    const Group *group = obj->dup_group.get();
    const Collection *collection = obj->instance_collection.get();
    if (group == nullptr && collection == nullptr) {
        return;
    }

    const Library *lib = nullptr;
    const char *dupName = "";
    const char *rawIdName = "";
    if (collection != nullptr) {
        rawIdName = collection->id.name;
        dupName = BlendIdBody(collection->id.name);
        lib = collection->id.lib.get();
    } else {
        rawIdName = group->id.name;
        dupName = BlendIdBody(group->id.name);
        lib = group->id.lib.get();
    }
    if (dupName[0] == '\0') {
        LogWarn("dupli id.name empty/unusable raw='", rawIdName, "' lib=",
                lib ? BlendLibraryDnaPath(*lib) : "(null)");
        return;
    }

    auto loadLinked = [&](const Library &L) -> std::shared_ptr<ConversionData::LinkedBlendFile> {
        // Same as textures: BlendNormalizeRelativePath drops "//".
        // Assimp must Open the .blend itself -> prefix CurrentDirectory (Obj MTL pattern;
        // PushDirectory set in InternReadFile). DefaultIOSystem::Exists ignores the stack alone.
        const std::string rel = BlendNormalizeRelativePath(BlendLibraryDnaPath(L));
        if (rel.empty()) {
            LogWarn("BLEND: linked library path empty for dupli '", dupName, "'");
            return nullptr;
        }
        std::string openPath = rel;
        const bool absUnix = rel[0] == '/';
        const bool absWin = rel.size() > 1 && rel[1] == ':';
        if (!absUnix && !absWin && conv_data.io != nullptr) {
            std::string base = conv_data.io->CurrentDirectory();
            if (base.empty()) {
                base = conv_data.blendDirectory;
            }
            if (!base.empty()) {
                const char sep = Assimp::DefaultIOSystem().getOsSeparator();
                if (base.back() != '/' && base.back() != '\\') {
                    base.push_back(sep);
                }
                openPath = base + rel;
            }
        }
        auto cached = conv_data.linkedBlends.find(openPath);
        if (cached != conv_data.linkedBlends.end()) {
            return cached->second;
        }
        for (const std::string &s : conv_data.linkedLoadStack) {
            if (s == openPath) {
                LogWarn("BLEND: cyclic linked library ", openPath);
                return nullptr;
            }
        }
        if (conv_data.io == nullptr || !conv_data.io->Exists(openPath)) {
            LogWarn("BLEND: linked library not found: ", openPath, " (norm ", rel, ")");
            return nullptr;
        }
        conv_data.linkedLoadStack.push_back(openPath);
        auto linked = std::make_shared<ConversionData::LinkedBlendFile>();
        linked->resolvedPath = openPath;
        try {
            OpenBlendDatabase(openPath, conv_data.io, linked->db, linked->versionStr, sizeof(linked->versionStr));
            ExtractScene(linked->scene, linked->db);
            BlendIndexDnaStructs<Group>(linked->db, "Group", linked->groups);
            BlendIndexDnaStructs<Collection>(linked->db, "Collection", linked->collections);
            BlendIndexDnaStructs<Library>(linked->db, "Library", linked->libraries);
            conv_data.linkedBlends.emplace(openPath, linked);
        } catch (const DeadlyImportError &ex) {
            conv_data.linkedLoadStack.pop_back();
            LogWarn("BLEND: failed to read linked library ", openPath, ": ", ex.what());
            return nullptr;
        }
        conv_data.linkedLoadStack.pop_back();
        return linked;
    };

    auto bindFromLinked = [&](const std::shared_ptr<ConversionData::LinkedBlendFile> &linked) {
        if (!linked) {
            return;
        }
        if (collection != nullptr) {
            collection = nullptr;
            for (const auto &c : linked->collections) {
                if (c && BlendCStrEq(BlendIdBody(c->id.name), dupName, MaxNameLen - 2)) {
                    collection = c.get();
                    break;
                }
            }
        } else {
            group = nullptr;
            for (const auto &g : linked->groups) {
                if (g && BlendCStrEq(BlendIdBody(g->id.name), dupName, MaxNameLen - 2)) {
                    group = g.get();
                    break;
                }
            }
        }
    };

    ConversionData *useConv = &conv_data;
    std::unique_ptr<ConversionData> libConv;
    std::shared_ptr<ConversionData::LinkedBlendFile> linked;
    const Scene *useScene = &in;

    if (lib != nullptr) {
        linked = loadLinked(*lib);
        bindFromLinked(linked);
    }

    std::vector<Object *> members;
    if (collection != nullptr) {
        BlendPtrVisit collections;
        BlendCollectCollectionObjects(collection, members, collections);
    } else if (group != nullptr) {
        BlendCollectGroupObjects(group, members);
    }

    // Linked stubs often have empty gobject in the host; scan host Libraries by group name.
    if (members.empty() && linked == nullptr) {
        for (const auto &hl : conv_data.hostLibraries) {
            if (!hl) {
                continue;
            }
            linked = loadLinked(*hl);
            if (!linked) {
                continue;
            }
            bindFromLinked(linked);
            members.clear();
            if (collection != nullptr) {
                BlendPtrVisit collections;
                BlendCollectCollectionObjects(collection, members, collections);
            } else if (group != nullptr) {
                BlendCollectGroupObjects(group, members);
            }
            if (!members.empty()) {
                break;
            }
            linked.reset();
            group = obj->dup_group.get();
            collection = obj->instance_collection.get();
        }
    }

    if (members.empty()) {
        LogWarn("BLEND: dupli '", dupName, "' has no objects");
        return;
    }

    if (linked) {
        useScene = &linked->scene;
        libConv.reset(new ConversionData(linked->db));
        libConv->io = conv_data.io;
        const size_t slash = linked->resolvedPath.find_last_of("/\\");
        if (slash != std::string::npos) {
            libConv->blendDirectory.assign(linked->resolvedPath, 0, slash);
        }
        // Image // paths resolve against the lib .blend; emit relative to host scene.
        libConv->hostBlendDirectory = !conv_data.hostBlendDirectory.empty() ?
                                              conv_data.hostBlendDirectory :
                                              conv_data.blendDirectory;
        useConv = libConv.get();
    }

    std::set<const Object *> memberSet(members.begin(), members.end());
    std::deque<const Object *> roots;
    for (Object *m : members) {
        if (m == nullptr) {
            continue;
        }
        if (m->parent != nullptr && memberSet.count(m->parent) != 0) {
            useConv->objects.insert(m);
        } else {
            roots.push_back(m);
        }
    }

    const unsigned meshBase = static_cast<unsigned>(conv_data.meshes->size());
    for (const Object *rootObj : roots) {
        extraKids.push_back(ConvertNode(*useScene, rootObj, *useConv, aiMatrix4x4()));
    }

    if (libConv) {
        BuildMaterials(*libConv);
        BlendStealConversionProducts(conv_data, *libConv);
        auto remap = [&](aiNode *n) {
            std::function<void(aiNode *)> walk = [&](aiNode *cur) {
                if (cur == nullptr) {
                    return;
                }
                for (unsigned int i = 0; i < cur->mNumMeshes; ++i) {
                    cur->mMeshes[i] += meshBase;
                }
                for (unsigned int i = 0; i < cur->mNumChildren; ++i) {
                    walk(cur->mChildren[i]);
                }
            };
            walk(n);
        };
        for (aiNode *n : extraKids) {
            remap(n);
        }
    }
}

aiNode *BlenderImporter::ConvertNode(const Scene &in, const Object *obj, ConversionData &conv_data, const aiMatrix4x4 &parentTransform) {
    if (BlendCastObject(obj) == nullptr) {
        ThrowException("Expected Object");
    }
    if (!conv_data.converted_objects.insert(obj).second) {
        return nullptr;
    }
    std::deque<const Object *> children;
    for (ObjectSet::iterator it = conv_data.objects.begin(); it != conv_data.objects.end();) {
        const Object *object = BlendCastObject(*it);
        if (object == nullptr) {
            conv_data.objects.erase(it++);
            continue;
        }
        if (object->parent == obj) {
            children.push_back(object);

            conv_data.objects.erase(it++);
            continue;
        }
        ++it;
    }

    std::unique_ptr<aiNode> node(new aiNode(BlendBoundedString(obj->id.name + 2, MaxNameLen - 2))); // skip over the name prefix 'OB'
    if (obj->adt) {
        conv_data.trs_anim_objects.push_back(obj);
    }
    if (obj->data) {
        switch (obj->type) {
        case Object::Type_EMPTY:
            break; // do nothing

            // supported object types
        case Object::Type_MESH: {
            const size_t old = conv_data.meshes->size();

            CheckActualType(obj->data.get(), "Mesh");
            ConvertMesh(in, obj, static_cast<const Mesh *>(obj->data.get()), conv_data, conv_data.meshes);

            if (conv_data.meshes->size() > old) {
                node->mMeshes = new unsigned int[node->mNumMeshes = static_cast<unsigned int>(conv_data.meshes->size() - old)];
                for (unsigned int i = 0; i < node->mNumMeshes; ++i) {
                    node->mMeshes[i] = static_cast<unsigned int>(i + old);
                }
            }
        } break;
        case Object::Type_LAMP: {
            const ElemBase *lampData = obj->data.get();
            if (!BlendElemConvertedHullIs(*lampData, "Lamp") && !BlendElemConvertedHullIs(*lampData, "Light")) {
                CheckActualType(lampData, "Lamp");
            }
            const Lamp *lamp = static_cast<const Lamp *>(obj->data.get());
            aiLight *mesh = ConvertLight(in, obj, lamp, conv_data);

            if (mesh) {
                conv_data.lights->push_back(mesh);
            }
            if (lamp != nullptr) {
                BlendEmitLampNodeMeta(node.get(), lamp, mesh, conv_data.db);
            }
        } break;
        case Object::Type_CAMERA: {
            CheckActualType(obj->data.get(), "Camera");
            const Camera *camData = static_cast<const Camera *>(obj->data.get());
            aiCamera *mesh = ConvertCamera(in, obj, camData, conv_data);

            if (mesh) {
                conv_data.cameras->push_back(mesh);
                conv_data.camera_objects.push_back(obj);
            }
            // Film DNA Presence on Camera aiNode (aiCamera has no lens/sensor fields).
            BlendEmitCameraFilmNodeMetadata(node.get(), camData);
        } break;

        case Object::Type_ARMATURE: {
            CheckActualType(obj->data.get(), "bArmature");
            conv_data.armature_objects.push_back(obj);
        } break;

            // Grease Pencil 3 (bpy 'GREASEPENCIL' / OB_GREASE_PENCIL): no stroke mesh yet,
            // but register DNA materials so packed fill/stroke / node images embed+assign.
        case Object::Type_GREASE_PENCIL: {
            CheckActualType(obj->data.get(), "GreasePencil");
            const GreasePencil *gp = static_cast<const GreasePencil *>(obj->data.get());
            for (const std::shared_ptr<Material> &mat : gp->material_array) {
                if (!mat) {
                    continue;
                }
                const auto has = std::find(conv_data.materials_raw.begin(), conv_data.materials_raw.end(), mat);
                if (has == conv_data.materials_raw.end()) {
                    conv_data.materials_raw.push_back(mat);
                }
            }
        } break;

            // Legacy GP (bpy 'GPENCIL' / OB_GPENCIL_LEGACY): data is bGPdata (unsupported).
        case Object::Type_GPENCIL_LEGACY:
            NotSupportedObjectType(obj, "GPencil");
            break;

            // unsupported object types / log, but do not break
        case Object::Type_CURVE:
        case Object::Type_SURF:
        case Object::Type_FONT: {
            const char *label = obj->type == Object::Type_CURVE ? "Curve" : (obj->type == Object::Type_SURF ? "Surface" : "Font");
            if (BlendElemConvertedHullIs(*obj->data, "Curve")) {
                // DNA Curve data is emitted as sidecar metadata; no aiMesh is created from it.
                const auto *cu = static_cast<const Curve *>(obj->data.get());
                if (node->mMetaData == nullptr) {
                    node->mMetaData = new aiMetadata();
                }
                node->mMetaData->Add("$node.blend.curve", aiString(BlendBuildCurveJson(*cu, label)));
            }
            NotSupportedObjectType(obj, label);
        } break;
        // Volume object: no aiMesh; DNA fields as node metadata, materials registered like Grease Pencil.
        case Object::Type_VOLUME: {
            CheckActualType(obj->data.get(), "Volume");
            const Volume *vo = static_cast<const Volume *>(obj->data.get());
            for (const std::shared_ptr<Material> &mat : vo->mat) {
                if (!mat) {
                    continue;
                }
                const auto has = std::find(conv_data.materials_raw.begin(), conv_data.materials_raw.end(), mat);
                if (has == conv_data.materials_raw.end()) {
                    conv_data.materials_raw.push_back(mat);
                }
            }
            if (node->mMetaData == nullptr) {
                node->mMetaData = new aiMetadata();
            }
            {
                const char *objName = obj->id.name[0] != '\0' ? obj->id.name + 2 : "";
                node->mMetaData->Add("$node.blend.volume",
                        aiString(BlendBuildVolumeJson(*vo, &conv_data, objName)));
                // Also mirror into scene volumes[] so Host finds OB_VOLUME paths next to Principled fog.
                rapidjson::Document entry;
                BlendFillVolumeJson(entry, *vo, &conv_data, objName);
                if (BlendJsonHasContent(entry)) {
                    conv_data.volumeJsonEntries.push_back(std::move(entry));
                }
            }
        } break;
        case Object::Type_MBALL:
            NotSupportedObjectType(obj, "MetaBall");
            break;
        case Object::Type_WAVE:
            NotSupportedObjectType(obj, "Wave");
            break;
        case Object::Type_LATTICE:
            NotSupportedObjectType(obj, "Lattice");
            break;

            // invalid or unknown type
        default:
            break;
        }
    }

    if (obj->has_world_matrix) {
        // DNA world matrix (`obmat` / `object_to_world`): convert to parent-local.
        BlendCopyMat4ToAi(node->mTransformation, obj->obmat);
        aiMatrix4x4 m = parentTransform;
        m = m.Inverse();
        node->mTransformation = m * node->mTransformation;
    } else {
        // Blender >=4.1: world matrix is runtime-only. Compose local from loc/rot/scale
        // and apply parentinv (BKE_object_to_mat4 + parentinv), already parent-local.
        static bool sWarnedMissingObmat = false;
        if (!sWarnedMissingObmat) {
            LogWarn("Object DNA has no obmat/object_to_world (Blender >=4.1); "
                    "composing node transforms from loc/rot/scale + parentinv");
            sWarnedMissingObmat = true;
        }
        float local[4][4], out[4][4];
        BlendObjectToMat4(*obj, local);
        BlendMulM4(out, obj->parentinv, local);
        BlendCopyMat4ToAi(node->mTransformation, out);
    }

    std::vector<aiNode *> boneRoots;
    if (obj->type == Object::Type_ARMATURE) {
        BlendAttachArmatureBones(node.get(), *obj, conv_data, boneRoots);
    }

    std::vector<aiNode *> extraKids;
    ExpandDupliInstance(in, obj, conv_data, extraKids);
    BlendEmitDupliInstancePresence(node.get(), obj, extraKids);

    const size_t nChildObj = children.size();
    const size_t nChildAll = nChildObj + boneRoots.size() + extraKids.size();
    if (nChildAll) {
        node->mNumChildren = static_cast<unsigned int>(nChildAll);
        aiNode **nd = node->mChildren = new aiNode *[node->mNumChildren]();
        for (aiNode *bn : boneRoots) {
            *nd = bn;
            (*nd++)->mParent = node.get();
        }
        for (const Object *nobj : children) {
            aiNode *child = ConvertNode(in, nobj, conv_data, node->mTransformation * parentTransform);
            if (child == nullptr) {
                continue;
            }
            *nd = child;
            (*nd++)->mParent = node.get();
        }
        for (aiNode *ek : extraKids) {
            *nd = ek;
            (*nd++)->mParent = node.get();
        }
    }

    // apply modifiers
    modifier_cache->ApplyModifiers(*node, conv_data, in, *obj);
    CollectBlendPhysicsModifiers(obj, conv_data, node.get());
    // Owner Presence: $mod.blend.* plus empty Modifier:*/ParticleSystem:* kids.
    BlendEmitModifierStackOnNode(node.get(), obj, conv_data);
    BlendEmitModifierMarkerChildren(node.get(), obj);

    // Asset Browser fields on Object ID (Presence).
    BlendEmitAssetBrowserMetadata(node->mMetaData, obj->id.asset_data.get(), false);

    // Object.cycles / cycles_visibility engine IDProps (Presence JSON bag).
    {
        rapidjson::Document eng;
        eng.SetObject();
        BlendEmitEngineIdPropGroups(obj->id.properties.get(), eng, eng.GetAllocator());
        if (!eng.ObjectEmpty()) {
            if (node->mMetaData == nullptr) {
                node->mMetaData = new aiMetadata();
            }
            node->mMetaData->Add("$node.blend.engineIdProps",
                    aiString(Assimp::Blender::BlendJsonSerialize(eng)));
        }
    }
    {
        using namespace Assimp::Blender;
        rapidjson::Document term;
        term.SetObject();
        auto &ta = term.GetAllocator();
        if (obj->hasShadowTerminatorNormalOffset) {
            BlendJsonAddDouble(term, ta, "shadow_terminator_normal_offset", obj->shadow_terminator_normal_offset);
        }
        if (obj->hasShadowTerminatorGeometryOffset) {
            BlendJsonAddDouble(term, ta, "shadow_terminator_geometry_offset", obj->shadow_terminator_geometry_offset);
        }
        if (obj->hasShadowTerminatorShadingOffset) {
            BlendJsonAddDouble(term, ta, "shadow_terminator_shading_offset", obj->shadow_terminator_shading_offset);
        }
        if (!term.ObjectEmpty()) {
            if (node->mMetaData == nullptr) {
                node->mMetaData = new aiMetadata();
            }
            node->mMetaData->Add("$node.blend.shadowTerminator",
                    aiString(BlendJsonSerialize(term)));
        }
    }

    // 0al15: Object hide_render / visible_* from DNA visibility_flag (or legacy restrictflag).
    // Ray-visibility bits only when modern visibility_flag SDNA; legacy uses cycles_visibility IDProp.
    // 0al16: visibility.in_render_layer mirrors $node.blend.renderable when Present.
    {
        using namespace Assimp::Blender;
        const auto colIt = conv_data.objectCollectionInfo.find(obj);
        const ConversionData::ObjectCollectionInfo *oci =
                (colIt != conv_data.objectCollectionInfo.end()) ? &colIt->second : nullptr;

        rapidjson::Document vis;
        vis.SetObject();
        auto &a = vis.GetAllocator();
        bool haveVis = false;

        if (obj->hasVisibilityFlag) {
            // DNA_object_types.h OB_HIDE_*
            constexpr int kHideViewport = 1 << 0;
            constexpr int kHideSelect = 1 << 1;
            constexpr int kHideRender = 1 << 2;
            constexpr int kHideCamera = 1 << 3;
            constexpr int kHideDiffuse = 1 << 4;
            constexpr int kHideGlossy = 1 << 5;
            constexpr int kHideTransmission = 1 << 6;
            constexpr int kHideVolumeScatter = 1 << 7;
            constexpr int kHideShadow = 1 << 8;
            const int vf = obj->visibility_flag;
            BlendJsonAddInt(vis, a, "visibility_flag", vf); // raw DNA word (bits >= 11 are version dependent)
            BlendJsonAddBool(vis, a, "hide_render", (vf & kHideRender) != 0);
            BlendJsonAddBool(vis, a, "hide_viewport", (vf & kHideViewport) != 0);
            BlendJsonAddBool(vis, a, "hide_select", (vf & kHideSelect) != 0);
            if (obj->visibilityFlagIsModern) {
                // RNA visible_* = negative SDNA (bit set ⇒ not visible).
                BlendJsonAddBool(vis, a, "visible_camera", (vf & kHideCamera) == 0);
                BlendJsonAddBool(vis, a, "visible_diffuse", (vf & kHideDiffuse) == 0);
                BlendJsonAddBool(vis, a, "visible_glossy", (vf & kHideGlossy) == 0);
                BlendJsonAddBool(vis, a, "visible_transmission", (vf & kHideTransmission) == 0);
                BlendJsonAddBool(vis, a, "visible_volume_scatter", (vf & kHideVolumeScatter) == 0);
                BlendJsonAddBool(vis, a, "visible_shadow", (vf & kHideShadow) == 0);
                BlendJsonAddBool(vis, a, "is_holdout", (vf & (1 << 9)) != 0); // OB_HOLDOUT (3.0+)
                BlendJsonAddBool(vis, a, "is_shadow_catcher", (vf & (1 << 10)) != 0); // OB_SHADOW_CATCHER (3.0+)
            } else {
                // Legacy restrictflag: map Present cycles_visibility IDProp → visible_* (Presence only).
                const IDProperty *cv = BlendIdPropNamedGroup(obj->id.properties.get(), "cycles_visibility");
                if (cv != nullptr) {
                    auto emitVis = [&](const char *idKey, const char *outKey) {
                        const IDProperty *ch = BlendIdPropChildByName(cv, idKey);
                        int v = 0;
                        if (ch != nullptr && BlendIdPropAsInt(ch, v)) {
                            BlendJsonAddBool(vis, a, outKey, v != 0);
                        }
                    };
                    emitVis("camera", "visible_camera");
                    emitVis("diffuse", "visible_diffuse");
                    emitVis("glossy", "visible_glossy");
                    emitVis("transmission", "visible_transmission");
                    emitVis("scatter", "visible_volume_scatter");
                    emitVis("shadow", "visible_shadow");
                }
            }
            haveVis = true;
            if (node->mMetaData == nullptr) {
                node->mMetaData = new aiMetadata();
            }
            // Convenience bool also as typed metadata for Host hide_render skip.
            node->mMetaData->Add("$node.blend.hideRender", (vf & kHideRender) != 0);
        }

        // 0al66: RNA show_instancer_for_render =
        // DNA duplicator_visibility_flag & OB_DUPLI_FLAG_RENDER (1<<1).
        // Pre-280.4 files lack the DNA field: versioning_280.cc maps
        // ParticleSettings.draw PART_DRAW_EMITTER / OB_DUPLI -> the flag.
        {
            constexpr int kDupliViewport = 1 << 0; // OB_DUPLI_FLAG_VIEWPORT
            constexpr int kDupliRender = 1 << 1; // OB_DUPLI_FLAG_RENDER
            constexpr int kPartDrawEmitter = 1 << 3; // PART_DRAW_EMITTER (deprecated)
            constexpr int kObDupliVerts = 1 << 4;
            constexpr int kObDupliCollection = 1 << 8;
            constexpr int kObDupliFaces = 1 << 9;
            constexpr int kObDupliParts = 1 << 11;
            constexpr int kObDupli =
                    kObDupliVerts | kObDupliCollection | kObDupliFaces | kObDupliParts;

            int df = 0;
            bool haveDf = false;
            if (obj->hasDuplicatorVisibilityFlag) {
                df = static_cast<unsigned char>(obj->duplicator_visibility_flag);
                haveDf = true;
            } else {
                // !ATLEAST(280, 4) — same gates as BlendFileNeedsLightEnergyTimes100 style.
                const int ver = conv_data.db.blender_file_version;
                const int sub = conv_data.db.has_blender_file_subversion ?
                                        conv_data.db.blender_file_subversion :
                                        0;
                const bool needVer = (ver < 280) || (ver == 280 && sub < 4);
                if (needVer) {
                    const bool hasPsys = (obj->particlesystem.first != nullptr);
                    if (hasPsys) {
                        df = kDupliViewport;
                        haveDf = true;
                        BlendPtrVisit systems;
                        for (const ParticleSystem *ps = static_cast<const ParticleSystem *>(
                                     obj->particlesystem.first.get());
                                ps != nullptr && systems.enter(ps);
                                ps = static_cast<const ParticleSystem *>(ps->next.get())) {
                            if (ps->part && ps->part->hasDraw &&
                                    (ps->part->draw & kPartDrawEmitter) != 0) {
                                df |= kDupliRender;
                                break;
                            }
                        }
                    } else if (obj->hasTransflag && (obj->transflag & kObDupli) != 0) {
                        df = kDupliViewport;
                        haveDf = true;
                    }
                    // Non-particle / non-dupli: versioning sets VIEWPORT|RENDER (RNA
                    // default true). Omit — Host unread leaves SELF (same cull result).
                }
            }
            if (haveDf) {
                const bool showRender = (df & kDupliRender) != 0;
                const bool showViewport = (df & kDupliViewport) != 0;
                BlendJsonAddInt(vis, a, "duplicator_visibility_flag", df);
                BlendJsonAddBool(vis, a, "show_instancer_for_render", showRender);
                BlendJsonAddBool(vis, a, "showInstancerRender", showRender);
                BlendJsonAddBool(vis, a, "show_instancer_for_viewport", showViewport);
                haveVis = true;
                if (node->mMetaData == nullptr) {
                    node->mMetaData = new aiMetadata();
                }
                node->mMetaData->Add("$node.blend.showInstancerRender", showRender);
                node->mMetaData->Add("$node.blend.show_instancer_for_render", showRender);
            }
        }

        if (oci != nullptr && oci->hasRenderable) {
            BlendJsonAddBool(vis, a, "in_render_layer", oci->renderable);
            haveVis = true;
        }

        if (haveVis) {
            if (node->mMetaData == nullptr) {
                node->mMetaData = new aiMetadata();
            }
            node->mMetaData->Add("$node.blend.visibility",
                    aiString(Assimp::Blender::BlendJsonSerialize(vis)));
        }

        // 0al16: collection membership + DNA-derived scene-draw renderable.
        if (oci != nullptr) {
            if (node->mMetaData == nullptr) {
                node->mMetaData = new aiMetadata();
            }
            if (oci->hasCollections && !oci->collections.empty()) {
                rapidjson::Document cols;
                cols.SetArray();
                auto &ca = cols.GetAllocator();
                for (const std::string &cn : oci->collections) {
                    rapidjson::Value s(cn.c_str(), ca);
                    cols.PushBack(s, ca);
                }
                node->mMetaData->Add("$node.blend.collections",
                        aiString(Assimp::Blender::BlendJsonSerialize(cols)));
            }
            if (oci->hasRenderable) {
                node->mMetaData->Add("$node.blend.renderable", oci->renderable);
            }
        }
    }

    return node.release();
}

BlenderImporter::StreamOrError BlenderImporter::ParseMagicToken(const std::string &pFile, IOSystem *pIOHandler) const {
    std::shared_ptr<IOStream> stream(pIOHandler->Open(pFile, "rb"));
    if (stream == nullptr) {
        return { {}, {}, "Could not open file for reading" };
    }

    char magic[8] = { 0 };
    stream->Read(magic, 7, 1);
    if (strcmp(magic, Token) == 0) {
        return { stream, {}, {} };
    }

    // Check for gzip (legacy) or zstd (Blender 3+ default) compressed blend files.
#ifdef ASSIMP_BUILD_NO_COMPRESSED_BLEND
    return { {}, {}, "BLENDER magic bytes are missing, is this file compressed (Assimp was built without decompression support)?" };
#else
    const bool isGzip = (magic[0] == 0x1f && static_cast<uint8_t>(magic[1]) == 0x8b);
    // Zstandard magic: 0x28 0xB5 0x2F 0xFD (little-endian frame header)
    const bool isZstd = (static_cast<uint8_t>(magic[0]) == 0x28 &&
                         static_cast<uint8_t>(magic[1]) == 0xb5 &&
                         static_cast<uint8_t>(magic[2]) == 0x2f &&
                         static_cast<uint8_t>(magic[3]) == 0xfd);

    if (!isGzip && !isZstd) {
        return { {}, {}, "BLENDER magic bytes are missing, couldn't find GZIP or Zstandard header either" };
    }

    stream->Seek(0L, aiOrigin_SET);
    auto uncompressed = std::make_shared<std::vector<char>>();
    size_t total = 0;

    if (isGzip) {
        LogDebug("Found no BLENDER magic word but a GZIP header, might be a compressed file");
        if (magic[2] != 8) {
            return { {}, {}, "Unsupported GZIP compression method" };
        }

        // http://www.gzip.org/zlib/rfc-gzip.html#header-trailer
        std::shared_ptr<StreamReaderLE> reader = std::shared_ptr<StreamReaderLE>(new StreamReaderLE(stream));
        z_stream zs{};
        if (inflateInit2(&zs, 16 + MAX_WBITS) != Z_OK) {
            return { {}, {}, "Failed to allocate GZIP decompression context" };
        }
        const size_t maxSize = static_cast<size_t>(1) << 31;
        zs.next_in = reinterpret_cast<Bytef *>(const_cast<int8_t *>(reader->GetPtr()));
        zs.avail_in = static_cast<uInt>(reader->GetRemainingSize());
        int zret = Z_OK;
        do {
            if (uncompressed->size() >= maxSize) {
                inflateEnd(&zs);
                return { {}, {}, "GZIP BLEND payload is unreasonably large" };
            }
            const size_t old = uncompressed->size();
            const size_t grow = std::min<size_t>(std::max<size_t>(old, 256 * 1024), maxSize - old);
            uncompressed->resize(old + grow);
            zs.next_out = reinterpret_cast<Bytef *>(uncompressed->data() + old);
            zs.avail_out = static_cast<uInt>(grow);
            zret = inflate(&zs, Z_NO_FLUSH);
            uncompressed->resize(old + grow - zs.avail_out);
            if (zret != Z_OK && zret != Z_STREAM_END) {
                inflateEnd(&zs);
                return { {}, {}, "Failure decompressing this file using gzip." };
            }
        } while (zret != Z_STREAM_END);
        inflateEnd(&zs);
        total = uncompressed->size();
    } else {
#if defined(ASSIMP_BLEND_SUPPORT_ZSTD)
        // Blender often writes multi-frame ZSTD (not a single frame). Always stream
        // the whole input; ZSTD_getFrameContentSize only describes the first frame.
        LogDebug("Found no BLENDER magic word but a Zstandard header, might be a compressed file");
        std::shared_ptr<StreamReaderLE> reader = std::shared_ptr<StreamReaderLE>(new StreamReaderLE(stream));
        const int8_t *src = reader->GetPtr();
        const size_t srcSize = reader->GetRemainingSize();
        ZSTD_DCtx *dctx = ZSTD_createDCtx();
        if (dctx == nullptr) {
            return { {}, {}, "Failed to allocate Zstandard decompression context" };
        }
        const size_t maxSize = static_cast<size_t>(1) << 31;
        uncompressed->resize(std::min<size_t>(srcSize * 8 + 256 * 1024, maxSize));
        ZSTD_inBuffer input{ src, srcSize, 0 };
        ZSTD_outBuffer output{ uncompressed->data(), uncompressed->size(), 0 };
        while (input.pos < input.size) {
            if (output.pos == output.size) {
                if (uncompressed->size() >= maxSize) {
                    ZSTD_freeDCtx(dctx);
                    return { {}, {}, "Zstandard BLEND payload is unreasonably large" };
                }
                const size_t newSize = std::min<size_t>(uncompressed->size() * 2, maxSize);
                uncompressed->resize(newSize);
                output.dst = uncompressed->data();
                output.size = uncompressed->size();
            }
            const size_t ret = ZSTD_decompressStream(dctx, &output, &input);
            if (ZSTD_isError(ret)) {
                ZSTD_freeDCtx(dctx);
                return { {}, {}, std::string("Zstandard decompress failed: ") + ZSTD_getErrorName(ret) };
            }
            // ret==0 means a frame finished; continue for further frames / skippable frames.
        }
        ZSTD_freeDCtx(dctx);
        total = output.pos;
        uncompressed->resize(total);
#else
        return { {}, {}, "BLENDER file appears Zstandard-compressed, but Assimp was built without ZSTD support" };
#endif
    }

    // replace the input stream with a memory stream
    stream = std::make_shared<MemoryIOStream>(reinterpret_cast<uint8_t *>(uncompressed->data()), total);

    // .. and retry
    stream->Read(magic, 7, 1);
    if (strcmp(magic, Token) == 0) {
        return { stream, uncompressed, {} };
    }
    return { {}, {}, isGzip ? "Found no BLENDER magic word in decompressed GZIP file" : "Found no BLENDER magic word in decompressed Zstandard file" };
#endif
}

#endif // ASSIMP_BUILD_NO_BLEND_IMPORTER
