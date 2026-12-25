/*
Open Asset Import Library (assimp)
----------------------------------------------------------------------
Shader-node category and RNA property Presence for BLEND sidecar emit.

Categories follow blender.git scripts/startup/bl_ui/node_add_menu_shader.py
(Blender 5.3 add menu). Assimp reads .blend DNA; it does not run bpy.
Prefix matching is only a fallback for unknown idnames, and ShaderNodeTexCoord
is Input (dictionary), never Texture.
*/

#ifndef ASSIMP_BUILD_NO_BLEND_IMPORTER

#include "BlendShaderNodeSidecar.h"
#include "BlenderDNA.h"
#include "BlenderJsonEmit.h"

#include <cstring>
#include <rapidjson/document.h>
#include <string>

namespace Assimp {
namespace Blender {

namespace {

struct CatRow {
    const char *idname;
    const char *category;
    const char *menuPath;
};

// Dictionary first: official 5.3 shader add-menu idnames plus legacy nodes
// that still appear in older .blend files.
static const CatRow kCatRows[] = {
    // Input / Constant
    { "FunctionNodeInputBool", "Input", "Input/Constant" },
    { "ShaderNodeRGB", "Input", "Input/Constant" },
    { "FunctionNodeInputInt", "Input", "Input/Constant" },
    { "FunctionNodeInputMenu", "Input", "Input/Constant" },
    { "FunctionNodeInputString", "Input", "Input/Constant" },
    { "ShaderNodeValue", "Input", "Input/Constant" },
    { "FunctionNodeInputVector", "Input", "Input/Constant" },
    // Input
    { "ShaderNodeAmbientOcclusion", "Input", "Input" },
    { "ShaderNodeAttribute", "Input", "Input" },
    { "ShaderNodeBevel", "Input", "Input" },
    { "ShaderNodeCameraData", "Input", "Input" },
    { "ShaderNodeVertexColor", "Input", "Input" },
    { "ShaderNodeHairInfo", "Input", "Input" },
    { "ShaderNodeFresnel", "Input", "Input" },
    { "ShaderNodeNewGeometry", "Input", "Input" },
    { "ShaderNodeLayerWeight", "Input", "Input" },
    { "ShaderNodeLightPath", "Input", "Input" },
    { "ShaderNodeLightEvaluation", "Input", "Input" },
    { "ShaderNodeLightInfo", "Input", "Input" },
    { "ShaderNodeObjectInfo", "Input", "Input" },
    { "ShaderNodeParticleInfo", "Input", "Input" },
    { "ShaderNodePointInfo", "Input", "Input" },
    { "ShaderNodeRaycast", "Input", "Input" },
    { "GeometryNodeInputSceneTime", "Input", "Input" },
    { "ShaderNodeShadowRaycast", "Input", "Input" },
    { "ShaderNodeTangent", "Input", "Input" },
    { "ShaderNodeTexCoord", "Input", "Input" },
    { "ShaderNodeUVAlongStroke", "Input", "Input" },
    { "ShaderNodeUVMap", "Input", "Input" },
    { "ShaderNodeVolumeInfo", "Input", "Input" },
    { "ShaderNodeWireframe", "Input", "Input" },
    // Output
    { "ShaderNodeOutputAOV", "Output", "Output" },
    { "ShaderNodeOutputLight", "Output", "Output" },
    { "ShaderNodeOutputLineStyle", "Output", "Output" },
    { "ShaderNodeOutputMaterial", "Output", "Output" },
    { "ShaderNodeOutputWorld", "Output", "Output" },
    { "NodeEnableOutput", "Output", "Output" },
    { "GeometryNodeWarning", "Output", "Output" },
    // Shader
    { "ShaderNodeAddShader", "Shader", "Shader" },
    { "ShaderNodeMixShader", "Shader", "Shader" },
    { "ShaderNodeBackground", "Shader", "Shader" },
    { "ShaderNodeBsdfDiffuse", "Shader", "Shader" },
    { "ShaderNodeEmission", "Shader", "Shader" },
    { "ShaderNodeBsdfGlass", "Shader", "Shader" },
    { "ShaderNodeBsdfGlossy", "Shader", "Shader" },
    { "ShaderNodeBsdfHair", "Shader", "Shader" },
    { "ShaderNodeHoldout", "Shader", "Shader" },
    { "ShaderNodeLightAccumulation", "Shader", "Shader" },
    { "ShaderNodeBsdfMetallic", "Shader", "Shader" },
    { "ShaderNodeBsdfPrincipled", "Shader", "Shader" },
    { "ShaderNodeBsdfHairPrincipled", "Shader", "Shader" },
    { "ShaderNodeBsdfRayPortal", "Shader", "Shader" },
    { "ShaderNodeBsdfRefraction", "Shader", "Shader" },
    { "ShaderNodeBsdfSheen", "Shader", "Shader" },
    { "ShaderNodeEeveeSpecular", "Shader", "Shader" },
    { "ShaderNodeSubsurfaceScattering", "Shader", "Shader" },
    { "ShaderNodeBsdfToon", "Shader", "Shader" },
    { "ShaderNodeBsdfTranslucent", "Shader", "Shader" },
    { "ShaderNodeBsdfTransparent", "Shader", "Shader" },
    { "ShaderNodeVolumePrincipled", "Shader", "Shader" },
    { "ShaderNodeVolumeAbsorption", "Shader", "Shader" },
    { "ShaderNodeVolumeScatter", "Shader", "Shader" },
    { "ShaderNodeVolumeCoefficients", "Shader", "Shader" },
    { "ShaderNodeBsdfAnisotropic", "Shader", "Shader" },
    // Color
    { "ShaderNodeBlackbody", "Color", "Color" },
    { "ShaderNodeBrightContrast", "Color", "Color" },
    { "ShaderNodeValToRGB", "Color", "Color" },
    { "ShaderNodeGamma", "Color", "Color" },
    { "ShaderNodeHueSaturation", "Color", "Color" },
    { "ShaderNodeInvert", "Color", "Color" },
    { "ShaderNodeLightFalloff", "Color", "Color" },
    { "ShaderNodeRGBCurve", "Color", "Color" },
    { "ShaderNodeWavelength", "Color", "Color" },
    { "ShaderNodeCombineColor", "Color", "Color" },
    { "ShaderNodeSeparateColor", "Color", "Color" },
    { "ShaderNodeRGBToBW", "Color", "Color" },
    { "ShaderNodeShaderToRGB", "Color", "Color" },
    { "ShaderNodeMixRGB", "Color", "Color" },
    { "ShaderNodeCombineRGB", "Color", "Color" },
    { "ShaderNodeSeparateRGB", "Color", "Color" },
    { "ShaderNodeCombineHSV", "Color", "Color" },
    { "ShaderNodeSeparateHSV", "Color", "Color" },
    // Texture
    { "ShaderNodeTexBrick", "Texture", "Texture" },
    { "ShaderNodeTexChecker", "Texture", "Texture" },
    { "ShaderNodeTexEnvironment", "Texture", "Texture" },
    { "ShaderNodeTexGabor", "Texture", "Texture" },
    { "ShaderNodeTexGradient", "Texture", "Texture" },
    { "ShaderNodeTexIES", "Texture", "Texture" },
    { "ShaderNodeTexImage", "Texture", "Texture" },
    { "ShaderNodeTexMagic", "Texture", "Texture" },
    { "ShaderNodeTexNoise", "Texture", "Texture" },
    { "ShaderNodeTexSky", "Texture", "Texture" },
    { "ShaderNodeTexVoronoi", "Texture", "Texture" },
    { "ShaderNodeTexWave", "Texture", "Texture" },
    { "ShaderNodeTexWhiteNoise", "Texture", "Texture" },
    { "ShaderNodeTexMusgrave", "Texture", "Texture" },
    { "ShaderNodeTexPointDensity", "Texture", "Texture" },
    // Displacement
    { "ShaderNodeBump", "Displacement", "Displacement" },
    { "ShaderNodeDisplacement", "Displacement", "Displacement" },
    { "ShaderNodeNormalMap", "Displacement", "Displacement" },
    { "ShaderNodeVectorDisplacement", "Displacement", "Displacement" },
    // Utilities / Vector
    { "ShaderNodeCombineXYZ", "Vector", "Utilities/Vector" },
    { "FunctionNodeGetVectorComponent", "Vector", "Utilities/Vector" },
    { "ShaderNodeSeparateXYZ", "Vector", "Utilities/Vector" },
    { "ShaderNodeMapping", "Vector", "Utilities/Vector" },
    { "ShaderNodeNormal", "Vector", "Utilities/Vector" },
    { "ShaderNodeRadialTiling", "Vector", "Utilities/Vector" },
    { "ShaderNodeVectorCurve", "Vector", "Utilities/Vector" },
    { "ShaderNodeVectorMath", "Vector", "Utilities/Vector" },
    { "ShaderNodeVectorRotate", "Vector", "Utilities/Vector" },
    { "ShaderNodeVectorTransform", "Vector", "Utilities/Vector" },
    // Utilities / Math
    { "FunctionNodeBooleanMath", "Math", "Utilities/Math" },
    { "ShaderNodeClamp", "Math", "Utilities/Math" },
    { "ShaderNodeFloatCurve", "Math", "Utilities/Math" },
    { "FunctionNodeIntegerMath", "Math", "Utilities/Math" },
    { "ShaderNodeMath", "Math", "Utilities/Math" },
    // Utilities / Text
    { "FunctionNodeFormatString", "Text", "Utilities/Text" },
    { "FunctionNodeMatchString", "Text", "Utilities/Text" },
    { "FunctionNodeReplaceString", "Text", "Utilities/Text" },
    { "FunctionNodeReverseString", "Text", "Utilities/Text" },
    { "FunctionNodeSetStringCase", "Text", "Utilities/Text" },
    { "FunctionNodeSliceString", "Text", "Utilities/Text" },
    { "FunctionNodeTrimString", "Text", "Utilities/Text" },
    { "FunctionNodeFindInString", "Text", "Utilities/Text" },
    { "FunctionNodeStringLength", "Text", "Utilities/Text" },
    { "FunctionNodeStringToValue", "Text", "Utilities/Text" },
    { "FunctionNodeValueToString", "Text", "Utilities/Text" },
    { "FunctionNodeInputSpecialCharacters", "Text", "Utilities/Text" },
    // Utilities
    { "NodeImplicitConversion", "Utilities", "Utilities" },
    { "GeometryNodeRepeatInput", "Utilities", "Utilities" },
    { "GeometryNodeRepeatOutput", "Utilities", "Utilities" },
    { "NodeClosureInput", "Utilities", "Utilities" },
    { "NodeClosureOutput", "Utilities", "Utilities" },
    { "NodeEvaluateClosure", "Utilities", "Utilities" },
    { "NodeCombineBundle", "Utilities", "Utilities" },
    { "NodeJoinBundle", "Utilities", "Utilities" },
    { "NodeSeparateBundle", "Utilities", "Utilities" },
    { "GeometryNodeIndexSwitch", "Utilities", "Utilities" },
    { "GeometryNodeMenuSwitch", "Utilities", "Utilities" },
    { "GeometryNodeSwitch", "Utilities", "Utilities" },
    { "ShaderNodeScript", "Utilities", "Utilities" },
    // Group / Layout
    { "ShaderNodeGroup", "Group", "Group" },
    { "NodeGroupInput", "Group", "Group" },
    { "NodeGroupOutput", "Group", "Group" },
    { "NodeComment", "Layout", "Layout" },
    { "NodeFrame", "Layout", "Layout" },
    { "NodeReroute", "Layout", "Layout" },
};

const CatRow *FindCat(const char *idname) {
    if (idname == nullptr || idname[0] == '\0') {
        return nullptr;
    }
    for (const CatRow &row : kCatRows) {
        if (std::strcmp(row.idname, idname) == 0) {
            return &row;
        }
    }
    return nullptr;
}

int MixOrMapRangeDataType(const bNode &n) {
    if (n.idname[0] != '\0' && std::strcmp(n.idname, "ShaderNodeMix") == 0) {
        if (n.storage && BlendElemConvertedHullIs(*n.storage, "NodeShaderMix")) {
            const auto *mix = static_cast<const NodeShaderMix *>(n.storage.get());
            if (mix->hasDataType) {
                return static_cast<int>(mix->data_type);
            }
        }
        if (n.hasCustom1) {
            return static_cast<int>(n.custom1);
        }
        return -1;
    }
    if (n.idname[0] != '\0' && std::strcmp(n.idname, "ShaderNodeMapRange") == 0) {
        if (n.storage && BlendElemConvertedHullIs(*n.storage, "NodeMapRange")) {
            const auto *mr = static_cast<const NodeMapRange *>(n.storage.get());
            if (mr->hasDataType) {
                return static_cast<int>(static_cast<unsigned char>(mr->data_type));
            }
        }
        return -1;
    }
    return -1;
}

void AddPropString(rapidjson::Value &p, rapidjson::Document::AllocatorType &a,
        const char *key, const char *val) {
    if (val != nullptr) {
        BlendJsonAddString(p, a, key, val);
    }
}

const char *NoiseTypeName(int type) {
    switch (type) {
    case 0: return "MULTIFRACTAL";
    case 1: return "FBM";
    case 2: return "HYBRID_MULTIFRACTAL";
    case 3: return "RIDGED_MULTIFRACTAL";
    case 4: return "HETERO_TERRAIN";
    default: return nullptr;
    }
}

const char *NoiseDimName(int d) {
    switch (d) {
    case 1: return "1D";
    case 2: return "2D";
    case 3: return "3D";
    case 4: return "4D";
    default: return nullptr;
    }
}

const char *SkyTypeName(int m) {
    switch (m) {
    case 0: return "PREETHAM";
    case 1: return "HOSEK_WILKIE";
    case 2: return "SINGLE_SCATTERING";
    case 3: return "MULTIPLE_SCATTERING";
    default: return nullptr;
    }
}

const char *MixDataTypeName(int code) {
    switch (code) {
    case 0: return "FLOAT";
    case 1: return "VECTOR";
    case 2: return "RGBA";
    case 3: return "SHADER";
    case 14: return "ROTATION";
    default: return nullptr;
    }
}

const char *MapRangeDataTypeName(int code) {
    switch (code) {
    case 10: return "FLOAT"; // CD_PROP_FLOAT
    case 48: return "FLOAT_VECTOR"; // CD_PROP_FLOAT3
    case 0: return "FLOAT"; // unread-as-zero must not be treated as Presence by caller
    default: return nullptr;
    }
}

const char *CombSepModeName(int code) {
    switch (code) {
    case 0: return "RGB";
    case 1: return "HSV";
    case 2: return "HSL";
    default: return nullptr;
    }
}

const char *TangentDirName(int code) {
    switch (code) {
    case 0: return "RADIAL";
    case 1: return "UV_MAP";
    default: return nullptr;
    }
}

const char *TangentAxisName(int code) {
    switch (code) {
    case 0: return "X";
    case 1: return "Y";
    case 2: return "Z";
    default: return nullptr;
    }
}

const char *VectTransformTypeName(int code) {
    switch (code) {
    case 0: return "VECTOR";
    case 1: return "POINT";
    case 2: return "NORMAL";
    default: return nullptr;
    }
}

const char *VectTransformSpaceName(int code) {
    switch (code) {
    case 0: return "WORLD";
    case 1: return "OBJECT";
    case 2: return "CAMERA";
    default: return nullptr;
    }
}

const char *HairModelName(int code) {
    switch (code) {
    case 0: return "CHIANG";
    case 1: return "HUANG";
    default: return nullptr;
    }
}

const char *HairParamName(int code) {
    switch (code) {
    case 0: return "COLOR";
    case 1: return "MELANIN";
    case 2: return "ABSORPTION";
    default: return nullptr;
    }
}

int DumpInt(const rapidjson::Value &dump, const char *key, bool &ok) {
    ok = false;
    if (!dump.IsObject()) {
        return 0;
    }
    const auto it = dump.FindMember(key);
    if (it == dump.MemberEnd() || !it->value.IsInt()) {
        return 0;
    }
    ok = true;
    return it->value.GetInt();
}

} // namespace

const char *BlendSockDatatypeName(int type) {
    switch (type) {
    case 0: return "FLOAT";
    case 1: return "VECTOR";
    case 2: return "RGBA";
    case 3: return "SHADER";
    case 4: return "BOOLEAN";
    case 6: return "INT";
    case 7: return "STRING";
    case 8: return "OBJECT";
    case 9: return "IMAGE";
    case 10: return "GEOMETRY";
    case 11: return "COLLECTION";
    case 12: return "TEXTURE";
    case 13: return "MATERIAL";
    case 14: return "ROTATION";
    case 15: return "MENU";
    default: return nullptr;
    }
}

BlendShaderNodeCategory BlendShaderNodeCategoryOf(const bNode &n) {
    BlendShaderNodeCategory out{ "Other", "Other" };
    const char *id = n.idname;
    if (id[0] == '\0') {
        return out;
    }
    if (std::strcmp(id, "ShaderNodeMix") == 0) {
        const int dt = MixOrMapRangeDataType(n);
        if (dt == 1 || dt == 14) {
            return { "Vector", "Utilities/Vector" };
        }
        if (dt == 2) {
            return { "Color", "Color" };
        }
        if (dt == 0) {
            return { "Math", "Utilities/Math" };
        }
        return { "Other", "Other" };
    }
    if (std::strcmp(id, "ShaderNodeMapRange") == 0) {
        const int dt = MixOrMapRangeDataType(n);
        if (dt == 48) {
            return { "Vector", "Utilities/Vector" };
        }
        if (dt == 10) {
            return { "Math", "Utilities/Math" };
        }
        return { "Other", "Other" };
    }
    if (const CatRow *row = FindCat(id)) {
        return { row->category, row->menuPath };
    }
    // Prefix fallback only after the dictionary. Never ShaderNodeTex* for TexCoord.
    if (std::strncmp(id, "ShaderNodeTex", 13) == 0 && std::strcmp(id, "ShaderNodeTexCoord") != 0) {
        return { "Texture", "Texture" };
    }
    if (std::strncmp(id, "ShaderNodeBsdf", 14) == 0 || std::strncmp(id, "ShaderNodeVolume", 16) == 0) {
        return { "Shader", "Shader" };
    }
    if (std::strncmp(id, "ShaderNodeOutput", 16) == 0) {
        return { "Output", "Output" };
    }
    if (std::strncmp(id, "ShaderNodeVector", 16) == 0) {
        return { "Vector", "Utilities/Vector" };
    }
    return out;
}

void BlendEmitShaderNodeCategory(rapidjson::Value &nj, rapidjson::Document::AllocatorType &a,
        const bNode &n) {
    const BlendShaderNodeCategory cat = BlendShaderNodeCategoryOf(n);
    BlendJsonAddString(nj, a, "category", cat.category);
    BlendJsonAddString(nj, a, "menuPath", cat.menuPath);
}

void BlendEmitShaderRnaProperties(rapidjson::Value &nj, rapidjson::Document::AllocatorType &a,
        const bNode &n) {
    rapidjson::Value props(rapidjson::kObjectType);
    const char *id = n.idname;

    // 0al74: Noise RNA properties follow already-emitted load-versioned storage JSON.
    if (nj.HasMember("storage") && nj["storage"].IsObject()) {
        const rapidjson::Value &st = nj["storage"];
        const auto dnaIt = st.FindMember("dna");
        if (dnaIt != st.MemberEnd() && dnaIt->value.IsString() &&
                std::strcmp(dnaIt->value.GetString(), "NodeTexNoise") == 0) {
            const auto dimIt = st.FindMember("dimensions");
            if (dimIt != st.MemberEnd() && dimIt->value.IsInt()) {
                const int dim = dimIt->value.GetInt();
                BlendJsonAddInt(props, a, "noise_dimensions_code", dim);
                AddPropString(props, a, "noise_dimensions", NoiseDimName(dim));
            }
            const auto typeIt = st.FindMember("type");
            if (typeIt != st.MemberEnd() && typeIt->value.IsInt()) {
                const int ty = typeIt->value.GetInt();
                BlendJsonAddInt(props, a, "noise_type_code", ty);
                AddPropString(props, a, "noise_type", NoiseTypeName(ty));
            }
            const auto nrmIt = st.FindMember("normalize");
            if (nrmIt != st.MemberEnd() && nrmIt->value.IsInt()) {
                BlendJsonAddBool(props, a, "normalize", nrmIt->value.GetInt() != 0);
            }
        }
    }

    if (n.storage) {
        if (BlendElemConvertedHullIs(*n.storage, "NodeTexNoise")) {
            // Properties for Noise come from versioned storage JSON above.
        } else if (BlendElemConvertedHullIs(*n.storage, "NodeTexSky")) {
            const auto *sky = static_cast<const NodeTexSky *>(n.storage.get());
            if (sky->hasSkyModel) {
                BlendJsonAddInt(props, a, "sky_type_code", sky->sky_model);
                AddPropString(props, a, "sky_type", SkyTypeName(sky->sky_model));
            }
            BlendJsonAddBool(props, a, "sun_disc", sky->sun_disc != 0);
            BlendJsonAddDouble(props, a, "sun_size", sky->sun_size);
            BlendJsonAddDouble(props, a, "sun_intensity", sky->sun_intensity);
            BlendJsonAddDouble(props, a, "sun_elevation", sky->sun_elevation);
            BlendJsonAddDouble(props, a, "sun_rotation", sky->sun_rotation);
            BlendJsonAddDouble(props, a, "altitude", sky->altitude);
            BlendJsonAddDouble(props, a, "air_density", sky->air_density);
            if (sky->hasAerosolDensity || sky->hasDustDensity) {
                BlendJsonAddDouble(props, a, "aerosol_density", sky->aerosol_density);
            }
            BlendJsonAddDouble(props, a, "ozone_density", sky->ozone_density);
            BlendJsonAddDouble(props, a, "turbidity", sky->turbidity);
            BlendJsonAddDouble(props, a, "ground_albedo", sky->ground_albedo);
        } else if (BlendElemConvertedHullIs(*n.storage, "NodeTexBrick")) {
            const auto *br = static_cast<const NodeTexBrick *>(n.storage.get());
            BlendJsonAddInt(props, a, "offset_frequency", br->offset_freq);
            BlendJsonAddInt(props, a, "squash_frequency", br->squash_freq);
            BlendJsonAddDouble(props, a, "offset", br->offset);
            BlendJsonAddDouble(props, a, "squash", br->squash);
        } else if (BlendElemConvertedHullIs(*n.storage, "NodeShaderMix")) {
            const auto *mix = static_cast<const NodeShaderMix *>(n.storage.get());
            if (mix->hasDataType) {
                BlendJsonAddInt(props, a, "data_type_code", static_cast<int>(mix->data_type));
                AddPropString(props, a, "data_type", MixDataTypeName(static_cast<int>(mix->data_type)));
            }
            if (mix->hasFactorMode) {
                BlendJsonAddInt(props, a, "factor_mode_code", static_cast<int>(mix->factor_mode));
                AddPropString(props, a, "factor_mode", mix->factor_mode == 0 ? "UNIFORM" : (mix->factor_mode == 1 ? "NON_UNIFORM" : nullptr));
            }
            if (mix->hasBlendType) {
                BlendJsonAddInt(props, a, "blend_type_code", static_cast<int>(mix->blend_type));
            }
            if (mix->hasClampFactor) {
                BlendJsonAddBool(props, a, "clamp_factor", mix->clamp_factor != 0);
            }
            if (mix->hasClampResult) {
                BlendJsonAddBool(props, a, "clamp_result", mix->clamp_result != 0);
            }
        } else if (BlendElemConvertedHullIs(*n.storage, "NodeMapRange")) {
            const auto *mr = static_cast<const NodeMapRange *>(n.storage.get());
            if (mr->hasClamp) {
                BlendJsonAddBool(props, a, "clamp", mr->clamp != 0);
            }
            if (mr->hasInterpolationType) {
                BlendJsonAddInt(props, a, "interpolation_type_code", static_cast<int>(static_cast<unsigned char>(mr->interpolation_type)));
            }
            if (mr->hasDataType) {
                const int dt = static_cast<int>(static_cast<unsigned char>(mr->data_type));
                BlendJsonAddInt(props, a, "data_type_code", dt);
                AddPropString(props, a, "data_type", MapRangeDataTypeName(dt));
            }
        } else if (BlendElemConvertedHullIs(*n.storage, "NodeShaderNormalMap")) {
            const auto *nm = static_cast<const NodeShaderNormalMap *>(n.storage.get());
            BlendJsonAddInt(props, a, "space_code", nm->space);
            if (nm->uv_map[0] != '\0') {
                BlendJsonAddString(props, a, "uv_map", nm->uv_map);
            }
        } else if (BlendElemConvertedHullIs(*n.storage, "NodeTexVoronoi")) {
            const auto *t = static_cast<const NodeTexVoronoi *>(n.storage.get());
            BlendJsonAddInt(props, a, "voronoi_dimensions_code", t->dimensions);
            BlendJsonAddInt(props, a, "feature_code", t->feature);
            BlendJsonAddInt(props, a, "distance_code", t->distance);
            BlendJsonAddBool(props, a, "normalize", t->normalize != 0);
        } else if (BlendElemConvertedHullIs(*n.storage, "NodeTexWave")) {
            const auto *t = static_cast<const NodeTexWave *>(n.storage.get());
            BlendJsonAddInt(props, a, "wave_type_code", t->wave_type);
            BlendJsonAddInt(props, a, "bands_direction_code", t->bands_direction);
            BlendJsonAddInt(props, a, "rings_direction_code", t->rings_direction);
            BlendJsonAddInt(props, a, "wave_profile_code", t->wave_profile);
        } else if (BlendElemConvertedHullIs(*n.storage, "NodeTexGradient")) {
            const auto *t = static_cast<const NodeTexGradient *>(n.storage.get());
            BlendJsonAddInt(props, a, "gradient_type_code", t->gradient_type);
        } else if (BlendElemConvertedHullIs(*n.storage, "NodeTexGabor")) {
            const auto *t = static_cast<const NodeTexGabor *>(n.storage.get());
            BlendJsonAddInt(props, a, "type_code", t->type);
        } else if (BlendElemConvertedHullIs(*n.storage, "TexMapping")) {
            const auto *tm = static_cast<const TexMapping *>(n.storage.get());
            BlendJsonAddInt(props, a, "vector_type_code", tm->type);
        }
    }

    if (!n.storageDumpJson.empty()) {
        rapidjson::Document dump;
        if (!dump.Parse(n.storageDumpJson.c_str()).HasParseError() && dump.IsObject()) {
            bool ok = false;
            if (std::strcmp(id, "ShaderNodeTangent") == 0) {
                const int dir = DumpInt(dump, "direction_type", ok);
                if (ok) {
                    BlendJsonAddInt(props, a, "direction_type_code", dir);
                    AddPropString(props, a, "direction_type", TangentDirName(dir));
                }
                const int axis = DumpInt(dump, "axis", ok);
                if (ok) {
                    BlendJsonAddInt(props, a, "axis_code", axis);
                    AddPropString(props, a, "axis", TangentAxisName(axis));
                }
                const auto uv = dump.FindMember("uv_map");
                if (uv != dump.MemberEnd() && uv->value.IsString() && uv->value.GetStringLength() > 0) {
                    BlendJsonAddString(props, a, "uv_map", uv->value.GetString());
                }
            } else if (std::strcmp(id, "ShaderNodeBsdfHairPrincipled") == 0) {
                const int model = DumpInt(dump, "model", ok);
                if (ok) {
                    BlendJsonAddInt(props, a, "model_code", model);
                    AddPropString(props, a, "model", HairModelName(model));
                }
                const int par = DumpInt(dump, "parametrization", ok);
                if (ok) {
                    BlendJsonAddInt(props, a, "parametrization_code", par);
                    AddPropString(props, a, "parametrization", HairParamName(par));
                }
            } else if (std::strcmp(id, "ShaderNodeVectorTransform") == 0) {
                const int ty = DumpInt(dump, "type", ok);
                if (ok) {
                    BlendJsonAddInt(props, a, "vector_type_code", ty);
                    AddPropString(props, a, "vector_type", VectTransformTypeName(ty));
                }
                const int from = DumpInt(dump, "convert_from", ok);
                if (ok) {
                    BlendJsonAddInt(props, a, "convert_from_code", from);
                    AddPropString(props, a, "convert_from", VectTransformSpaceName(from));
                }
                const int to = DumpInt(dump, "convert_to", ok);
                if (ok) {
                    BlendJsonAddInt(props, a, "convert_to_code", to);
                    AddPropString(props, a, "convert_to", VectTransformSpaceName(to));
                }
            } else if (std::strcmp(id, "ShaderNodeRadialTiling") == 0) {
                const int nrm = DumpInt(dump, "normalize", ok);
                if (ok) {
                    BlendJsonAddBool(props, a, "normalize", nrm != 0);
                }
            } else if (std::strcmp(id, "ShaderNodeCombineColor") == 0 ||
                    std::strcmp(id, "ShaderNodeSeparateColor") == 0) {
                const int mode = DumpInt(dump, "mode", ok);
                if (ok) {
                    BlendJsonAddInt(props, a, "mode_code", mode);
                    AddPropString(props, a, "mode", CombSepModeName(mode));
                }
            } else if (std::strcmp(id, "ShaderNodeTexIES") == 0) {
                const int mode = DumpInt(dump, "mode", ok);
                if (ok) {
                    BlendJsonAddInt(props, a, "mode_code", mode);
                    AddPropString(props, a, "mode", mode == 1 ? "EXTERNAL" : (mode == 0 ? "INTERNAL" : nullptr));
                }
                const auto fp = dump.FindMember("filepath");
                if (fp != dump.MemberEnd() && fp->value.IsString() && fp->value.GetStringLength() > 0) {
                    BlendJsonAddString(props, a, "filepath", fp->value.GetString());
                }
            } else if (std::strcmp(id, "ShaderNodeVertexColor") == 0) {
                const auto ln = dump.FindMember("layer_name");
                if (ln != dump.MemberEnd() && ln->value.IsString() && ln->value.GetStringLength() > 0) {
                    BlendJsonAddString(props, a, "layer_name", ln->value.GetString());
                }
            }
        }
    }

    if (n.hasCustom1 && id[0] != '\0') {
        const int c1 = static_cast<int>(n.custom1);
        if (std::strcmp(id, "ShaderNodeMath") == 0 || std::strcmp(id, "ShaderNodeVectorMath") == 0) {
            BlendJsonAddInt(props, a, "operation_code", c1);
        } else if (std::strcmp(id, "ShaderNodeMix") == 0 && !props.HasMember("data_type")) {
            BlendJsonAddInt(props, a, "data_type_code", c1);
            AddPropString(props, a, "data_type", MixDataTypeName(c1));
        } else if (std::strcmp(id, "ShaderNodeClamp") == 0) {
            AddPropString(props, a, "clamp_type", c1 == 0 ? "MINMAX" : (c1 == 1 ? "RANGE" : nullptr));
        } else if (std::strcmp(id, "ShaderNodeMapping") == 0) {
            BlendJsonAddInt(props, a, "vector_type_code", c1);
        } else if (std::strcmp(id, "ShaderNodeTexWhiteNoise") == 0) {
            AddPropString(props, a, "noise_dimensions", NoiseDimName(c1));
        }
    }
    if (n.hasCustom2 && std::strcmp(id, "ShaderNodeMath") == 0) {
        BlendJsonAddBool(props, a, "use_clamp", (n.custom2 & 1) != 0);
    }

    if (!props.ObjectEmpty()) {
        rapidjson::Value k("properties", a);
        nj.AddMember(k, props, a);
    }
}

namespace {

bool IsSkippedStorageKey(const char *key) {
    return key == nullptr || std::strcmp(key, "dna") == 0 || std::strcmp(key, "tex_mapping") == 0 ||
            std::strcmp(key, "color_mapping") == 0 || std::strcmp(key, "iuser") == 0 ||
            std::strcmp(key, "base") == 0;
}

void CopyPropIfMissing(rapidjson::Value &props, rapidjson::Document::AllocatorType &a,
        const char *key, const rapidjson::Value &val) {
    if (key == nullptr || props.HasMember(key) || val.IsObject() || val.IsArray() || val.IsNull()) {
        return;
    }
    rapidjson::Value k(key, a);
    rapidjson::Value copy(val, a);
    props.AddMember(k, copy, a);
}

} // namespace

void BlendMergeShaderRnaProperties(rapidjson::Value &nj, rapidjson::Document::AllocatorType &a) {
    if (!nj.IsObject()) {
        return;
    }
    rapidjson::Value props(rapidjson::kObjectType);
    if (nj.HasMember("properties") && nj["properties"].IsObject()) {
        props.CopyFrom(nj["properties"], a);
        nj.RemoveMember("properties");
    }

    static const char *const kRna[] = {
        "distribution", "subsurface_method", "fresnel_type", "component", "phase", "falloff",
        "mode", "operation", "data_type", "vector_type", "rotation_type", "invert",
        "clamp_type", "from_instancer", "use_pixel_size", "noise_dimensions", "use_tips",
        "samples", "inside", "only_local", "blend_type", "useAlpha", "clamp",
        "target", "space", "offset", "offset_frequency", "squash", "squash_frequency",
        "attributeName", "image", "uv_map", "operationCode", "data_typeCode", "blend_typeCode"
    };
    for (const char *key : kRna) {
        const auto it = nj.FindMember(key);
        if (it == nj.MemberEnd()) {
            continue;
        }
        if (std::strcmp(key, "attributeName") == 0) {
            CopyPropIfMissing(props, a, "name", it->value);
            continue;
        }
        CopyPropIfMissing(props, a, key, it->value);
    }

    if (nj.HasMember("storage") && nj["storage"].IsObject()) {
        for (auto it = nj["storage"].MemberBegin(); it != nj["storage"].MemberEnd(); ++it) {
            if (!it->name.IsString()) {
                continue;
            }
            const char *key = it->name.GetString();
            if (IsSkippedStorageKey(key)) {
                continue;
            }
            CopyPropIfMissing(props, a, key, it->value);
        }
    }
    if (nj.HasMember("storageDump") && nj["storageDump"].IsObject()) {
        for (auto it = nj["storageDump"].MemberBegin(); it != nj["storageDump"].MemberEnd(); ++it) {
            if (!it->name.IsString()) {
                continue;
            }
            CopyPropIfMissing(props, a, it->name.GetString(), it->value);
        }
    }

    if (!props.ObjectEmpty()) {
        rapidjson::Value k("properties", a);
        nj.AddMember(k, props, a);
    }
}

} // namespace Blender
} // namespace Assimp

#endif
