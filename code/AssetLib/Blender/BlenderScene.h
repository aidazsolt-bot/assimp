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

/** @file  BlenderScene.h
 *  @brief Intermediate representation of a BLEND scene.
 */
#ifndef INCLUDED_AI_BLEND_SCENE_H
#define INCLUDED_AI_BLEND_SCENE_H

#include "BlenderDNA.h"

#include <cstring>
#include <set>
#include <string>
#include <unordered_set>
#include <vector>

namespace Assimp::Blender {

// Minor parts of this file are extracts from blender data structures,
// declared in the ./source/blender/makesdna directory.
// Stuff that is not used by Assimp is commented.

// NOTE
// this file serves as input data to the `./scripts/genblenddna.py`
// script. This script generates the actual binding code to read a
// blender file with a possibly different DNA into our structures.
// Only `struct` declarations are considered and the following
// rules must be obeyed in order for the script to work properly:
//
// * C++ style comments only
//
// * Structures may include the primitive types char, int, short,
//   float, double. Signed specifiers are not allowed on
//   integers. Enum types are allowed, but they must have been
//   defined in this header.
//
// * Structures may aggregate other structures, unless not defined
//   in this header.
//
// * Pointers to other structures or primitive types are allowed.
//   No references or double pointers or arrays of pointers.
//   A pointer to a T is normally written as std::shared_ptr, while a
//   pointer to an array of elements is written as boost::
//   shared_array. To avoid cyclic pointers, use raw pointers in
//   one direction.
//
// * Arrays can have maximally two-dimensions. Any non-pointer
//   type can form them.
//
// * Multiple fields can be declare in a single line (i.e `int a,b;`)
//   provided they are neither pointers nor arrays.
//
// * One of WARN, FAIL can be appended to the declaration (
//   prior to the semicolon to specify the error handling policy if
//   this field is missing in the input DNA). If none of those
//   is specified the default policy is to substitute a default
//   value for the field.
//

// warn if field is missing, substitute default value
#ifdef WARN
#undef WARN
#endif
#define WARN

// fail the import if the field does not exist
#ifdef FAIL
#undef FAIL
#endif
#define FAIL

struct Object;
struct bPose;
struct MTex;
struct Image;
struct Collection;
struct Library;
struct IDProperty;
struct PointCache;

#include <memory>

#define AI_BLEND_MESH_MAX_VERTS 2000000000L

static const size_t MaxNameLen = 1024;

// -------------------------------------------------------------------------------
/** DNA AssetMetaData (ID.asset_data) - Asset Browser fields only. */
struct AssetMetaData final : ElemBase {
    std::string author; // char *author
    std::string description; // char *description
    std::string copyright; // char *copyright
    std::string license; // char *license
};

struct ID final : ElemBase {
    char name[MaxNameLen] WARN;
    short flag;
    /** Presence: only when SDNA has *asset_data (Asset Browser mark). */
    std::shared_ptr<AssetMetaData> asset_data WARN;
    /** Linked .blend (DNA ID.lib). Null when the ID is local. */
    std::shared_ptr<Library> lib WARN;
    /** DNA ID.properties — Cycles/addon IDProperty groups (e.g. World.cycles). */
    std::shared_ptr<IDProperty> properties WARN;
};

// -------------------------------------------------------------------------------
struct ListBase final : ElemBase {
    std::shared_ptr<ElemBase> first;
    ElemBase *last;

    ListBase() :
            last(nullptr) {}
};

// -------------------------------------------------------------------------------
struct PackedFile final : ElemBase {
    int size WARN;
    int seek WARN;
    std::shared_ptr<FileOffset> data WARN;
};

/** DNA ImagePackedFile - Blender 2.77+ stores embeds in Image.packedfiles ListBase. */
struct ImagePackedFile final : ElemBase {
    std::shared_ptr<ImagePackedFile> next WARN;
    std::shared_ptr<PackedFile> packedfile WARN;
    int view WARN;
    int tile_number WARN;
    char filepath[MaxNameLen] WARN;

    ImagePackedFile() {
        view = 0;
        tile_number = 0;
        memset(filepath, 0, sizeof filepath);
    }
};

// -------------------------------------------------------------------------------
struct GroupObject final : ElemBase {
    GroupObject *prev FAIL;
    std::shared_ptr<GroupObject> next FAIL;
    Object *ob;

    GroupObject() :
            prev(nullptr),
            ob(nullptr) {}
};

// -------------------------------------------------------------------------------
struct Group final : ElemBase {
    ID id FAIL;
    int layer;
    float dupli_ofs[3] WARN;

    std::shared_ptr<GroupObject> gobject;

    Group() :
            layer(0) {
        dupli_ofs[0] = dupli_ofs[1] = dupli_ofs[2] = 0.f;
    }
};

/** DNA field names found in the file's SDNA for a struct; emit omits absent fields (policy 0al20). */
using BlendFieldSet = std::unordered_set<std::string>;

/** DNA CollectionLightLinking (CollectionObject / CollectionChild). */
struct CollectionLightLinking final : ElemBase {
    /** eCollectionLightLinkingState: 0 include, 1 exclude. */
    int link_state = 0;
    BlendFieldSet present;
};

// -------------------------------------------------------------------------------
struct CollectionObject final : ElemBase {
    // CollectionObject* prev;
    std::shared_ptr<CollectionObject> next;
    Object *ob = nullptr;
    CollectionLightLinking light_linking;
    int sort_index = -1;
    int parented_sort_index = -1;
    BlendFieldSet present;
};

// -------------------------------------------------------------------------------
struct CollectionChild final : ElemBase {
    std::shared_ptr<CollectionChild> next;
    CollectionChild *prev = nullptr;
    Collection *collection = nullptr;
    CollectionLightLinking light_linking;
    int sort_index = -1;
    BlendFieldSet present;
};

/** DNA LayoutPanelState (CollectionExport.layout_panel_states). */
struct LayoutPanelState final : ElemBase {
    std::shared_ptr<LayoutPanelState> next;
    std::string idname;
    int flag = 0;
    BlendFieldSet present;
};

/** DNA CollectionExport (Collection.exporters). */
struct CollectionExport final : ElemBase {
    std::shared_ptr<CollectionExport> next;
    char fh_idname[64] = {};
    char name[64] = {};
    std::shared_ptr<IDProperty> export_properties;
    int flag = 0;
    ListBase layout_panel_states; // LayoutPanelState
    BlendFieldSet present;
};

/** DNA CollectionImport (Collection.importer). */
struct CollectionImport final : ElemBase {
    char fh_idname[64] = {};
    std::shared_ptr<IDProperty> import_properties;
    int flag = 0;
    BlendFieldSet present;
};

// -------------------------------------------------------------------------------
struct Collection final : ElemBase {
    ID id FAIL;
    ListBase gobject; // CollectionObject
    ListBase children; // CollectionChild
    float instance_offset[3] WARN;
    /** DNA Collection.flag — COLLECTION_HIDE_VIEWPORT/SELECT/RENDER (2.8+). */
    char flag WARN;
    bool hasFlag WARN;
    /** Owner ID name (Collection.owner_id), empty when null. */
    std::string owner_id;
    int active_exporter_index = 0;
    ListBase exporters; // CollectionExport
    std::shared_ptr<CollectionImport> importer;
    /** Deprecated pre-2.8 layer bitmask (Collection.layer). */
    int layer = 0;
    /** CollectionColorTag: -1 none, 0..7 COLOR_01..COLOR_08. */
    int color_tag = -1;
    /** eCollectionLineArt_Usage bits. */
    int lineart_usage = 0;
    /** eCollectionLineArt_Flags bits. */
    int lineart_flags = 0;
    int lineart_intersection_mask = 0;
    int lineart_intersection_priority = 0;
    BlendFieldSet present;

    Collection() :
            flag(0),
            hasFlag(false) {
        instance_offset[0] = instance_offset[1] = instance_offset[2] = 0.f;
    }
};

// -------------------------------------------------------------------------------
struct World final : ElemBase {
    ID id FAIL;
    /** Cycles/EEVEE world shader tree (Environment Texture -> Background -> World Output). */
    std::shared_ptr<struct bNodeTree> nodetree;
};

// -------------------------------------------------------------------------------
struct MVert final : ElemBase {
    float co[3] FAIL;
    float no[3] FAIL; // read as short and divided through / 32767.f
    char flag;
    int mat_nr WARN;
    int bweight;

    MVert() :
            flag(0), mat_nr(0), bweight(0) {}
};

// -------------------------------------------------------------------------------
struct MEdge final : ElemBase {
    int v1, v2 FAIL;
    char crease, bweight;
    short flag;
};

// -------------------------------------------------------------------------------
struct MLoop final : ElemBase {
    int v, e;
};

// -------------------------------------------------------------------------------
struct MLoopUV final : ElemBase {
    float uv[2];
    int flag;
};

// -------------------------------------------------------------------------------
// Note that red and blue are not swapped, as with MCol
struct MLoopCol final : ElemBase {
    unsigned char r, g, b, a;
};

// -------------------------------------------------------------------------------
struct MPoly final : ElemBase {
    int loopstart;
    int totloop;
    short mat_nr;
    char flag;
};

// -------------------------------------------------------------------------------
struct MTexPoly final : ElemBase {
    Image *tpage;
    char flag, transp;
    short mode, tile, pad;
};

// -------------------------------------------------------------------------------
struct MCol final : ElemBase {
    char r, g, b, a FAIL;
};

// -------------------------------------------------------------------------------
struct MFace final : ElemBase {
    int v1, v2, v3, v4 FAIL;
    int mat_nr FAIL;
    char flag;
};

// -------------------------------------------------------------------------------
struct TFace final : ElemBase {
    float uv[4][2] FAIL;
    int col[4] FAIL;
    char flag;
    short mode;
    short tile;
    short unwrap;
};

// -------------------------------------------------------------------------------
struct MTFace final : ElemBase {
    MTFace() :
            flag(0),
            mode(0),
            tile(0),
            unwrap(0) {
    }

    float uv[4][2] FAIL;
    char flag;
    short mode;
    short tile;
    short unwrap;

    // std::shared_ptr<Image> tpage;
};

// -------------------------------------------------------------------------------
struct MDeformWeight final : ElemBase {
    int def_nr FAIL;
    float weight FAIL;
};

// -------------------------------------------------------------------------------
struct MDeformVert final : ElemBase {
    vector<MDeformWeight> dw WARN;
    int totweight;
};

// -------------------------------------------------------------------------------
constexpr uint32_t MA_RAYMIRROR = 0x40000;
constexpr uint32_t MA_TRANSPARENCY = 0x10000;
constexpr uint32_t MA_RAYTRANSP = 0x20000;
constexpr uint32_t MA_ZTRANSP = 0x00040;

struct Material final : ElemBase {
    ID id FAIL;

    float r, g, b WARN;
    float specr, specg, specb WARN;
    short har;
    float ambr, ambg, ambb WARN;
    float mirr, mirg, mirb;
    float emit WARN;
    float ray_mirror;
    float alpha WARN;
    float ref;
    float translucency;
    int mode;
    /** Material::blend_flag (eMaterial_BlendFlag, Blender 2.8+); only valid when hasBlendFlag. */
    char blend_flag = 0;
    bool hasBlendFlag = false;
    float roughness;
    float darkness;
    float refrac;

    float amb;
    float ang;
    float spectra;
    float spec;
    float zoffs;
    float add;
    float fresnel_mir;
    float fresnel_mir_i;
    float fresnel_tra;
    float fresnel_tra_i;
    float filter;
    float tx_limit;
    float tx_falloff;
    float gloss_mir;
    float gloss_tra;
    float adapt_thresh_mir;
    float adapt_thresh_tra;
    float aniso_gloss_mir;
    float dist_mir;
    float hasize;
    float flaresize;
    float subsize;
    float flareboost;
    float strand_sta;
    float strand_end;
    float strand_ease;
    float strand_surfnor;
    float strand_min;
    float strand_widthfade;
    float sbias;
    float lbias;
    float shad_alpha;
    float param;
    float rms;
    float rampfac_col;
    float rampfac_spec;
    float friction;
    float fh;
    float reflect;
    float fhdist;
    float xyfrict;
    float sss_radius;
    float sss_col;
    float sss_error;
    float sss_scale;
    float sss_ior;
    float sss_colfac;
    float sss_texfac;
    float sss_front;
    float sss_back;

    short material_type;
    short flag;
    short ray_depth;
    short ray_depth_tra;
    short samp_gloss_mir;
    short samp_gloss_tra;
    short fadeto_mir;
    short shade_flag;
    short flarec;
    short starc;
    short linec;
    short ringc;
    short pr_lamp;
    short pr_texture;
    short ml_flag;
    short texco;
    short mapto;
    short ramp_show;
    short pad3;
    short dynamode;
    short pad2;
    short sss_flag;
    short sss_preset;
    short shadowonly_flag;
    short index;
    short vcol_alpha;
    short pad4;

    char seed1;
    char seed2;

    std::shared_ptr<Group> group;

    short diff_shader WARN;
    short spec_shader WARN;

    std::shared_ptr<MTex> mtex[18];

    // Cycles/EEVEE node materials (C6). use_nodes is deprecated in modern DNA but
    // present in older .blend files; nodetree is the authoritative pointer.
    char use_nodes;
    float metallic;
    std::shared_ptr<struct bNodeTree> nodetree;

    /** EEVEE transparency (DNA Material.blend_method / alpha_threshold). Presence only. */
    char blend_method;
    float alpha_threshold;
    bool hasBlendMethod;
    bool hasAlphaThreshold;

    /** EEVEE material settings outside the node tree. Presence only. */
    char surface_render_method = 0;
    char blend_shadow = 0;
    char displacement_method = 0;
    char thickness_mode = 0;
    char volume_intersection_method = 0;
    float refract_depth = 0.f;
    bool hasSurfaceRenderMethod = false;
    bool hasBlendShadow = false;
    bool hasDisplacementMethod = false;
    bool hasThicknessMode = false;
    bool hasVolumeIntersectionMethod = false;
    bool hasRefractDepth = false;

    /** Grease Pencil stroke/fill textures (DNA Material.gp_style). */
    std::shared_ptr<struct MaterialGPencilStyle> gp_style;
};

/** Subset of DNA MaterialGPencilStyle - fill/stroke Image pointers only. */
struct MaterialGPencilStyle final : ElemBase {
    std::shared_ptr<Image> sima; // stroke texture
    std::shared_ptr<Image> ima; // fill texture
};

/** DNA GreasePencil (GP3 / OB_GREASE_PENCIL) - materials + packed GP textures. */
struct GreasePencil final : ElemBase {
    ID id FAIL;
    /** DNA Material **material_array (same double-pointer pattern as Mesh::mat). */
    vector<std::shared_ptr<Material>> material_array WARN;
    short material_array_size WARN;

    GreasePencil() :
            material_array_size(0) {}
};

// -------------------------------------------------------------------------------
/** DNA VolumeRender (embedded in Volume). */
struct VolumeRender final : ElemBase {
    int precision = 0, space = 0;
    float step_size = 0.f, clipping = 0.f;
    BlendFieldSet present;
};

/** DNA VolumeDisplay (embedded in Volume). */
struct VolumeDisplay final : ElemBase {
    float density = 0.f, slice_depth = 0.f;
    int wireframe_type = 0, wireframe_detail = 0, interpolation_method = 0, axis_slice_method = 0, slice_axis = 0;
    BlendFieldSet present;
};

/** DNA Volume (OB_VOLUME object data): every authored field; runtime/cache pointers are skipped. */
struct Volume final : ElemBase {
    ID id FAIL;
    char filepath[1024] = {};
    bool hasPackedFile = false;
    char is_sequence = 0, sequence_mode = 0;
    int frame_start = 0, frame_duration = 0, frame_offset = 0, flag = 0, active_grid = 0;
    /** DNA Material **mat (same double-pointer pattern as Mesh::mat). */
    vector<std::shared_ptr<Material>> mat;
    short totcol = 0;
    VolumeRender render;
    VolumeDisplay display;
    char velocity_grid[64] = {};
    char velocity_unit = 0;
    float velocity_scale = 0.f;
    BlendFieldSet present;
};

// -------------------------------------------------------------------------------
/** Subset of DNA bNodeStack (legacy socket values; still written in old files). */
struct bNodeStack final : ElemBase {
    float vec[4];
    float min, max;
};

/** Subset of DNA bNodeSocketValueFloat / RGBA / Vector (default_value pointee). */
struct bNodeSocketValueFloat final : ElemBase {
    int subtype;
    float value;
};

/** DNA bNodeSocketValueInt - SOCK_INT default_value (Repeat Input Iterations, etc.). */
struct bNodeSocketValueInt final : ElemBase {
    int subtype;
    int value;
    int min;
    int max;
};

struct bNodeSocketValueRGBA final : ElemBase {
    float value[4];
};

/** DNA bNodeSocketValueVector - ShaderNodeMapping Location/Rotation/Scale, etc. */
struct bNodeSocketValueVector final : ElemBase {
    int subtype;
    float value[4];
    int dimensions;

    bNodeSocketValueVector() :
            subtype(0),
            dimensions(0) {
        value[0] = value[1] = value[2] = value[3] = 0.f;
    }
};

struct bNodeSocketValueString final : ElemBase {
    int subtype;
    char value[1024];

    bNodeSocketValueString() :
            subtype(0) {
        value[0] = '\0';
    }
};

/** DNA bNodeSocketValueBoolean - SOCK_BOOLEAN default_value. */
struct bNodeSocketValueBoolean final : ElemBase {
    char value;
    bool hasValue = false;

    bNodeSocketValueBoolean() :
            value(0) {}
};

/** DNA bNodeSocketValueRotation - SOCK_ROTATION default_value (Euler XYZ). */
struct bNodeSocketValueRotation final : ElemBase {
    float value_euler[3];
    bool hasValueEuler = false;

    bNodeSocketValueRotation() {
        value_euler[0] = value_euler[1] = value_euler[2] = 0.f;
    }
};

/** DNA bNodeSocketValueMenu - SOCK_MENU default_value. */
struct bNodeSocketValueMenu final : ElemBase {
    int value;
    bool hasValue = false;

    bNodeSocketValueMenu() :
            value(0) {}
};

/** Subset of DNA NodeShaderUVMap (bNode.storage for ShaderNodeUVMap). */
struct NodeShaderUVMap final : ElemBase {
    char uv_map[64];

    NodeShaderUVMap() {
        memset(uv_map, 0, sizeof uv_map);
    }
};

/**
 * DNA TexMapping (pre-2.81 ShaderNodeMapping storage).
 * Blender 2.81+ moved loc/rot/size onto Location/Rotation/Scale sockets;
 * older .blend files still keep TexMapping in bNode.storage.
 */
struct TexMapping final : ElemBase {
    float loc[3];
    float rot[3];
    float size[3];
    int flag;
    int projx, projy, projz;
    char mapping;
    int type;
    float min[3];
    float max[3];
    /** Derived 4x4 matrix stored in DNA (TexMapping.mat). */
    float mat[4][4];
    /** DNA TexMapping.ob - ID name of the referenced object (empty when null). */
    std::string ob;

    TexMapping() :
            flag(0), projx(0), projy(0), projz(0), mapping(0), type(0) {
        loc[0] = loc[1] = loc[2] = 0.f;
        rot[0] = rot[1] = rot[2] = 0.f;
        size[0] = size[1] = size[2] = 1.f;
        min[0] = min[1] = min[2] = 0.f;
        max[0] = max[1] = max[2] = 0.f;
        memset(mat, 0, sizeof mat);
    }
};

/** DNA NodeTexMusgrave (legacy ShaderNodeTexMusgrave storage). */
struct NodeTexMusgrave final : ElemBase {
    int musgrave_type;
    int dimensions;

    NodeTexMusgrave() :
            musgrave_type(0),
            dimensions(0) {}
};

/**
 * DNA NodeShaderMix (bNode.storage for ShaderNodeMix).
 * blend_type is MA_RAMP_* when data_type is color (SOCK_RGBA); custom1 on the
 * node is the socket data_type, not the blend mode.
 */
struct NodeShaderMix final : ElemBase {
    short data_type; // DNA short eNodeSocketDatatype
    char factor_mode;
    char clamp_factor;
    char clamp_result;
    char blend_type;
    bool hasDataType = false;
    bool hasFactorMode = false;
    bool hasClampFactor = false;
    bool hasClampResult = false;
    bool hasBlendType = false;

    NodeShaderMix() :
            data_type(0),
            factor_mode(0),
            clamp_factor(0),
            clamp_result(0),
            blend_type(0) {}
};

/** DNA NodeMapRange (bNode.storage for ShaderNodeMapRange). */
struct NodeMapRange final : ElemBase {
    char data_type; // eCustomDataType (file SDNA uchar)
    char interpolation_type; // NODE_MAP_RANGE_*
    char clamp;
    bool hasDataType = false;
    bool hasInterpolationType = false;
    bool hasClamp = false;

    NodeMapRange() :
            data_type(0),
            interpolation_type(0),
            clamp(0) {}
};

/** DNA NodeShaderOutputAOV (bNode.storage for ShaderNodeOutputAOV). */
struct NodeShaderOutputAOV final : ElemBase {
    char name[64];

    NodeShaderOutputAOV() {
        memset(name, 0, sizeof name);
    }
};

/** DNA NodeShaderAttribute (bNode.storage for ShaderNodeAttribute). */
struct NodeShaderAttribute final : ElemBase {
    char name[256];
    int type;

    NodeShaderAttribute() :
            type(0) {
        memset(name, 0, sizeof name);
    }
};

/** Subset of DNA ColorBand / CBData (ShaderNodeValToRGB storage). */
struct CBData final : ElemBase {
    float r, g, b, a, pos;
    int cur;

    CBData() :
            r(0), g(0), b(0), a(0), pos(0), cur(0) {}
};

struct ColorBand final : ElemBase {
    short tot;
    short cur;
    char ipotype;
    char ipotype_hue;
    char color_mode;
    CBData data[32];

    ColorBand() :
            tot(0), cur(0), ipotype(0), ipotype_hue(0), color_mode(0) {}
};

/** DNA ColorMapping (NodeTexBase.color_mapping). */
struct ColorMapping final : ElemBase {
    ColorBand coba;
    float bright, contrast, saturation;
    int flag;
    float blend_color[3];
    float blend_factor;
    int blend_type;

    ColorMapping() :
            bright(0.f), contrast(0.f), saturation(0.f), flag(0), blend_factor(0.f), blend_type(0) {
        blend_color[0] = blend_color[1] = blend_color[2] = 0.f;
    }
};

/** DNA ImageUser (NodeTexImage / NodeTexEnvironment .iuser). */
struct ImageUser final : ElemBase {
    int framenr, frames, offset, sfra;
    char cycl, multiview_eye;
    short pass;
    int tile;
    short multi_index, view, layer;
    int flag;
    /** DNA ImageUser.scene - ID name of the referenced scene (empty when null). */
    std::string scene;

    ImageUser() :
            framenr(0), frames(0), offset(0), sfra(0), cycl(0), multiview_eye(0), pass(0), tile(0), multi_index(0), view(0), layer(0), flag(0) {}
};

/**
 * DNA NodeTexBase (tex_mapping + color_mapping) shared by every Shader texture node
 * storage. Flattened: `hasBase` is false when the SDNA has no `base` member.
 */
struct NodeTexBaseData {
    bool hasBase{ false };
    TexMapping tex_mapping;
    ColorMapping color_mapping;
};

/**
 * DNA NodeTexNoise (bNode.storage for ShaderNodeTexNoise).
 * `type` is SHD_NOISE_MULTIFRACTAL..HETERO_TERRAIN (same ints as SHD_MUSGRAVE_*).
 */
struct NodeTexNoise final : ElemBase {
    NodeTexBaseData base;
    int dimensions;
    char type; // DNA uint8 SHD_NOISE_* / SHD_MUSGRAVE_*
    char normalize;
    bool hasDimensions = false;
    bool hasType = false;
    bool hasNormalize = false;

    NodeTexNoise() :
            dimensions(0),
            type(0),
            normalize(0) {}
};

/** DNA NodeTexImage (ShaderNodeTexImage storage). */
struct NodeTexImage final : ElemBase {
    NodeTexBaseData base;
    ImageUser iuser;
    int color_space, projection, interpolation, extension;
    float projection_blend;

    NodeTexImage() :
            color_space(0), projection(0), interpolation(0), extension(0), projection_blend(0.f) {}
};

/** DNA NodeTexEnvironment (ShaderNodeTexEnvironment storage). */
struct NodeTexEnvironment final : ElemBase {
    NodeTexBaseData base;
    ImageUser iuser;
    int color_space, projection, interpolation;

    NodeTexEnvironment() :
            color_space(0), projection(0), interpolation(0) {}
};

/** DNA NodeTexGradient. */
struct NodeTexGradient final : ElemBase {
    NodeTexBaseData base;
    int gradient_type;

    NodeTexGradient() :
            gradient_type(0) {}
};

/** DNA NodeTexVoronoi. */
struct NodeTexVoronoi final : ElemBase {
    NodeTexBaseData base;
    int dimensions, feature, distance, normalize, coloring;

    NodeTexVoronoi() :
            dimensions(0), feature(0), distance(0), normalize(0), coloring(0) {}
};

/** DNA NodeTexWave. */
struct NodeTexWave final : ElemBase {
    NodeTexBaseData base;
    int wave_type, bands_direction, rings_direction, wave_profile;

    NodeTexWave() :
            wave_type(0), bands_direction(0), rings_direction(0), wave_profile(0) {}
};

/** DNA NodeTexMagic. */
struct NodeTexMagic final : ElemBase {
    NodeTexBaseData base;
    int depth;

    NodeTexMagic() :
            depth(0) {}
};

/** DNA NodeTexChecker (base only). */
struct NodeTexChecker final : ElemBase {
    NodeTexBaseData base;
};

/** DNA NodeTexBrick. */
struct NodeTexBrick final : ElemBase {
    NodeTexBaseData base;
    int offset_freq, squash_freq;
    float offset, squash;

    NodeTexBrick() :
            offset_freq(0), squash_freq(0), offset(0.f), squash(0.f) {}
};

/** DNA NodeTexSky. */
struct NodeTexSky final : ElemBase {
    NodeTexBaseData base;
    int sky_model;
    float sun_direction[3];
    float turbidity, ground_albedo, sun_size, sun_intensity, sun_elevation, sun_rotation, altitude,
            air_density, aerosol_density, ozone_density;
    char sun_disc;
    bool hasSkyModel = false;
    bool hasSunSize = false;
    bool hasAerosolDensity = false;
    bool hasDustDensity = false;

    NodeTexSky() :
            sky_model(0), turbidity(0.f), ground_albedo(0.f), sun_size(0.f), sun_intensity(0.f), sun_elevation(0.f), sun_rotation(0.f), altitude(0.f), air_density(0.f), aerosol_density(0.f), ozone_density(0.f), sun_disc(0) {
        sun_direction[0] = sun_direction[1] = 0.f;
        sun_direction[2] = 1.f;
    }
};

/** DNA NodeTexGabor. */
struct NodeTexGabor final : ElemBase {
    NodeTexBaseData base;
    int type;

    NodeTexGabor() :
            type(0) {}
};

/** DNA NodeShaderNormalMap. */
struct NodeShaderNormalMap final : ElemBase {
    int space;
    char uv_map[64];
    char convention, base;

    NodeShaderNormalMap() :
            space(0), convention(0), base(0) {
        memset(uv_map, 0, sizeof uv_map);
    }
};

/** DNA NodeFrame (NodeFrame bNode.storage). */
struct NodeFrame final : ElemBase {
    short flag, label_size;

    NodeFrame() :
            flag(0), label_size(0) {}
};

/** Subset of DNA bNodeSocket. */
struct bNodeSocket final : ElemBase {
    std::shared_ptr<ElemBase> next WARN;
    char name[64];
    char identifier[64];
    char idname[64];
    short type;
    short flag; // eNodeSocketFlag (SOCK_HIDDEN, SOCK_UNAVAIL, SOCK_MULTI_INPUT, ...)
    std::shared_ptr<ElemBase> default_value; // runtime-typed (Float/RGBA/...)
    bNodeStack ns;

    bNodeSocket() :
            type(0),
            flag(0),
            ns() {
        memset(name, 0, sizeof name);
        memset(identifier, 0, sizeof identifier);
        memset(idname, 0, sizeof idname);
        ns.vec[0] = ns.vec[1] = ns.vec[2] = ns.vec[3] = 0.f;
        ns.min = ns.max = 0.f;
    }
};

/** Subset of DNA bNode (shader nodes for C6 Principled/Glass/Glossy flatten). */
struct bNode final : ElemBase {
    std::shared_ptr<ElemBase> next WARN;
    ListBase inputs;
    ListBase outputs;
    char name[64];
    char idname[64];
    short type; // DNA "type" / "type_legacy"
    short custom1; // MixRGB blend type (MA_RAMP_*), Output SHD_OUTPUT_*, ShaderNodeMix data_type
    short custom2; // MixRGB SHD_MIXRGB_USE_ALPHA / SHD_MIXRGB_CLAMP, etc.
    int flag; // DNA eNode_Flag (NODE_DO_OUTPUT, NODE_MUTED, ...)
    /** Assimp Presence: DNA field existed (not Blender SDNA names). */
    bool hasCustom1;
    bool hasCustom2;
    bool hasFlag;
    std::shared_ptr<ElemBase> id; // e.g. Image* for ShaderNodeTexImage
    /** Editor data as stored (Presence flags: DNA field existed). */
    char label[64];
    std::shared_ptr<ElemBase> parent; // frame node
    float location[2];
    float width;
    float height;
    bool hasLabel;
    bool hasLocation;
    bool hasSize;
    /** DNA bNode.id raw pointer was non-zero (ID referenced even if it did not resolve to a hull). */
    bool idPtrSet = false;
    std::shared_ptr<ElemBase> storage; // e.g. NodeShaderUVMap for ShaderNodeUVMap
    /** Raw bNode.storage address and owning ID scope (0 = unset). */
    uint64_t storageAddr = 0;
    uint64_t storageScope = 0;
    /** CurveMapping nodes: complete DNA dump of storage as JSON text (empty = not dumped). */
    std::string curveMappingJson;
    /** Raw bNode.id address (0 = unset). */
    uint64_t idAddr = 0;
    /** ShaderNodeScript: DNA dump of NodeShaderScript storage plus the referenced Text source as JSON (empty = none). */
    std::string scriptJson;
    /** All scalar/embedded bNode DNA fields plus prop and panel_states as JSON (empty = none). */
    std::string nodeDnaJson;
    /** Storage struct without a typed converter: complete DNA dump as JSON (empty = none). */
    std::string storageDumpJson;

    bNode() {
        memset(name, 0, sizeof name);
        memset(idname, 0, sizeof idname);
        type = 0;
        custom1 = 0;
        custom2 = 0;
        flag = 0;
        hasCustom1 = false;
        hasCustom2 = false;
        hasFlag = false;
        memset(label, 0, sizeof label);
        location[0] = location[1] = 0.f;
        width = height = 0.f;
        hasLabel = hasLocation = hasSize = false;
    }
};

/** Subset of DNA bNodeLink. */
struct bNodeLink final : ElemBase {
    std::shared_ptr<ElemBase> next WARN;
    std::shared_ptr<ElemBase> fromnode;
    std::shared_ptr<ElemBase> tonode;
    std::shared_ptr<ElemBase> fromsock;
    std::shared_ptr<ElemBase> tosock;
    int flag = 0; // eNodeLinkFlag: NODE_LINK_VALID=2, NODE_LINK_MUTED=16
    bool hasFlag = false;
};

/** Subset of DNA bNodeTree (Material.nodetree / NodesModifierData.node_group). */
struct bNodeTree final : ElemBase {
    ID id;
    ListBase nodes;
    ListBase links;
    /** Group interface sockets (GN modifier Input_* label map). */
    ListBase inputs WARN;
};

/*
CustomDataLayer — DNA sizes evolve; Convert uses file DNA offsets.
MAX_CUSTOMDATA_LAYER_NAME = 68 (DNA_customdata_types.h).
*/
struct CustomDataLayer final : ElemBase {
    int type;
    int offset;
    int flag;
    int active;
    int active_rnd;
    int active_clone;
    int active_mask;
    int uid;
    char name[68];
    std::shared_ptr<ElemBase> data; // DNA struct array or RawCustomData for CD_PROP_*
    Pointer data_ptr; // *data old address (for scoped re-read / debug)
    size_t data_count = 0; // FileBlockHead.num for *data when the pointer resolves

    CustomDataLayer() :
            type(0),
            offset(0),
            flag(0),
            active(0),
            active_rnd(0),
            active_clone(0),
            active_mask(0),
            uid(0),
            data(nullptr) {
        memset(name, 0, sizeof name);
        data_ptr.val = 0;
    }
};

/*
CustomData — typemap length follows CD_NUMTYPES in the file (53 in Blender 4.x).
*/
struct CustomData final : ElemBase {
    vector<std::shared_ptr<struct CustomDataLayer>> layers;
    int typemap[64]; // >= CD_NUMTYPES (53); ReadFieldArray copies min(file,64)
    int totlayer;
    int maxlayer;
    int totsize;
};

// -------------------------------------------------------------------------------
struct Mesh final : ElemBase {
    ID id FAIL;

    int totface FAIL;
    int totedge FAIL;
    int totvert FAIL;
    int totloop;
    int totpoly;

    short subdiv;
    short subdivr;
    short subsurftype;
    short smoothresh;
    /** Authored auto-smooth angle as stored (radians since 2.7x, degrees in older files). */
    float smoothreshF = 0.f;
    bool hasSmoothresh = false;
    /** True when the DNA field is a short (degrees), false for float (radians). */
    bool smoothreshIsDegrees = false;
    /** DNA Mesh.flag (ME_AUTOSMOOTH_LEGACY = 1 << 5). */
    int flag = 0;
    bool hasFlag = false;

    vector<MFace> mface FAIL;
    vector<MTFace> mtface;
    vector<TFace> tface;
    vector<MVert> mvert FAIL;
    vector<MEdge> medge WARN;
    vector<MLoop> mloop;
    vector<MLoopUV> mloopuv;
    vector<MLoopCol> mloopcol;
    vector<MPoly> mpoly;
    vector<MTexPoly> mtpoly;
    vector<MDeformVert> dvert;
    vector<MCol> mcol;
    /** DNA Mesh.vertex_group_names (Blender 2.8+ moved from Object.defbase). */
    ListBase vertex_group_names;
    /** DNA Mesh.key - shape keys. */
    std::shared_ptr<struct Key> key WARN;

    vector<std::shared_ptr<Material>> mat FAIL;

    struct CustomData vdata;
    struct CustomData edata;
    struct CustomData fdata;
    struct CustomData pdata;
    struct CustomData ldata;

    // Blender 5+ AttributeStorage (filled during Convert; used to hydrate classic arrays)
    Pointer poly_offset_ptr;
    vector<int> poly_offset_indices;
    Pointer attribute_dna_ptr;
    int attribute_dna_num = 0;
    // ME block `old` (FileDatabase::active_id_scope during Convert) for per-ID DATA lookup.
    Pointer blend_id_address;
};

/** DNA subset of blender::AttributeStorage (DNA_attribute_types.h, file read only). */
struct AttributeStorageDna final : ElemBase {
    Pointer dna_attributes; // Attribute *dna_attributes
    int dna_attributes_num = 0;
    // char _pad[4]; runtime* - ignored
};

// -------------------------------------------------------------------------------
struct Library final : ElemBase {
    ID id FAIL;

    char name[MaxNameLen] WARN;
    char filename[MaxNameLen] WARN;
    Library *parent WARN;

    Library() :
            parent(nullptr) {}
};

// -------------------------------------------------------------------------------
/** Subset of DNA GPUDOFSettings (legacy Camera.gpu_dof). */
struct GPUDOFSettings final : ElemBase {
    float focus_distance WARN;
    float fstop WARN;
    float focal_length WARN;
    float sensor WARN;
    float rotation WARN;
    float ratio WARN;
    int num_blades WARN;

    GPUDOFSettings() :
            focus_distance(0.f), fstop(0.f), focal_length(0.f), sensor(0.f), rotation(0.f), ratio(0.f), num_blades(0) {}
};

/** Subset of DNA CameraDOFSettings (Camera.dof, Blender 2.8+). */
/** DNA CameraDOFSettings — full scalar/array Presence (0al70). */
/** DNA SPHFluidSettings — Presence via present set (file SDNA). */
struct SPHFluidSettings final : ElemBase {
    float radius = 0.f;
    float spring_k = 0.f;
    float rest_length = 0.f;
    float plasticity_constant = 0.f;
    float yield_ratio = 0.f;
    float plasticity_balance = 0.f;
    float yield_balance = 0.f;
    float viscosity_omega = 0.f;
    float viscosity_beta = 0.f;
    float stiffness_k = 0.f;
    float stiffness_knear = 0.f;
    float rest_density = 0.f;
    float buoyancy = 0.f;
    int flag = 0;
    int spring_frames = 0;
    short solver = 0;
    BlendFieldSet present;
};

/** DNA BoidSettings — Presence via present set (file SDNA). */
struct BoidSettings final : ElemBase {
    int options = 0;
    int last_state_id = 0;
    float landing_smoothness = 0.f;
    float height = 0.f;
    float banking = 0.f;
    float pitch = 0.f;
    float health = 0.f;
    float aggression = 0.f;
    float strength = 0.f;
    float accuracy = 0.f;
    float range = 0.f;
    float air_min_speed = 0.f;
    float air_max_speed = 0.f;
    float air_max_acc = 0.f;
    float air_max_ave = 0.f;
    float air_personal_space = 0.f;
    float land_jump_speed = 0.f;
    float land_max_speed = 0.f;
    float land_max_acc = 0.f;
    float land_max_ave = 0.f;
    float land_personal_space = 0.f;
    float land_stick_force = 0.f;
    BlendFieldSet present;
};

/** DNA PhysicsSettings — Presence via present set (file SDNA). */
struct PhysicsSettings final : ElemBase {
    float gravity[3] = {};
    int flag = 0;
    int quick_cache_step = 0;
    BlendFieldSet present;
};

/** DNA CameraStereoSettings — Presence via present set (file SDNA). */
struct CameraStereoSettings final : ElemBase {
    float interocular_distance = 0.f;
    float convergence_distance = 0.f;
    short convergence_mode = 0;
    short pivot = 0;
    short flag = 0;
    float pole_merge_angle_from = 0.f;
    float pole_merge_angle_to = 0.f;
    BlendFieldSet present;
};

/** DNA ColorManagedDisplaySettings — Presence via present set (file SDNA). */
struct ColorManagedDisplaySettings final : ElemBase {
    char display_device[64] = {};
    char emulation = '\0';
    BlendFieldSet present;
};

/** DNA ColorManagedColorspaceSettings — Presence via present set (file SDNA). */
struct ColorManagedColorspaceSettings final : ElemBase {
    char name[64] = {};
    BlendFieldSet present;
};

/** DNA DynamicPaintBrushSettings — Presence via present set (file SDNA). */
struct DynamicPaintBrushSettings final : ElemBase {
    int flags = 0;
    int collision = 0;
    float r = 0.f;
    float g = 0.f;
    float b = 0.f;
    float alpha = 0.f;
    float wetness = 0.f;
    float particle_radius = 0.f;
    float particle_smooth = 0.f;
    float paint_distance = 0.f;
    short proximity_falloff = 0;
    short wave_type = 0;
    short ray_dir = 0;
    float wave_factor = 0.f;
    float wave_clamp = 0.f;
    float max_velocity = 0.f;
    float smudge_strength = 0.f;
    std::shared_ptr<ColorBand> paint_ramp;
    std::shared_ptr<ColorBand> vel_ramp;
    std::string psysName;
    BlendFieldSet present;
};

/** DNA DynamicPaintSurface (canvas.surfaces). */
struct DynamicPaintSurface final : ElemBase {
    std::shared_ptr<DynamicPaintSurface> next;
    std::string brushGroupName;
    std::shared_ptr<PointCache> pointcache;
    char name[64] = {};
    short format = 0;
    short type = 0;
    short disp_type = 0;
    short image_fileformat = 0;
    short effect_ui = 0;
    short init_color_type = 0;
    int flags = 0;
    int effect = 0;
    int image_resolution = 0;
    int substeps = 0;
    int start_frame = 0;
    int end_frame = 0;
    float init_color[4] = {};
    char init_layername[68] = {};
    int dry_speed = 0;
    int diss_speed = 0;
    float color_dry_threshold = 0.f;
    float depth_clamp = 0.f;
    float disp_factor = 0.f;
    float spread_speed = 0.f;
    float color_spread_speed = 0.f;
    float shrink_speed = 0.f;
    float drip_vel = 0.f;
    float drip_acc = 0.f;
    float influence_scale = 0.f;
    float radius_scale = 0.f;
    float wave_damping = 0.f;
    float wave_speed = 0.f;
    float wave_timescale = 0.f;
    float wave_spring = 0.f;
    float wave_smoothness = 0.f;
    char uvlayer_name[68] = {};
    char image_output_path[1024] = {};
    char output_name[68] = {};
    char output_name2[68] = {};
    BlendFieldSet present;
};

/** DNA DynamicPaintCanvasSettings — Presence via present set (file SDNA). */
struct DynamicPaintCanvasSettings final : ElemBase {
    short active_sur = 0;
    short flags = 0;
    char error[64] = {};
    std::vector<DynamicPaintSurface> surfaces;
    BlendFieldSet present;
};

struct CameraDOFSettings final : ElemBase {
    enum Flag { Flag_Enabled = (1 << 0) };
    Object *focus_object = nullptr;
    char focus_subtarget[64] = {};
    float focus_distance = 0.f;
    float aperture_fstop = 0.f;
    float aperture_rotation = 0.f;
    float aperture_ratio = 0.f;
    int aperture_blades = 0;
    short flag = 0;
    BlendFieldSet present;
};

struct Camera : ElemBase {
    enum Type {
        Type_PERSP = 0,
        Type_ORTHO = 1
    };

    ID id FAIL;

    Type type, flag WARN;
    float lens WARN;
    float sensor_x WARN; // film width (mm) - not screen aspect
    float sensor_y WARN; // film height (mm) - not screen aspect
    float ortho_scale WARN; // Blender full ortho scale (Presence; not typed half-width)
    float shiftx WARN, shifty WARN; // lens shift (fraction of the larger film dimension)
    int sensor_fit WARN; // eCamera_SensorFit: 0 AUTO, 1 HORIZONTAL, 2 VERTICAL
    bool hasShift = false, hasSensorFit = false; // set only when the file's SDNA carries the field
    float clipsta, clipend;
    /** Legacy pre-2.8 DOF focus Object (*dof_ob). Tiger-era files. */
    std::shared_ptr<Object> dof_ob WARN;
    GPUDOFSettings gpu_dof WARN;
    CameraDOFSettings dof WARN;
    CameraStereoSettings stereo WARN;
    bool hasStereo = false;

    Camera() :
            type(Type_PERSP), flag(Type_PERSP), lens(0.f), sensor_x(0.f), sensor_y(0.f), ortho_scale(0.f), shiftx(0.f), shifty(0.f), sensor_fit(0), clipsta(0.f), clipend(0.f) {}
};

// -------------------------------------------------------------------------------
struct Lamp final : ElemBase {

    enum FalloffType {
        FalloffType_Constant = 0x0,
        FalloffType_InvLinear = 0x1,
        FalloffType_InvSquare = 0x2
        //,FalloffType_Curve    = 0x3
        //,FalloffType_Sliders  = 0x4
    };

    enum Type {
        Type_Local = 0x0,
        Type_Sun = 0x1,
        Type_Spot = 0x2,
        Type_Hemi = 0x3,
        Type_Area = 0x4
        //,Type_YFPhoton    = 0x5
    };

    ID id FAIL;
    // AnimData *adt;

    Type type FAIL;
    short flags = 0;
    bool hasFlags = false;

    // int mode;

    short colormodel = 0, totex = 0;
    float r = 0.f, g = 0.f, b = 0.f, k = 0.f;
    bool hasColor = false;
    bool hasK = false;
    // float shdwr, shdwg, shdwb;

    float energy = 0.f, dist = 0.f, spotsize = 0.f, spotblend = 0.f;
    bool hasEnergy = false;
    /**
     * DNA Light.energy_deprecated (pre-400.9 source for RNA Light.energy).
     * Presence only when SDNA has the field — legacy Lamp uses `energy` alone.
     */
    float energy_deprecated = 0.f;
    bool hasEnergyDeprecated = false;
    bool hasDist = false;
    bool hasSpotSize = false;
    bool hasSpotBlend = false;
    // float haint;

    float constant_coefficient = 0.f;
    float linear_coefficient = 0.f;
    float quadratic_coefficient = 0.f;
    bool hasAttCoeff = false;

    float att1 = 0.f, att2 = 0.f;
    bool hasAtt1 = false;
    bool hasAtt2 = false;
    // struct CurveMapping *curfalloff;
    FalloffType falloff_type = FalloffType_Constant;
    bool hasFalloff = false;

    // float clipsta, clipend, shadspotsize;
    // float bias, soft, compressthresh;
    // short bufsize, samp, buffers, filtertype;
    // char bufflag, buftype;

    // short ray_samp, ray_sampy, ray_sampz;
    // short ray_samp_type;
    short area_shape = 0;
    float area_size = 0.f, area_sizey = 0.f, area_sizez = 0.f;
    bool hasAreaShape = false;
    bool hasAreaSize = false;
    // float adapt_thresh;
    // short ray_samp_method;

    // short texact, shadhalostep;

    // short sun_effect_type;
    // short skyblendtype;
    // float horizon_brightness;
    // float spread;
    float sun_brightness;
    /** DNA Light/Lamp.sun_angle (radians); Presence only when SDNA has the field. */
    float sun_angle = 0.f;
    bool hasSunAngle = false;
    /**
     * 0al17: DNA Light.radius (RNA shadow_soft_size). Presence only when SDNA
     * has `radius` — do not map legacy Lamp.soft (shadow-buffer soft, different meaning).
     */
    float radius = 0.f;
    bool hasRadius = false;
    /** DNA Light.exposure — strength × exp2(exposure). Absent on pre-2.8 Lamp. */
    float exposure = 0.f;
    bool hasExposure = false;
    /** DNA Light/Lamp.mode — LA_SHADOW (1<<0), LA_UNNORMALIZED (1<<25). */
    int mode = 0;
    bool hasMode = false;
    // float sun_size;
    // float backscattered_light;
    // float sun_intensity;
    // float atm_turbidity;
    // float atm_inscattering_factor;
    // float atm_extinction_factor;
    // float atm_distance_factor;
    // float skyblendfac;
    // float sky_exposure;
    // short sky_colorspace;

    // int YF_numphotons, YF_numsearch;
    // short YF_phdepth, YF_useqmc, YF_bufsize, YF_pad;
    // float YF_causticblur, YF_ltradius;

    // float YF_glowint, YF_glowofs;
    // short YF_glowtype, YF_pad2;

    // struct Ipo *ipo;
    // struct MTex *mtex[18];
    //  short pr_texture;

    // struct PreviewImage *preview;
    /** Cycles/EEVEE light shader tree (ShaderNodeOutputLight). DNA Light/Lamp.nodetree. */
    std::shared_ptr<struct bNodeTree> nodetree;
};

/** DNA FreestyleLineStyle (ID_LS) - shader tree for ShaderNodeOutputLineStyle. */
struct FreestyleLineStyle final : ElemBase {
    ID id FAIL;
    std::shared_ptr<struct bNodeTree> nodetree;
};

// -------------------------------------------------------------------------------
struct ModifierData final : ElemBase {
    enum ModifierType {
#include "BlenderModifierEnum.inc"
    };

    std::shared_ptr<ElemBase> next WARN;
    ElemBase *prev WARN;

    int type, mode;
    char name[32];

    ModifierData() :
            prev(nullptr),
            type(0),
            mode(0) {
        memset(name, 0, sizeof name);
    }
};

// ------------------------------------------------------------------------------------------------
struct SharedModifierData : ElemBase {
    ModifierData modifier;
};

// ------------------------------------------------------------------------------------------------
/** Hull for every blender *ModifierData DNA type except Subsurf/Mirror/Fluid (specialized). */
struct GenericModifierData final : SharedModifierData {};

/** DNA ArmatureModifierData - armature Object* for skinning bind. */
struct ArmatureModifierData final : SharedModifierData {
    Object *object;
    char defgrp_name[64];
    /** DNA ArmatureModifierData.deformflag (eArmature_DeformFlag). Omit when unread. */
    short deformflag = 0;
    bool hasDeformflag = false;

    ArmatureModifierData() :
            object(nullptr) {
        memset(defgrp_name, 0, sizeof defgrp_name);
    }
};

/** DNA bConstraint header. Constraint eval stays Host; Presence only. */
struct bConstraint final : ElemBase {
    std::shared_ptr<bConstraint> next WARN;
    short type = 0;
    short flag = 0;
    char name[64];

    bConstraint() {
        memset(name, 0, sizeof name);
    }
};

/** DNA bPoseChannel - pose bone; constraints[] is Host deform Presence. */
struct bPoseChannel final : ElemBase {
    std::shared_ptr<bPoseChannel> next WARN;
    ListBase constraints; // bConstraint
    char name[64];

    bPoseChannel() {
        memset(name, 0, sizeof name);
    }
};

/** DNA bPose - Object.pose. */
struct bPose final : ElemBase {
    ListBase chanbase; // bPoseChannel
};

/** Subset of blender DNA FluidDomainSettings - cache paths for Host Flow/VDB. */
/** DNA FluidDomainSettings — full scalar/array Presence (0al70). */
struct FluidDomainSettings final : ElemBase {
    enum DomainType { Domain_Gas = 0,
        Domain_Liquid = 1 };
    enum FileFormat { File_Uni = 0,
        File_OpenVdb = 1,
        File_Raw = 2 };
    enum OpenVdbDepth { Vdb_Full = 0,
        Vdb_Half = 1,
        Vdb_Mini = 2 };
    float p0[3] = {};
    float p1[3] = {};
    float dp0[3] = {};
    float cell_size[3] = {};
    float global_size[3] = {};
    float prev_loc[3] = {};
    int shift[3] = {};
    float shift_f[3] = {};
    float obj_shift_f[3] = {};
    float imat[4][4] = {};
    float obmat[4][4] = {};
    float fluidmat[4][4] = {};
    float fluidmat_wt[4][4] = {};
    int base_res[3] = {};
    int res_min[3] = {};
    int res_max[3] = {};
    int res[3] = {};
    int total_cells = 0;
    float dx = 0.f;
    float scale = 0.f;
    int boundary_width = 0;
    float gravity_final[3] = {};
    int adapt_margin = 0;
    int adapt_res = 0;
    float adapt_threshold = 0.f;
    int maxres = 0;
    int solver_res = 0;
    int border_collisions = 0;
    int flags = 0;
    float gravity[3] = {};
    int active_fields = 0;
    short type = 0;
    float alpha = 0.f;
    float beta = 0.f;
    int diss_speed = 0;
    float vorticity = 0.f;
    float active_color[3] = {};
    int highres_sampling = 0;
    float burning_rate = 0.f;
    float flame_smoke = 0.f;
    float flame_vorticity = 0.f;
    float flame_ignition = 0.f;
    float flame_max_temp = 0.f;
    float flame_smoke_color[3] = {};
    float noise_strength = 0.f;
    float noise_pos_scale = 0.f;
    float noise_time_anim = 0.f;
    int res_noise[3] = {};
    int noise_scale = 0;
    float particle_randomness = 0.f;
    int particle_number = 0;
    int particle_minimum = 0;
    int particle_maximum = 0;
    float particle_radius = 0.f;
    float particle_band_width = 0.f;
    float fractions_threshold = 0.f;
    float fractions_distance = 0.f;
    float flip_ratio = 0.f;
    int sys_particle_maximum = 0;
    short simulation_method = 0;
    float viscosity_value = 0.f;
    float surface_tension = 0.f;
    float viscosity_base = 0.f;
    int viscosity_exponent = 0;
    float mesh_concave_upper = 0.f;
    float mesh_concave_lower = 0.f;
    float mesh_particle_radius = 0.f;
    int mesh_smoothen_pos = 0;
    int mesh_smoothen_neg = 0;
    int mesh_scale = 0;
    short mesh_generator = 0;
    int particle_type = 0;
    int particle_scale = 0;
    float sndparticle_tau_min_wc = 0.f;
    float sndparticle_tau_max_wc = 0.f;
    float sndparticle_tau_min_ta = 0.f;
    float sndparticle_tau_max_ta = 0.f;
    float sndparticle_tau_min_k = 0.f;
    float sndparticle_tau_max_k = 0.f;
    int sndparticle_k_wc = 0;
    int sndparticle_k_ta = 0;
    float sndparticle_k_b = 0.f;
    float sndparticle_k_d = 0.f;
    float sndparticle_l_min = 0.f;
    float sndparticle_l_max = 0.f;
    int sndparticle_potential_radius = 0;
    int sndparticle_update_radius = 0;
    char sndparticle_boundary = '\0';
    char sndparticle_combined_export = '\0';
    float guide_alpha = 0.f;
    int guide_beta = 0;
    float guide_vel_factor = 0.f;
    int guide_res[3] = {};
    short guide_source = 0;
    int cache_frame_start = 0;
    int cache_frame_end = 0;
    int cache_frame_pause_data = 0;
    int cache_frame_pause_noise = 0;
    int cache_frame_pause_mesh = 0;
    int cache_frame_pause_particles = 0;
    int cache_frame_pause_guide = 0;
    int cache_frame_offset = 0;
    int cache_flag = 0;
    char cache_mesh_format = '\0';
    char cache_data_format = '\0';
    char cache_particle_format = '\0';
    char cache_noise_format = '\0';
    char cache_directory[1024] = {};
    char error[64] = {};
    short cache_type = 0;
    char cache_id[4] = {};
    float dt = 0.f;
    float time_total = 0.f;
    float time_per_frame = 0.f;
    float frame_length = 0.f;
    float time_scale = 0.f;
    float cfl_condition = 0.f;
    int timesteps_minimum = 0;
    int timesteps_maximum = 0;
    float slice_per_voxel = 0.f;
    float slice_depth = 0.f;
    float display_thickness = 0.f;
    float grid_scale = 0.f;
    float vector_scale = 0.f;
    float gridlines_lower_bound = 0.f;
    float gridlines_upper_bound = 0.f;
    float gridlines_range_color[4] = {};
    char axis_slice_method = '\0';
    char slice_axis = '\0';
    char show_gridlines = '\0';
    char draw_velocity = '\0';
    char vector_draw_type = '\0';
    char vector_field = '\0';
    char vector_scale_with_magnitude = '\0';
    char vector_draw_mac_components = '\0';
    char use_coba = '\0';
    char coba_field = '\0';
    char interp_method = '\0';
    char gridlines_color_field = '\0';
    char gridlines_cell_filter = '\0';
    float velocity_scale = 0.f;
    int openvdb_compression = 0;
    float clipping = 0.f;
    char openvdb_data_depth = '\0';
    int viewsettings = 0;
    int cache_comp = 0;
    int cache_high_comp = 0;
    char cache_file_format = '\0';
    BlendFieldSet present;
};

/** Subset of DNA FluidFlowSettings (inflow / fire / liquid emitter). */
/** DNA FluidFlowSettings — full scalar/array Presence (0al70). */
struct FluidFlowSettings final : ElemBase {
    enum FlowType { Flow_Smoke = 1,
        Flow_Fire = 2,
        Flow_SmokeFire = 3,
        Flow_Liquid = 4 };
    enum FlowBehavior { Behavior_Inflow = 0,
        Behavior_Outflow = 1,
        Behavior_Geometry = 2 };
    int numverts = 0;
    float vel_multi = 0.f;
    float vel_normal = 0.f;
    float vel_random = 0.f;
    float vel_coord[3] = {};
    float density = 0.f;
    float color[3] = {};
    float fuel_amount = 0.f;
    float temperature = 0.f;
    float volume_density = 0.f;
    float surface_distance = 0.f;
    float particle_size = 0.f;
    int subframes = 0;
    float texture_size = 0.f;
    float texture_offset = 0.f;
    char uvlayer_name[68] = {};
    short vgroup_density = 0;
    short type = 0;
    short behavior = 0;
    short source = 0;
    short texture_type = 0;
    int flags = 0;
    BlendFieldSet present;
};

/** Subset of DNA FluidEffectorSettings (fluid collision / guiding). */
/** DNA FluidEffectorSettings — full scalar/array Presence (0al70). */
struct FluidEffectorSettings final : ElemBase {
    enum EffectorType { Type_Collision = 0,
        Type_Guide = 1 };
    int numverts = 0;
    float surface_distance = 0.f;
    int flags = 0;
    int subframes = 0;
    short type = 0;
    float vel_multi = 0.f;
    short guide_mode = 0;
    BlendFieldSet present;
};

struct FluidModifierData final : SharedModifierData {
    enum FluidModifierType {
        MOD_FLUID_TYPE_DOMAIN = (1 << 0),
        MOD_FLUID_TYPE_FLOW = (1 << 1),
        MOD_FLUID_TYPE_EFFEC = (1 << 2)
    };

    std::shared_ptr<FluidDomainSettings> domain;
    std::shared_ptr<FluidFlowSettings> flow;
    std::shared_ptr<FluidEffectorSettings> effector;
    float time WARN;
    int type WARN; // FluidModifierType bitflags

    FluidModifierData() :
            time(0.f), type(0) {}
};

/**
 * Legacy DNA SmokeModifierData (pre-Manta FluidModifier).
 * Only `type` bitflags survive in modern SDNA - map to fluid_role Presence.
 */
struct SmokeModifierData final : SharedModifierData {
    int type WARN; // same Domain/Flow/Effec bits as FluidModifierType
    SmokeModifierData() :
            type(0) {}
};

/**
 * Legacy Elbeem FluidsimSettings (Blender <=2.8 Fluidsim modifier).
 * type bits: OB_FLUIDSIM_DOMAIN/FLUID/OBSTACLE/INFLOW/OUTFLOW/…
 */
/** DNA FluidsimSettings — full scalar/array Presence (0al70). */
struct FluidsimSettings final : ElemBase {
    enum FluidsimType {
        Type_Enable = 1,
        Type_Domain = 1 << 1,
        Type_Fluid = 1 << 2,
        Type_Obstacle = 1 << 3,
        Type_Inflow = 1 << 4,
        Type_Outflow = 1 << 5,
        Type_Particle = 1 << 6,
        Type_Control = 1 << 7
    };
    int threads = 0;
    short type = 0;
    short show_advancedoptions = 0;
    short resolutionxyz = 0;
    short previewresxyz = 0;
    float realsize = 0.f;
    short guiDisplayMode = 0;
    short renderDisplayMode = 0;
    float viscosityValue = 0.f;
    short viscosityMode = 0;
    short viscosityExponent = 0;
    float grav[3] = {};
    float animStart = 0.f;
    float animEnd = 0.f;
    int bakeStart = 0;
    int bakeEnd = 0;
    int frameOffset = 0;
    float gstar = 0.f;
    int maxRefine = 0;
    float iniVelx = 0.f;
    float iniVely = 0.f;
    float iniVelz = 0.f;
    char surfdataPath[1024] = {};
    float bbStart[3] = {};
    float bbSize[3] = {};
    short typeFlags = 0;
    char domainNovecgen = '\0';
    char volumeInitType = '\0';
    float partSlipValue = 0.f;
    int generateTracers = 0;
    float generateParticles = 0.f;
    float surfaceSmoothing = 0.f;
    int surfaceSubdivs = 0;
    int flag = 0;
    float particleInfSize = 0.f;
    float particleInfAlpha = 0.f;
    float farFieldSize = 0.f;
    int totvert = 0;
    float cpsTimeStart = 0.f;
    float cpsTimeEnd = 0.f;
    float cpsQuality = 0.f;
    float attractforceStrength = 0.f;
    float attractforceRadius = 0.f;
    float velocityforceStrength = 0.f;
    float velocityforceRadius = 0.f;
    int lastgoodframe = 0;
    float animRate = 0.f;
    BlendFieldSet present;
};

/** DEPRECATED DNA FluidsimModifierData - Elbeem; settings in *fss. */
struct FluidsimModifierData final : SharedModifierData {
    std::shared_ptr<FluidsimSettings> fss;
    FluidsimModifierData() = default;
};

/**
 * DNA CollisionModifierData - mostly runtime BVH; Presence = modifier on object.
 * Authored particle/cloth collision params live on Object.pd (PartDeflect).
 */
struct CollisionModifierData final : SharedModifierData {
    CollisionModifierData() = default;
};

/** Subset of DNA CurveModifierData - deform-along-curve bind. */
struct CurveModifierData final : SharedModifierData {
    enum DefAxis {
        Axis_PosX = 1,
        Axis_PosY = 2,
        Axis_PosZ = 3,
        Axis_NegX = 4,
        Axis_NegY = 5,
        Axis_NegZ = 6
    };

    Object *object;
    char name[64]; // vertex group
    short defaxis;
    short flag;

    CurveModifierData() :
            object(nullptr),
            defaxis(Axis_PosX),
            flag(0) {
        name[0] = '\0';
    }
};

/** Subset of DNA OceanModifierData - Water Caustics / ocean waves. */
struct OceanModifierData final : SharedModifierData {
    enum GeometryMode {
        Geom_Generate = 0,
        Geom_Displace = 1,
        Geom_SimOnly = 2
    };
    enum FlagBits {
        Flag_GenerateFoam = (1 << 0)
    };
    int resolution WARN;
    int viewport_resolution WARN;
    int spatial_size WARN;
    float depth WARN;
    float wave_scale WARN;
    float time WARN;
    float chop_amount WARN;
    float wind_velocity WARN;
    float damp WARN;
    float smallest_wave WARN;
    float size WARN;
    float foam_coverage WARN;
    int seed WARN;
    int geometry_mode WARN; // GeometryMode
    char flag WARN; // FlagBits
    char cachepath[1024] WARN;
    char cached WARN;
    // Presence: true only when SDNA field exists on the converted hull.
    bool hasResolution WARN;
    bool hasViewportResolution WARN;
    bool hasSpatialSize WARN;
    bool hasDepth WARN;
    bool hasWaveScale WARN;
    bool hasTime WARN;
    bool hasChopAmount WARN;
    bool hasWindVelocity WARN;
    bool hasDamp WARN;
    bool hasSmallestWave WARN;
    bool hasSize WARN;
    bool hasFoamCoverage WARN;
    bool hasSeed WARN;
    bool hasGeometryMode WARN;
    bool hasFlag WARN;
    bool hasCachepath WARN;
    bool hasCached WARN;
    // Remaining DNA fields (see BlendFieldSet present for which exist in the file's SDNA).
    float wave_alignment = 0.f, wave_direction = 0.f, fetch_jonswap = 0.f, sharpen_peak_jonswap = 0.f, foam_fade = 0.f;
    int spectrum = 0, bakestart = 0, bakeend = 0;
    short repeat_x = 0, repeat_y = 0;
    char foamlayername[68] = {};
    char spraylayername[68] = {};
    BlendFieldSet present;

    OceanModifierData() :
            resolution(0), viewport_resolution(0), spatial_size(0), depth(0.f), wave_scale(0.f), time(0.f), chop_amount(0.f), wind_velocity(0.f), damp(0.f), smallest_wave(0.f), size(0.f), foam_coverage(0.f), seed(0), geometry_mode(0), flag(0), cached(0), hasResolution(false), hasViewportResolution(false), hasSpatialSize(false), hasDepth(false), hasWaveScale(false), hasTime(false), hasChopAmount(false), hasWindVelocity(false), hasDamp(false), hasSmallestWave(false), hasSize(false), hasFoamCoverage(false), hasSeed(false), hasGeometryMode(false), hasFlag(false), hasCachepath(false), hasCached(false) {
        cachepath[0] = '\0';
    }
};

/** Subset of DNA DynamicPaintModifierData. */
struct DynamicPaintModifierData final : SharedModifierData {
    enum Type {
        Type_Canvas = (1 << 0),
        Type_Brush = (1 << 1)
    };
    int type WARN; // canvas / brush UI
    bool hasType WARN;
    std::shared_ptr<DynamicPaintCanvasSettings> canvas WARN;
    std::shared_ptr<DynamicPaintBrushSettings> brush WARN;
    bool hasCanvas = false, hasBrush = false;

    DynamicPaintModifierData() :
            type(0), hasType(false) {}
};

/** Subset of DNA SolidifyModifierData - thickness for Host volumeThickness. */
struct SolidifyModifierData final : SharedModifierData {
    float offset WARN; // thickness (DNA name "offset")
    bool hasOffset WARN;
    // Remaining DNA fields (see BlendFieldSet present for which exist in the file's SDNA).
    char defgrp_name[64] = {};
    char shell_defgrp_name[64] = {};
    char rim_defgrp_name[64] = {};
    float offset_fac = 0.f, offset_fac_vg = 0.f, offset_clamp = 0.f;
    float crease_inner = 0.f, crease_outer = 0.f, crease_rim = 0.f;
    float merge_tolerance = 0.f, bevel_convex = 0.f;
    int mode = 0, nonmanifold_offset_mode = 0, nonmanifold_boundary_mode = 0, flag = 0;
    short mat_ofs = 0, mat_ofs_rim = 0;
    BlendFieldSet present;

    SolidifyModifierData() :
            offset(0.f), hasOffset(false) {}
};

/**
 * DNA CacheFile (ID_CF) - Alembic/USD archive referenced by MeshSeqCache.
 * Assimp emits filepath Presence only; Host loads .abc/.usd (0al).
 */
struct CacheFile final : ElemBase {
    enum CacheFileType {
        Type_Invalid = 0,
        Type_Alembic = 1,
        Type_USD = 2
    };

    ID id;
    char filepath[1024];
    char type; // eCacheFileType
    float frame;
    float frame_offset;
    char override_frame;

    CacheFile() :
            type(Type_Invalid), frame(0.f), frame_offset(0.f), override_frame(0) {
        filepath[0] = '\0';
    }
};

/**
 * DNA MeshCacheModifierData - MDD/PC2 filepath on the modifier (0al).
 * type: MOD_MESHCACHE_TYPE_MDD=1, PC2=2.
 */
struct MeshCacheModifierData final : SharedModifierData {
    enum CacheType {
        Type_MDD = 1,
        Type_PC2 = 2
    };

    char type; // MeshCacheModifierType
    char time_mode;
    char play_mode;
    float factor;
    float frame_start;
    float frame_scale;
    float eval_frame;
    float eval_time;
    float eval_factor;
    char filepath[1024];

    MeshCacheModifierData() :
            type(Type_MDD), time_mode(0), play_mode(0), factor(1.f), frame_start(0.f), frame_scale(1.f), eval_frame(0.f), eval_time(0.f), eval_factor(0.f) {
        filepath[0] = '\0';
    }
};

/**
 * DNA MeshSeqCacheModifierData - Alembic/USD via CacheFile* + archive object_path (0al).
 */
struct MeshSeqCacheModifierData final : SharedModifierData {
    std::shared_ptr<CacheFile> cache_file;
    char object_path[1024];
    char read_flag;
    float velocity_scale;

    MeshSeqCacheModifierData() :
            read_flag(0), velocity_scale(1.f) {
        object_path[0] = '\0';
    }
};

/**
 * DNA EffectorWeights (ParticleSettings / SoftBody / Cloth / …).
 * RNA "All" is weight[0]; Host falloff multiplies weight[0]*weight[type].
 */
struct EffectorWeights final : ElemBase {
    float weight[14] WARN;
    float global_gravity WARN;
    short flag WARN;
    BlendFieldSet present;

    EffectorWeights() :
            global_gravity(0.f), flag(0) {
        for (float &w : weight) {
            w = 0.f;
        }
    }
};

/**
 * DNA PartDeflect (Object.pd) - Collision / Force Field authored settings.
 * deflect!=0 => mesh collides with particles/cloth/softbody.
 */
struct PartDeflect final : ElemBase {
    /** DNA ePFieldType (forcefield) - Presence labels for Host Force-Step. */
    enum FieldType {
        Field_Force = 1,
        Field_Vortex = 2,
        Field_Magnetic = 3,
        Field_Wind = 4,
        Field_Guide = 5,
        Field_Texture = 6,
        Field_Harmonic = 7,
        Field_Charge = 8,
        Field_LennardJones = 9,
        Field_Boid = 10,
        Field_Turbulence = 11,
        Field_Drag = 12,
        Field_FluidFlow = 13
    };

    int flag WARN;
    short deflect WARN;
    short forcefield WARN;
    short falloff WARN;
    short shape WARN;
    float f_strength WARN;
    float f_damp WARN;
    float f_flow WARN;
    float f_size WARN;
    float f_power WARN;
    float maxdist WARN;
    float mindist WARN;
    float f_power_r WARN;
    float maxrad WARN;
    float minrad WARN;
    float f_noise WARN;
    int seed WARN;
    float pdef_damp WARN;
    float pdef_rdamp WARN;
    float pdef_perm WARN;
    float pdef_frict WARN;
    float pdef_rfrict WARN;
    float pdef_stickness WARN;
    float pdef_sbdamp WARN;
    float pdef_sbift WARN;
    float pdef_sboft WARN;
    float pdef_cfrict WARN;
    BlendFieldSet present;

    PartDeflect() :
            flag(0),
            deflect(0),
            forcefield(0),
            falloff(0),
            shape(0),
            f_strength(0.f),
            f_damp(0.f),
            f_flow(0.f),
            f_size(0.f),
            f_power(0.f),
            maxdist(0.f),
            mindist(0.f),
            f_power_r(0.f),
            maxrad(0.f),
            minrad(0.f),
            f_noise(0.f),
            seed(0),
            pdef_damp(0.f),
            pdef_rdamp(0.f),
            pdef_perm(0.f),
            pdef_frict(0.f),
            pdef_rfrict(0.f),
            pdef_stickness(0.f),
            pdef_sbdamp(0.f),
            pdef_sbift(0.f),
            pdef_sboft(0.f),
            pdef_cfrict(0.f) {}
};

/** Subset of DNA SoftBody (Object.soft). */
struct PointCache;

struct SoftBody final : ElemBase {
    /** DNA SoftBody.pointcache (shared PointCache). */
    std::shared_ptr<PointCache> pointcache WARN;
    float nodemass WARN;
    float grav WARN;
    float mediafrict WARN;
    float goalspring WARN;
    float goalfrict WARN;
    float mingoal WARN;
    float maxgoal WARN;
    float defgoal WARN;
    float inspring WARN;
    float infrict WARN;

    SoftBody() :
            nodemass(1.f), grav(9.8f), mediafrict(0.5f), goalspring(0.5f), goalfrict(0.f), mingoal(0.f), maxgoal(1.f), defgoal(0.7f), inspring(0.5f), infrict(0.5f) {}
};

/** Subset of DNA RigidBodyOb (Object.rigidbody_object). */
struct RigidBodyOb final : ElemBase {
    enum Type { Type_Active = 0,
        Type_Passive = 1 };
    enum Shape {
        Shape_Box = 0,
        Shape_Sphere = 1,
        Shape_Capsule = 2,
        Shape_Cylinder = 3,
        Shape_Cone = 4,
        Shape_ConvexH = 5,
        Shape_Trimesh = 6,
        Shape_Compound = 7
    };
    enum Flag {
        Flag_Kinematic = 1 << 0,
        Flag_Disabled = 1 << 5
    };

    short type WARN;
    short shape WARN;
    int flag WARN;
    int col_groups WARN;
    float mass WARN;
    float friction WARN;
    float restitution WARN;
    float margin WARN;
    float lin_damping WARN;
    float ang_damping WARN;

    RigidBodyOb() :
            type(Type_Active), shape(Shape_Box), flag(0), col_groups(0), mass(1.f), friction(0.5f), restitution(0.f), margin(0.04f), lin_damping(0.04f), ang_damping(0.1f) {}
};

/** Subset of DNA RigidBodyCon (Object.rigidbody_constraint). */
struct RigidBodyCon final : ElemBase {
    enum Type {
        Type_Point = 0,
        Type_Hinge = 1,
        Type_Slider = 3,
        Type_6Dof = 5,
        Type_6DofSpring = 6,
        Type_Fixed = 8,
        Type_Piston = 9,
        Type_Motor = 11
    };
    enum Flag {
        Flag_Enabled = 1 << 0,
        Flag_DisableCollisions = 1 << 2,
        Flag_UseBreaking = 1 << 3,
        Flag_UseLimitLinX = 1 << 5,
        Flag_UseLimitLinY = 1 << 6,
        Flag_UseLimitLinZ = 1 << 7,
        Flag_UseLimitAngX = 1 << 8,
        Flag_UseLimitAngY = 1 << 9,
        Flag_UseLimitAngZ = 1 << 10,
        Flag_UseMotorLin = 1 << 14,
        Flag_UseMotorAng = 1 << 15,
        Flag_UseSpringX = 1 << 11,
        Flag_UseSpringY = 1 << 12,
        Flag_UseSpringZ = 1 << 13,
        Flag_UseSpringAngX = 1 << 16,
        Flag_UseSpringAngY = 1 << 17,
        Flag_UseSpringAngZ = 1 << 18
    };

    Object *ob1 WARN;
    Object *ob2 WARN;
    short type WARN;
    int flag WARN;
    float breaking_threshold WARN;
    float limit_lin_x_lower WARN;
    float limit_lin_x_upper WARN;
    float limit_lin_y_lower WARN;
    float limit_lin_y_upper WARN;
    float limit_lin_z_lower WARN;
    float limit_lin_z_upper WARN;
    float limit_ang_x_lower WARN;
    float limit_ang_x_upper WARN;
    float limit_ang_y_lower WARN;
    float limit_ang_y_upper WARN;
    float limit_ang_z_lower WARN;
    float limit_ang_z_upper WARN;
    float spring_stiffness_x WARN;
    float spring_stiffness_y WARN;
    float spring_stiffness_z WARN;
    float spring_stiffness_ang_x WARN;
    float spring_stiffness_ang_y WARN;
    float spring_stiffness_ang_z WARN;
    float spring_damping_x WARN;
    float spring_damping_y WARN;
    float spring_damping_z WARN;
    float spring_damping_ang_x WARN;
    float spring_damping_ang_y WARN;
    float spring_damping_ang_z WARN;
    float motor_lin_target_velocity WARN;
    float motor_ang_target_velocity WARN;
    float motor_lin_max_impulse WARN;
    float motor_ang_max_impulse WARN;

    RigidBodyCon() :
            ob1(nullptr), ob2(nullptr), type(Type_Point), flag(Flag_Enabled), breaking_threshold(10.f), limit_lin_x_lower(0.f), limit_lin_x_upper(0.f), limit_lin_y_lower(0.f), limit_lin_y_upper(0.f), limit_lin_z_lower(0.f), limit_lin_z_upper(0.f), limit_ang_x_lower(0.f), limit_ang_x_upper(0.f), limit_ang_y_lower(0.f), limit_ang_y_upper(0.f), limit_ang_z_lower(0.f), limit_ang_z_upper(0.f), spring_stiffness_x(0.f), spring_stiffness_y(0.f), spring_stiffness_z(0.f), spring_stiffness_ang_x(0.f), spring_stiffness_ang_y(0.f), spring_stiffness_ang_z(0.f), spring_damping_x(0.f), spring_damping_y(0.f), spring_damping_z(0.f), spring_damping_ang_x(0.f), spring_damping_ang_y(0.f), spring_damping_ang_z(0.f), motor_lin_target_velocity(0.f), motor_ang_target_velocity(0.f), motor_lin_max_impulse(1.f), motor_ang_max_impulse(1.f) {}
};

/**
 * DNA ClothSimSettings (*ClothModifierData.sim_parms / ParticleSystem.clmd.sim_parms).
 * Presence per field via `present`; constructor does not invent RNA defaults.
 */
/** DNA ClothSimSettings — full scalar/array Presence (0al70). */
struct ClothSimSettings final : ElemBase {
    float mingoal = 0.f;
    float Cdis = 0.f;
    float Cvi = 0.f;
    float gravity[3] = {};
    float dt = 0.f;
    float mass = 0.f;
    float structural = 0.f;
    float shear = 0.f;
    float bending = 0.f;
    float max_bend = 0.f;
    float max_struct = 0.f;
    float max_shear = 0.f;
    float max_sewing = 0.f;
    float avg_spring_len = 0.f;
    float timescale = 0.f;
    float time_scale = 0.f;
    float maxgoal = 0.f;
    float eff_force_scale = 0.f;
    float eff_wind_scale = 0.f;
    float sim_time_old = 0.f;
    float defgoal = 0.f;
    float goalspring = 0.f;
    float goalfrict = 0.f;
    float velocity_smooth = 0.f;
    float density_target = 0.f;
    float density_strength = 0.f;
    float collider_friction = 0.f;
    float vel_damping = 0.f;
    float shrink_min = 0.f;
    float shrink_max = 0.f;
    float uniform_pressure_force = 0.f;
    float target_volume = 0.f;
    float pressure_factor = 0.f;
    float fluid_density = 0.f;
    short vgroup_pressure = 0;
    float bending_damping = 0.f;
    float voxel_cell_size = 0.f;
    int stepsPerFrame = 0;
    int flags = 0;
    int preroll = 0;
    int maxspringlen = 0;
    short solver_type = 0;
    short vgroup_bend = 0;
    short vgroup_mass = 0;
    short vgroup_struct = 0;
    short vgroup_shrink = 0;
    short shapekey_rest = 0;
    short presets = 0;
    short reset = 0;
    short bending_model = 0;
    short vgroup_shear = 0;
    float tension = 0.f;
    float compression = 0.f;
    float max_tension = 0.f;
    float max_compression = 0.f;
    float tension_damp = 0.f;
    float compression_damp = 0.f;
    float shear_damp = 0.f;
    float internal_spring_max_length = 0.f;
    float internal_spring_max_diversion = 0.f;
    short vgroup_intern = 0;
    float internal_tension = 0.f;
    float internal_compression = 0.f;
    float max_internal_tension = 0.f;
    float max_internal_compression = 0.f;
    std::shared_ptr<EffectorWeights> effector_weights;
    BlendFieldSet present;
};

/** DNA ClothCollSettings (*ClothModifierData.coll_parms). */
/** DNA ClothCollSettings — full scalar/array Presence (0al70). */
struct ClothCollSettings final : ElemBase {
    float epsilon = 0.f;
    float self_friction = 0.f;
    float friction = 0.f;
    float damping = 0.f;
    float selfepsilon = 0.f;
    float repel_force = 0.f;
    float distance_repel = 0.f;
    int flags = 0;
    short self_loop_count = 0;
    short loop_count = 0;
    short vgroup_selfcol = 0;
    short vgroup_objcol = 0;
    float clamp = 0.f;
    float self_clamp = 0.f;
    std::string groupName;
    BlendFieldSet present;
};

/** Cloth modifier with sim / collision / cache pointers (specialized vs Generic hull). */
struct ClothModifierData final : SharedModifierData {
    std::shared_ptr<ClothSimSettings> sim_parms;
    /** DNA ClothModifierData.coll_parms. */
    std::shared_ptr<ClothCollSettings> coll_parms;
    /** DNA ClothModifierData.point_cache. */
    std::shared_ptr<PointCache> point_cache;
};

/**
 * DNA IDPropertyData (embedded in IDProperty.data).
 * pointer = string/array/ID payload; group = GROUP children; val = INT/FLOAT bits.
 */
struct IDPropertyData final : ElemBase {
    Pointer pointer WARN;
    ListBase group WARN;
    int val WARN;
    int val2 WARN;

    IDPropertyData() :
            val(0), val2(0) {
        pointer.val = 0;
    }
};

/**
 * DNA IDProperty (NodesModifierSettings.properties group).
 * Types: STRING=0 INT=1 FLOAT=2 ARRAY=5 GROUP=6 ID=7 DOUBLE=8 (DNA_ID.h).
 */
struct IDProperty final : ElemBase {
    enum Type {
        Type_String = 0,
        Type_Int = 1,
        Type_Float = 2,
        Type_Array = 5,
        Type_Group = 6,
        Type_Id = 7,
        Type_Double = 8
    };
    enum ArraySubtype {
        Array_Int = 1,
        Array_Float = 2,
        Array_Double = 8,
        Array_Boolean = 10
    };

    std::shared_ptr<ElemBase> next WARN;
    char type WARN;
    char subtype WARN;
    char name[64] WARN;
    int len WARN;
    IDPropertyData data WARN;
    /** Decoded Presence (filled in Convert from data.pointer / data.val). */
    std::vector<float> floatArray WARN;
    std::vector<double> doubleArray WARN;
    std::vector<int> intArray WARN;
    std::string str WARN;
    bool hasString WARN;
    bool hasArray WARN;

    IDProperty() :
            type(0), subtype(0), len(0), hasString(false), hasArray(false) {
        name[0] = '\0';
    }
};

/** DNA NodesModifierSettings - IDProperty group of modifier inputs. */
struct NodesModifierSettings final : ElemBase {
    std::shared_ptr<IDProperty> properties WARN;
};

/** DNA NodesModifierData - Geometry Nodes modifier (specialized vs Generic hull). */
struct NodesModifierData final : SharedModifierData {
    std::shared_ptr<bNodeTree> node_group WARN;
    /** DNA `settings` or, in 4.x/5.x, embedded `settings_legacy`. */
    NodesModifierSettings settings WARN;
    /** DNA `NodesModifierFlag` (int8). */
    char flag WARN;
    /** DNA `NodesModifierBakeTarget` (int8). */
    char bake_target WARN;
    BlendFieldSet present;

    NodesModifierData() :
            flag(0), bake_target(0) {}
};

/** DNA ParticleKey (ParticleData.state / prev_state). */
struct ParticleKey final : ElemBase {
    float co[3] WARN;
    float vel[3] WARN;
    float rot[4] WARN;
    float ave[3] WARN;
    float time WARN;

    ParticleKey() :
            time(0.f) {
        co[0] = co[1] = co[2] = 0.f;
        vel[0] = vel[1] = vel[2] = 0.f;
        rot[0] = 1.f;
        rot[1] = rot[2] = rot[3] = 0.f;
        ave[0] = ave[1] = ave[2] = 0.f;
    }
};

/** DNA HairKey (ParticleData.hair[]) - C14 hair path vertices when written to the blend. */
struct HairKey final : ElemBase {
    float co[3] WARN;
    float time WARN;
    float weight WARN;
    short editflag WARN;
    float world_co[3] WARN;
    bool hasWeight WARN;
    bool hasEditflag WARN;
    bool hasWorldCo WARN;

    HairKey() :
            time(0.f), weight(1.f), editflag(0), hasWeight(false), hasEditflag(false), hasWorldCo(false) {
        co[0] = co[1] = co[2] = 0.f;
        world_co[0] = world_co[1] = world_co[2] = 0.f;
    }
};

/** Subset of DNA ParticleData (per-particle state when written to the blend). */
struct ParticleData final : ElemBase {
    /** DNA eParticle_Flag bit - PARS_UNEXIST = 1<<0. */
    enum Flag {
        Flag_Unexist = 1 << 0
    };
    /** DNA eParticle_AliveState (ParticleData.alive). */
    enum AliveState {
        Alive_Killed = 0, // deprecated
        Alive_Dead = 1,
        Alive_Unborn = 2,
        Alive_Alive = 3,
        Alive_Dying = 4
    };

    ParticleKey state WARN;
    float size WARN;
    bool hasSize WARN;
    /** Hair path keys (Presence: only when *hair DATA block resolves). */
    vector<HairKey> hair WARN;
    int totkey WARN;
    bool hasTotkey WARN;
    /**
     * DNA ParticleData.num - birth face/vert/edge index (tessellated faces for FACE emit).
     * Presence only when SDNA field resolves; negative = unresolved / DMCACHE_*.
     */
    int num WARN;
    int num_dmcache WARN;
    float fuv[4] WARN;
    float foffset WARN;
    int flag WARN;
    /** DNA ParticleData.alive (short). Presence: hairPaths.alive[] when resolved. */
    short alive WARN;
    bool hasNum WARN;
    bool hasNumDmcache WARN;
    bool hasFuv WARN;
    bool hasFoffset WARN;
    bool hasFlag WARN;
    bool hasAlive WARN;

    ParticleData() :
            size(0.f),
            hasSize(false),
            totkey(0),
            hasTotkey(false),
            num(0),
            num_dmcache(0),
            foffset(0.f),
            flag(0),
            alive(0),
            hasNum(false),
            hasNumDmcache(false),
            hasFuv(false),
            hasFoffset(false),
            hasFlag(false),
            hasAlive(false) {
        fuv[0] = fuv[1] = fuv[2] = fuv[3] = 0.f;
    }
};

/** DNA ChildParticle - birth face / parent / fuv when written (0al9 dens children). */
struct ChildParticle final : ElemBase {
    int num WARN;
    int parent WARN;
    int pa[4] WARN;
    float w[4] WARN;
    float fuv[4] WARN;
    float foffset WARN;
    bool hasNum WARN;
    bool hasParent WARN;
    bool hasPa WARN;
    bool hasW WARN;
    bool hasFuv WARN;
    bool hasFoffset WARN;

    ChildParticle() :
            num(0),
            parent(0),
            foffset(0.f),
            hasNum(false),
            hasParent(false),
            hasPa(false),
            hasW(false),
            hasFuv(false),
            hasFoffset(false) {
        pa[0] = pa[1] = pa[2] = pa[3] = 0;
        w[0] = w[1] = w[2] = w[3] = 0.f;
        fuv[0] = fuv[1] = fuv[2] = fuv[3] = 0.f;
    }
};

/** DNA bDeformGroup - vertex group name (Object.defbase / Mesh.vertex_group_names). */
struct bDeformGroup final : ElemBase {
    std::shared_ptr<ElemBase> next WARN;
    ElemBase *prev WARN;
    char name[64] WARN;

    bDeformGroup() :
            prev(nullptr) {
        name[0] = '\0';
    }
};

/** DNA ParticleDupliWeight (ParticleSettings.dupliweights / instance_weights). */
struct ParticleDupliWeight final : ElemBase {
    std::shared_ptr<ElemBase> next WARN;
    Object *ob = nullptr;
    short count WARN;
    short flag WARN;
    short index WARN;

    ParticleDupliWeight() :
            ob(nullptr), count(0), flag(0), index(0) {}
};

/** Subset of DNA ParticleSettings - emission / instance / hair scale fields.
 *  Branch policy: DNA read lives on both improve+feature; typed aiNode metadata
 *  emit = (improve)-blender-2x-5x; JSON bags = feature/blend-sidecar.
 *  See doc/BLEND_DNA_EMIT_MAP.md.
 */
struct ParticleSettings final : ElemBase {
    ID id WARN;
    int flag WARN;
    short type WARN;
    short from WARN;
    short distr WARN;
    short ren_as WARN;
    short phystype WARN;
    short draw_as WARN;
    int draw WARN;
    int totpart WARN;
    int userjit WARN;
    int grid_res WARN;
    float mass WARN;
    float size WARN;
    float randsize WARN;
    float lifetime WARN;
    float sta WARN;
    float end WARN;
    float jitfac WARN;
    float grid_rand WARN;
    float randlife WARN;
    float randlength WARN;
    short hair_step WARN;
    /** DNA ParticleSettings.draw_step (viewport path cache); omit when unread. */
    short draw_step WARN;
    /** DNA ParticleSettings.ren_step (default 3); Cycles background renders read this, not hair_step. */
    short ren_step WARN;
    /**
     * DNA ParticleSettings.normfac. Blender RNA `hair_length` = normfac * 4
     * (rna_PartSetting_hairlength_get). Hair-grow velocity uses normfac;
     * Collection Dupli scale in Blender is size * pathcache_len (not RNA
     * hair_length directly). Host proxy recipe may use size*hair_length.
     */
    float normfac WARN;
    /** DNA ParticleSettings.rotmode (PART_ROT_VEL=2, ...). Host path orient. */
    short rotmode WARN;
    /** DNA ParticleSettings.avemode (PART_AVE_*). */
    short avemode WARN;
    /** DNA ParticleSettings.phasefac / randphasefac — Object Dupli path twist (0al52). */
    float phasefac WARN;
    float randphasefac WARN;
    /** DNA ParticleSettings.avefac / randrotfac / tanphase — rotation/phase siblings. */
    float avefac WARN;
    float randrotfac WARN;
    float tanphase WARN;
    float path_start WARN;
    float path_end WARN;
    /**
     * Hair thickness (DNA_particle_types.h). RNA root_radius/tip_radius/
     * radius_scale/shape/use_close_tip. Cycles: r=rad_scale*0.5,
     * root=r*rad_root, tip=r*rad_tip - not ParticleSettings.size.
     */
    float shape WARN;
    float rad_root WARN;
    float rad_tip WARN;
    float rad_scale WARN;
    short shape_flag WARN;
    /**
     * 0al5 Child-Distribution (DNA_particle_types.h). Presence only when SDNA
     * resolves - Host expands children after parents; no invent.
     * Old DNA: child_nbr / ren_child_nbr; newer: child_percent / child_render_percent.
     */
    short childtype WARN;
    int child_flag WARN;
    int child_nbr WARN;
    int ren_child_nbr WARN;
    int child_percent WARN;
    int child_render_percent WARN;
    int child_seed WARN;
    float parents WARN;
    float childsize WARN;
    float childrandsize WARN;
    float childrad WARN;
    float childflat WARN;
    float clumpfac WARN;
    float clumppow WARN;
    /** 0al68: DNA child clump noise / roughness floats (Presence omit when unread). */
    float clump_noise_size WARN;
    float rough1 WARN;
    float rough1_size WARN;
    float rough2 WARN;
    float rough2_size WARN;
    float rough2_thres WARN;
    float rough_end WARN;
    float rough_end_shape WARN;
    float acc[3] WARN;
    short adapt_angle WARN;
    short adapt_pix WARN;
    short bb_align WARN;
    short bb_anim WARN;
    float bb_offset[2] WARN;
    float bb_rand_tilt WARN;
    float bb_size[2] WARN;
    short bb_split_offset WARN;
    float bb_tilt WARN;
    short bb_uv_split WARN;
    float bb_vel_head WARN;
    float bb_vel_tail WARN;
    float bending_random WARN;
    float brownfac WARN;
    float color_vec_max WARN;
    float courant_target WARN;
    float dampfac WARN;
    short disp WARN;
    float dragfac WARN;
    short draw_col WARN;
    float draw_line[2] WARN;
    float draw_size WARN;
    float eff_hair WARN;
    int effector_amount WARN;
    short integrator WARN;
    short interpolation WARN;
    int keyed_loops WARN;
    short keys_step WARN;
    short kink_axis WARN;
    float ob_vel[3] WARN;
    float obfac WARN;
    float partfac WARN;
    float ps_offset[1] WARN;
    float randfac WARN;
    short reactevent WARN;
    float reactfac WARN;
    short rotfrom WARN;
    int rt WARN;
    short simplify_flag WARN;
    float simplify_rate WARN;
    short simplify_refsize WARN;
    float simplify_transition WARN;
    float simplify_viewport WARN;
    short subframes WARN;
    float tanfac WARN;
    short texact WARN;
    short time_flag WARN;
    float timetweak WARN;
    int trail_count WARN;
    float twist WARN;
    short use_modifier_stack WARN;
    short kink WARN;
    float kink_amp WARN;
    float kink_freq WARN;
    float kink_shape WARN;
    float kink_flat WARN;
    float kink_amp_clump WARN;
    int kink_extra_steps WARN;
    float kink_axis_random WARN;
    float kink_amp_random WARN;
    float parting_fac WARN;
    float parting_min WARN;
    float parting_max WARN;
    float branch_thres WARN;
    float clength WARN;
    float clength_thres WARN;
    /**
     * 0al6: DNA ParticleSettings.omat - PATH render material slot on emitter
     * (RNA material_slot). 1-based object/mesh slot index; 0 = Default.
     */
    short omat WARN;
    bool hasOmat WARN;
    /** DNA ParticleSettings.boids / fluid (SPH) — Presence when pointer resolves. */
    std::shared_ptr<BoidSettings> boids WARN;
    std::shared_ptr<SPHFluidSettings> fluid WARN;

    bool hasNormfac WARN;
    bool hasRotmode WARN;
    bool hasAvemode WARN;
    bool hasPhasefac WARN;
    bool hasRandphasefac WARN;
    bool hasAvefac WARN;
    bool hasRandrotfac WARN;
    bool hasTanphase WARN;
    bool hasUserjit WARN;
    bool hasGridRes WARN;
    bool hasGridRand WARN;
    bool hasRandlife WARN;
    bool hasRandlength WARN;
    bool hasHairStep WARN;
    bool hasDrawStep WARN;
    bool hasRenStep WARN;
    bool hasPhystype WARN;
    bool hasDrawAs WARN;
    bool hasDraw WARN;
    bool hasPathStart WARN;
    bool hasPathEnd WARN;
    bool hasShape WARN;
    bool hasRadRoot WARN;
    bool hasRadTip WARN;
    bool hasRadScale WARN;
    bool hasShapeFlag WARN;
    bool hasChildtype WARN;
    bool hasChildFlag WARN;
    bool hasChildNbr WARN;
    bool hasRenChildNbr WARN;
    bool hasChildPercent WARN;
    bool hasChildRenderPercent WARN;
    bool hasChildSeed WARN;
    bool hasParents WARN;
    bool hasChildsize WARN;
    bool hasChildrandsize WARN;
    bool hasChildrad WARN;
    bool hasChildflat WARN;
    bool hasClumpfac WARN;
    bool hasClumppow WARN;
    bool hasClumpNoiseSize WARN;
    bool hasRough1 WARN;
    bool hasRough1Size WARN;
    bool hasRough2 WARN;
    bool hasRough2Size WARN;
    bool hasRough2Thres WARN;
    bool hasRoughEnd WARN;
    bool hasRoughEndShape WARN;
    bool hasAcc WARN;
    bool hasAdaptAngle WARN;
    bool hasAdaptPix WARN;
    bool hasBbAlign WARN;
    bool hasBbAnim WARN;
    bool hasBbOffset WARN;
    bool hasBbRandTilt WARN;
    bool hasBbSize WARN;
    bool hasBbSplitOffset WARN;
    bool hasBbTilt WARN;
    bool hasBbUvSplit WARN;
    bool hasBbVelHead WARN;
    bool hasBbVelTail WARN;
    bool hasBendingRandom WARN;
    bool hasBrownfac WARN;
    bool hasColorVecMax WARN;
    bool hasCourantTarget WARN;
    bool hasDampfac WARN;
    bool hasDisp WARN;
    bool hasDragfac WARN;
    bool hasDrawCol WARN;
    bool hasDrawLine WARN;
    bool hasDrawSize WARN;
    bool hasEffHair WARN;
    bool hasEffectorAmount WARN;
    bool hasIntegrator WARN;
    bool hasInterpolation WARN;
    bool hasKeyedLoops WARN;
    bool hasKeysStep WARN;
    bool hasKinkAxis WARN;
    bool hasObVel WARN;
    bool hasObfac WARN;
    bool hasPartfac WARN;
    bool hasPsOffset WARN;
    bool hasRandfac WARN;
    bool hasReactevent WARN;
    bool hasReactfac WARN;
    bool hasRotfrom WARN;
    bool hasRt WARN;
    bool hasSimplifyFlag WARN;
    bool hasSimplifyRate WARN;
    bool hasSimplifyRefsize WARN;
    bool hasSimplifyTransition WARN;
    bool hasSimplifyViewport WARN;
    bool hasSubframes WARN;
    bool hasTanfac WARN;
    bool hasTexact WARN;
    bool hasTimeFlag WARN;
    bool hasTimetweak WARN;
    bool hasTrailCount WARN;
    bool hasTwist WARN;
    bool hasUseModifierStack WARN;
    bool hasKink WARN;
    bool hasKinkAmp WARN;
    bool hasKinkFreq WARN;
    bool hasKinkShape WARN;
    bool hasKinkFlat WARN;
    bool hasKinkAmpClump WARN;
    bool hasKinkExtraSteps WARN;
    bool hasKinkAxisRandom WARN;
    bool hasKinkAmpRandom WARN;
    bool hasPartingFac WARN;
    bool hasPartingMin WARN;
    bool hasPartingMax WARN;
    bool hasBranchThres WARN;
    bool hasClength WARN;
    bool hasClengthThres WARN;
    /** DNA eParticleShapeFlag. */
    enum ShapeFlag {
        Shape_CloseTip = 1 << 0 // PART_SHAPE_CLOSE_TIP
    };
    /** DNA eParticleChildType (childtype). */
    enum ChildType {
        Child_None = 0,
        Child_Particles = 1, // PART_CHILD_PARTICLES
        Child_Faces = 2 // PART_CHILD_FACES
    };
    /** DNA eParticleKink. */
    enum KinkType {
        Kink_No = 0,
        Kink_Curl = 1,
        Kink_Radial = 2,
        Kink_Wave = 3,
        Kink_Braid = 4,
        Kink_Spiral = 5
    };
    /** DNA ParticleSettings.flag bits used for Host draw / child. */
    enum ChildFlagBits {
        Flag_Unborn = 1 << 5, // PART_UNBORN - show unborn particles
        Flag_Died = 1 << 6, // PART_DIED - show dead particles
        Flag_ChildEffect = 1 << 27, // PART_CHILD_EFFECT
        Flag_ChildLongHair = 1 << 28, // PART_CHILD_LONG_HAIR
        Flag_ChildGuide = 1 << 30 // PART_CHILD_GUIDE
    };
    /** DNA eParticleChildFlag (child_flag). */
    enum ChildFlag {
        Child_UseClumpNoise = 1 << 0,
        Child_UseClumpCurve = 1 << 1,
        Child_UseRoughCurve = 1 << 2,
        Child_UseTwistCurve = 1 << 3
    };
    /** DNA eParticleType labels for Host (PART_EMITTER=0, PART_HAIR=2, …). */
    enum PartType {
        Type_Emitter = 0,
        Type_Hair = 2,
        Type_Fluid = 3,
        Type_FluidFlip = 4,
        Type_FluidSpray = 5,
        Type_FluidBubble = 6,
        Type_FluidFoam = 7,
        Type_FluidTracer = 8,
        Type_FluidSprayFoam = 9,
        Type_FluidSprayBubble = 10,
        Type_FluidFoamBubble = 11,
        Type_FluidSprayFoamBubble = 12
    };
    /** DNA eParticlePhysicsType (phystype) - Newtonian / keyed / … */
    enum PhysType {
        Phys_No = 0,
        Phys_Newtonian = 1,
        Phys_Keyed = 2,
        Phys_Boids = 3,
        Phys_Fluid = 4
    };
    /** Pre-2.8 DNA `Group *dup_group`. */
    std::shared_ptr<Group> dup_group WARN;
    /** Blender 2.8+ `Collection *instance_collection` or DNA-renamed `*dup_group` typed Collection. */
    std::shared_ptr<Collection> instance_collection WARN;
    ListBase dupliweights WARN; // ParticleDupliWeight
    std::shared_ptr<Object> dup_ob WARN;
    /** DNA ParticleSettings.effector_weights - omit when unread. */
    std::shared_ptr<EffectorWeights> effector_weights WARN;
    /** Particle texture slots (Fur density maps, etc.) - same MAX_MTEX=18 as Material. */
    std::shared_ptr<MTex> mtex[18];

    enum DrawAs {
        Draw_None = 0,
        Draw_Halo = 1,
        Draw_Line = 5,
        Draw_Path = 6,
        Draw_Object = 7,
        Draw_Collection = 8
    };

    ParticleSettings() :
            flag(0),
            type(0),
            from(0),
            distr(0),
            ren_as(0),
            phystype(0),
            draw_as(0),
            draw(0),
            totpart(0),
            userjit(0),
            grid_res(10),
            mass(1.f),
            size(0.05f),
            randsize(0.f),
            lifetime(50.f),
            sta(1.f),
            end(200.f),
            jitfac(1.f),
            grid_rand(0.f),
            randlife(0.f),
            randlength(0.f),
            hair_step(5),
            draw_step(2),
            ren_step(3),
            normfac(1.f),
            rotmode(0),
            avemode(0),
            phasefac(0.f),
            randphasefac(0.f),
            avefac(0.f),
            randrotfac(0.f),
            tanphase(0.f),
            path_start(0.f),
            path_end(1.f),
            shape(0.f),
            rad_root(1.f),
            rad_tip(0.f),
            rad_scale(0.f),
            shape_flag(0),
            childtype(0),
            child_flag(0),
            child_nbr(0),
            ren_child_nbr(0),
            child_percent(0),
            child_render_percent(0),
            child_seed(0),
            parents(0.f),
            childsize(1.f),
            childrandsize(0.f),
            childrad(0.2f),
            childflat(0.f),
            clumpfac(0.f),
            clumppow(0.f),
            clump_noise_size(0.f),
            rough1(0.f),
            rough1_size(0.f),
            rough2(0.f),
            rough2_size(0.f),
            rough2_thres(0.f),
            rough_end(0.f),
            rough_end_shape(0.f),
            acc{},
            adapt_angle(0),
            adapt_pix(0),
            bb_align(0),
            bb_anim(0),
            bb_offset{},
            bb_rand_tilt(0.f),
            bb_size{},
            bb_split_offset(0),
            bb_tilt(0.f),
            bb_uv_split(0),
            bb_vel_head(0.f),
            bb_vel_tail(0.f),
            bending_random(0.f),
            brownfac(0.f),
            color_vec_max(0.f),
            courant_target(0.f),
            dampfac(0.f),
            disp(0),
            dragfac(0.f),
            draw_col(0),
            draw_line{},
            draw_size(0.f),
            eff_hair(0.f),
            effector_amount(0),
            integrator(0),
            interpolation(0),
            keyed_loops(0),
            keys_step(0),
            kink_axis(0),
            ob_vel{},
            obfac(0.f),
            partfac(0.f),
            ps_offset{},
            randfac(0.f),
            reactevent(0),
            reactfac(0.f),
            rotfrom(0),
            rt(0),
            simplify_flag(0),
            simplify_rate(0.f),
            simplify_refsize(0),
            simplify_transition(0.f),
            simplify_viewport(0.f),
            subframes(0),
            tanfac(0.f),
            texact(0),
            time_flag(0),
            timetweak(0.f),
            trail_count(0),
            twist(0.f),
            use_modifier_stack(0),
            kink(0),
            kink_amp(0.f),
            kink_freq(0.f),
            kink_shape(0.f),
            kink_flat(0.f),
            kink_amp_clump(0.f),
            kink_extra_steps(0),
            kink_axis_random(0.f),
            kink_amp_random(0.f),
            parting_fac(0.f),
            parting_min(0.f),
            parting_max(0.f),
            branch_thres(0.f),
            clength(1.f),
            clength_thres(0.f),
            omat(0),
            hasOmat(false),
            hasNormfac(false),
            hasRotmode(false),
            hasAvemode(false),
            hasPhasefac(false),
            hasRandphasefac(false),
            hasAvefac(false),
            hasRandrotfac(false),
            hasTanphase(false),
            hasUserjit(false),
            hasGridRes(false),
            hasGridRand(false),
            hasRandlife(false),
            hasRandlength(false),
            hasHairStep(false),
            hasDrawStep(false),
            hasRenStep(false),
            hasPhystype(false),
            hasDrawAs(false),
            hasDraw(false),
            hasPathStart(false),
            hasPathEnd(false),
            hasShape(false),
            hasRadRoot(false),
            hasRadTip(false),
            hasRadScale(false),
            hasShapeFlag(false),
            hasChildtype(false),
            hasChildFlag(false),
            hasChildNbr(false),
            hasRenChildNbr(false),
            hasChildPercent(false),
            hasChildRenderPercent(false),
            hasChildSeed(false),
            hasParents(false),
            hasChildsize(false),
            hasChildrandsize(false),
            hasChildrad(false),
            hasChildflat(false),
            hasClumpfac(false),
            hasClumppow(false),
            hasClumpNoiseSize(false),
            hasRough1(false),
            hasRough1Size(false),
            hasRough2(false),
            hasRough2Size(false),
            hasRough2Thres(false),
            hasRoughEnd(false),
            hasRoughEndShape(false),
            hasAcc(false),
            hasAdaptAngle(false),
            hasAdaptPix(false),
            hasBbAlign(false),
            hasBbAnim(false),
            hasBbOffset(false),
            hasBbRandTilt(false),
            hasBbSize(false),
            hasBbSplitOffset(false),
            hasBbTilt(false),
            hasBbUvSplit(false),
            hasBbVelHead(false),
            hasBbVelTail(false),
            hasBendingRandom(false),
            hasBrownfac(false),
            hasColorVecMax(false),
            hasCourantTarget(false),
            hasDampfac(false),
            hasDisp(false),
            hasDragfac(false),
            hasDrawCol(false),
            hasDrawLine(false),
            hasDrawSize(false),
            hasEffHair(false),
            hasEffectorAmount(false),
            hasIntegrator(false),
            hasInterpolation(false),
            hasKeyedLoops(false),
            hasKeysStep(false),
            hasKinkAxis(false),
            hasObVel(false),
            hasObfac(false),
            hasPartfac(false),
            hasPsOffset(false),
            hasRandfac(false),
            hasReactevent(false),
            hasReactfac(false),
            hasRotfrom(false),
            hasRt(false),
            hasSimplifyFlag(false),
            hasSimplifyRate(false),
            hasSimplifyRefsize(false),
            hasSimplifyTransition(false),
            hasSimplifyViewport(false),
            hasSubframes(false),
            hasTanfac(false),
            hasTexact(false),
            hasTimeFlag(false),
            hasTimetweak(false),
            hasTrailCount(false),
            hasTwist(false),
            hasUseModifierStack(false),
            hasKink(false),
            hasKinkAmp(false),
            hasKinkFreq(false),
            hasKinkShape(false),
            hasKinkFlat(false),
            hasKinkAmpClump(false),
            hasKinkExtraSteps(false),
            hasKinkAxisRandom(false),
            hasKinkAmpRandom(false),
            hasPartingFac(false),
            hasPartingMin(false),
            hasPartingMax(false),
            hasBranchThres(false),
            hasClength(false),
            hasClengthThres(false) {}
};

/**
 * DNA PointCache (ParticleSystem.pointcache / ptcaches ListBase).
 * Disk/external bake lives as .bphys under path (often // relative) - same Host
 * pattern as MeshCache MDD: Assimp emits Presence only, does not decode cache bytes.
 * Flag bits (DNA ePointCache_Flag): BAKED=1, DISK_CACHE=64, EXTERNAL=512, ...
 */
struct PointCache final : ElemBase {
    std::shared_ptr<ElemBase> next WARN;
    int flag WARN;
    int step WARN;
    int simframe WARN;
    int startframe WARN;
    int endframe WARN;
    int totpoint WARN;
    int index WARN;
    short compression WARN;
    char name[64] WARN;
    char path[1024] WARN;
    char prev_name[64] WARN;
    char info[128] WARN;
    int last_exact WARN;
    int last_valid WARN;
    int cached_frames_len WARN;
    std::vector<int> cached_frames;
    bool hasCachedFramesLen WARN;
    bool hasCachedFrames WARN;
    bool hasFlag WARN;
    bool hasStep WARN;
    bool hasSimframe WARN;
    bool hasStartframe WARN;
    bool hasEndframe WARN;
    bool hasTotpoint WARN;
    bool hasIndex WARN;
    bool hasCompression WARN;
    bool hasName WARN;
    bool hasPath WARN;
    bool hasLastExact WARN;
    bool hasLastValid WARN;

    PointCache() :
            flag(0),
            step(0),
            simframe(0),
            startframe(0),
            endframe(0),
            totpoint(0),
            index(0),
            compression(0),
            last_exact(0),
            last_valid(0),
            cached_frames_len(0),
            hasCachedFramesLen(false),
            hasCachedFrames(false),
            hasFlag(false),
            hasStep(false),
            hasSimframe(false),
            hasStartframe(false),
            hasEndframe(false),
            hasTotpoint(false),
            hasIndex(false),
            hasCompression(false),
            hasName(false),
            hasPath(false),
            hasLastExact(false),
            hasLastValid(false) {
        name[0] = '\0';
        path[0] = '\0';
        prev_name[0] = '\0';
        info[0] = '\0';
    }
};

/** Subset of DNA ParticleSystem (Object.particlesystem ListBase). */
struct ParticleSystem final : ElemBase {
    enum Flag {
        Flag_GlobalHair = 1 << 1
    };
    /** DNA eParticleSystem_Vgroup indices into vgroup[] (PSYS_TOT_VG=13). */
    enum VGroupSlot {
        VG_Density = 0,
        VG_Vel = 1,
        VG_Length = 2,
        VG_Clump = 3,
        VG_Kink = 4,
        VG_Rough1 = 5,
        VG_Rough2 = 6,
        VG_RoughE = 7,
        VG_Size = 8,
        VG_Tan = 9,
        VG_Rot = 10,
        VG_Effector = 11,
        VG_Twist = 12,
        VG_Tot = 13
    };

    std::shared_ptr<ElemBase> next WARN;
    std::shared_ptr<ParticleSettings> part;
    vector<ParticleData> particles WARN;
    /** DNA ParticleSystem.child[] when written (0al9 child dens fuv). */
    vector<ChildParticle> child WARN;
    /** DNA ParticleSystem.pointcache - primary PointCache (often first of ptcaches). */
    std::shared_ptr<PointCache> pointcache WARN;
    /** DNA ParticleSystem.ptcaches ListBase of PointCache. */
    ListBase ptcaches WARN;
    char name[64] WARN;
    int seed WARN;
    int totpart WARN;
    int totchild WARN;
    int flag WARN;
    /**
     * DNA ParticleSystem.vgroup[PSYS_TOT_VG]: 0=disabled, 1-based index into
     * Object.defbase / Mesh.vertex_group_names. Presence: emit names when >0.
     */
    short vgroup[VG_Tot] WARN;
    /** DNA vg_neg bitmask - bit i set => invert vgroup[i] weights. */
    short vg_neg WARN;
    bool hasVgroup WARN;
    bool hasVgNeg WARN;
    bool hasTotchild WARN;
    bool hasFlag WARN;
    bool hasSeed WARN;
    bool hasPointcache WARN;
    bool hasPtcaches WARN;
    /** DNA ParticleSystem.clmd - hair-dynamics ClothModifierData when written. */
    std::shared_ptr<ClothModifierData> clmd WARN;
    bool hasClmd WARN;

    ParticleSystem() :
            seed(0),
            totpart(0),
            totchild(0),
            flag(0),
            vg_neg(0),
            hasVgroup(false),
            hasVgNeg(false),
            hasTotchild(false),
            hasFlag(false),
            hasSeed(false),
            hasPointcache(false),
            hasPtcaches(false),
            hasClmd(false) {
        name[0] = '\0';
        for (int i = 0; i < VG_Tot; ++i) {
            vgroup[i] = 0;
        }
    }
};

// -------------------------------------------------------------------------------
struct SubsurfModifierData final : SharedModifierData {

    enum Type {

        TYPE_CatmullClarke = 0x0,
        TYPE_Simple = 0x1
    };

    enum Flags {
        // some omitted
        FLAGS_SubsurfUV = 1 << 3,
        FLAGS_UseCrease = 1 << 4,
        FLAGS_UseCustomNormals = 1 << 5
    };

    short subdivType WARN;
    short levels FAIL;
    short renderLevels;
    short flags;
    /** -1 = member not present in the file's SDNA. */
    short uv_smooth = -1;
    short quality = -1;
    short boundary_smooth = -1;
    short adaptive_space = 0;
    float adaptive_pixel_size = 0.f;
    float adaptive_object_edge_length = 0.f;
    BlendFieldSet present;
};

// -------------------------------------------------------------------------------
struct MirrorModifierData final : SharedModifierData {

    enum Flags {
        Flags_CLIPPING = 1 << 0,
        Flags_MIRROR_U = 1 << 1,
        Flags_MIRROR_V = 1 << 2,
        Flags_AXIS_X = 1 << 3,
        Flags_AXIS_Y = 1 << 4,
        Flags_AXIS_Z = 1 << 5,
        Flags_VGROUP = 1 << 6
    };

    short axis, flag;
    float tolerance;
    float bisect_threshold = 0.f;
    int use_correct_order_on_merge = 0;
    float uv_offset[2] = { 0.f, 0.f };
    float uv_offset_copy[2] = { 0.f, 0.f };
    Object *mirror_ob;
    BlendFieldSet present;

    MirrorModifierData() :
            axis(0),
            flag(0),
            tolerance(0.f),
            mirror_ob(nullptr) {}
};

// -------------------------------------------------------------------------------
struct Object final : ElemBase {
    ID id FAIL;

    enum Type {
        Type_EMPTY = 0,
        Type_MESH = 1,
        Type_CURVE = 2,
        Type_SURF = 3,
        Type_FONT = 4,
        Type_MBALL = 5

        ,
        Type_LAMP = 10,
        Type_CAMERA = 11

        ,
        Type_WAVE = 21,
        Type_LATTICE = 22
        // DNA_object_types.h OB_VOLUME
        ,
        Type_VOLUME = 29

        // DNA_object_types.h / bpy.types.Object.type:
        ,
        Type_ARMATURE = 25
        // legacy Grease Pencil: OB_GPENCIL_LEGACY, bpy 'GPENCIL'
        ,
        Type_GPENCIL_LEGACY = 26
        // Grease Pencil 3 (Blender 4.3+): OB_GREASE_PENCIL, bpy 'GREASEPENCIL'
        ,
        Type_GREASE_PENCIL = 30
    };

    Type type FAIL;
    /** World matrix when present in file DNA (`obmat` / `object_to_world`).
     *  Absent from DNA since Blender 4.1 (runtime-only); see has_world_matrix. */
    float obmat[4][4] WARN;
    float parentinv[4][4] WARN;

    // Local authored transform (DNA; used when has_world_matrix is false).
    float loc[3] WARN;
    float dloc[3] WARN;
    float scale[3] WARN;
    float dscale[3] WARN;
    float rot[3] WARN;
    float drot[3] WARN;
    float quat[4] WARN;
    float dquat[4] WARN;
    float rotAxis[3] WARN;
    float drotAxis[3] WARN;
    float rotAngle WARN;
    float drotAngle WARN;
    short rotmode WARN;
    /** True if `obmat` or `object_to_world` existed in the file SDNA. */
    bool has_world_matrix;

    char parsubstr[32] WARN{};

    Object *parent WARN;
    Object *track WARN;

    Object *proxy, *proxy_from, *proxy_group WARN;
    std::shared_ptr<Group> dup_group WARN;
    /** Blender 2.8+ DNA name; Group instances used *dup_group. */
    std::shared_ptr<Collection> instance_collection WARN;
    std::shared_ptr<ElemBase> data FAIL;
    std::shared_ptr<struct AnimData> adt WARN; // object animation (Actions / NLA)
    std::shared_ptr<struct bPose> pose WARN; // Object.pose - stored pose channels / constraints

    ListBase modifiers;
    ListBase particlesystem; // ParticleSystem
    /** DNA Object.defbase - vertex group names (legacy / versioning; Mesh may own names). */
    ListBase defbase; // bDeformGroup
    std::shared_ptr<PartDeflect> pd; // Collision / force field
    std::shared_ptr<SoftBody> soft;
    std::shared_ptr<RigidBodyOb> rigidbody_object;
    std::shared_ptr<RigidBodyCon> rigidbody_constraint;
    /** Empty display (DNA empty_drawtype / empty_drawsize). */
    char empty_drawtype WARN;
    float empty_drawsize WARN;
    /**
     * DNA Object.mat / totcol - material slots (PATH hair omat indexes these).
     * When unread, emitter Mesh.mat is the fallback slot list (Presence only).
     */
    vector<std::shared_ptr<Material>> mat WARN;
    short totcol WARN;
    /**
     * DNA Object.matbits: per-slot byte, non-zero = link OBJECT, zero = link DATA.
     * Presence only — omit link label when unread.
     */
    vector<char> matbits;
    bool hasMatbits;
    /** Legacy DNA Object.colbits bitmask (pre-matbits); bit set = OBJECT link. */
    short colbits;
    bool hasColbits;
    /**
     * DNA Object.visibility_flag (modern) or restrictflag (legacy rename).
     * Bit meanings match DNA_object_types.h OB_HIDE_* (restrictflag only bits 0..2).
     */
    int visibility_flag;
    bool hasVisibilityFlag;
    /** True when SDNA field was visibility_flag (ray-visibility bits trustworthy). */
    bool visibilityFlagIsModern;
    /**
     * DNA Object.duplicator_visibility_flag (eObject_DuplicatorVisibilityFlag).
     * RNA show_instancer_for_viewport / show_instancer_for_render.
     */
    char duplicator_visibility_flag;
    bool hasDuplicatorVisibilityFlag;
    /**
     * DNA Object.transflag (eObject_TransFlag) - OB_DUPLI* for 0al66 versioning
     * when duplicator_visibility_flag absent (pre-280.4).
     */
    short transflag;
    bool hasTransflag;
    /** DNA Object.lay — copy of Base.lay in the scene (deprecated; versioning → Collections). */
    int lay;
    bool hasLay;
    /** DNA Object.shadow_terminator_* (Blender 4.5+; was Object.cycles IDProp). */
    float shadow_terminator_normal_offset = 0.f;
    float shadow_terminator_geometry_offset = 0.f;
    float shadow_terminator_shading_offset = 0.f;
    bool hasShadowTerminatorNormalOffset = false;
    bool hasShadowTerminatorGeometryOffset = false;
    bool hasShadowTerminatorShadingOffset = false;

    Object() :
            type(Type_EMPTY),
            rotAngle(0.f),
            drotAngle(0.f),
            rotmode(1), // ROT_MODE_EUL / XYZ
            has_world_matrix(false),
            parent(nullptr),
            track(nullptr),
            proxy(nullptr),
            proxy_from(nullptr),
            proxy_group(nullptr),
            empty_drawtype(0),
            empty_drawsize(0.f),
            totcol(0),
            hasMatbits(false),
            colbits(0),
            hasColbits(false),
            visibility_flag(0),
            hasVisibilityFlag(false),
            visibilityFlagIsModern(false),
            duplicator_visibility_flag(0),
            hasDuplicatorVisibilityFlag(false),
            transflag(0),
            hasTransflag(false),
            lay(0),
            hasLay(false) {
        // Identity parentinv / unit scale / unit quat (Blender defaults).
        for (unsigned int i = 0; i < 4; ++i) {
            for (unsigned int j = 0; j < 4; ++j) {
                obmat[i][j] = (i == j) ? 1.f : 0.f;
                parentinv[i][j] = (i == j) ? 1.f : 0.f;
            }
        }
        for (unsigned int i = 0; i < 3; ++i) {
            loc[i] = dloc[i] = rot[i] = drot[i] = 0.f;
            scale[i] = dscale[i] = 1.f;
            rotAxis[i] = drotAxis[i] = (i == 1) ? 1.f : 0.f;
        }
        quat[0] = dquat[0] = 1.f;
        quat[1] = quat[2] = quat[3] = 0.f;
        dquat[1] = dquat[2] = dquat[3] = 0.f;
    }
};

// -------------------------------------------------------------------------------
struct Base final : ElemBase {
    Base *prev WARN;
    std::shared_ptr<Base> next WARN;
    std::shared_ptr<Object> object WARN;
    /** DNA Base.lay — pre-2.8 scene layer bitmask. Object.lay is a copy of this. */
    int lay WARN;
    bool hasLay WARN;
    /** Object ID name (Base.object), empty when null. */
    std::string objectName;
    /** DNA Base.flag: eBase_Flag (2.8+) or legacy base flags. */
    int flag = 0;
    /** DNA Base.flag_from_collection (2.8+): collection-derived eBase_Flag bits. */
    int flag_from_collection = 0;
    int flag_legacy = 0;
    int local_view_bits = 0;
    int local_collections_bits = 0;
    /** Legacy (pre-2.8) Base.selcol / sx / sy. */
    int selcol = 0;
    int sx = 0;
    int sy = 0;
    BlendFieldSet present;

    Base() :
            prev(nullptr),
            lay(0),
            hasLay(false) {
        // empty
    }
};

/** DNA FreestyleModuleConfig. */
struct FreestyleModuleConfig final : ElemBase {
    std::shared_ptr<FreestyleModuleConfig> next;
    /** Text ID name (FreestyleModuleConfig.script). */
    std::string script;
    int is_displayed = 0;
    BlendFieldSet present;
};

/** DNA FreestyleLineSet. */
struct FreestyleLineSet final : ElemBase {
    std::shared_ptr<FreestyleLineSet> next;
    char name[64] = {};
    int flags = 0;
    int selection = 0;
    int qi = 0;
    int qi_start = 0;
    int qi_end = 0;
    int edge_types = 0;
    int exclude_edge_types = 0;
    /** Collection ID name (FreestyleLineSet.group). */
    std::string group;
    /** FreestyleLineStyle ID name (FreestyleLineSet.linestyle). */
    std::string linestyle;
    BlendFieldSet present;
};

/** DNA FreestyleConfig (ViewLayer.freestyle_config / SceneRenderLayer.freestyleConfig). */
struct FreestyleConfig final : ElemBase {
    ListBase modules; // FreestyleModuleConfig
    int mode = 0;
    int raycasting_algorithm = 0;
    int flags = 0;
    float sphere_radius = 0.f;
    float dkr_epsilon = 0.f;
    float crease_angle = 0.f;
    ListBase linesets; // FreestyleLineSet
    BlendFieldSet present;
};

/** DNA ViewLayerEEVEE. */
struct ViewLayerEEVEE final : ElemBase {
    int render_passes = 0;
    float ambient_occlusion_distance = 0.f;
    int denoising_pass_flags = 0;
    BlendFieldSet present;
};

/** DNA ViewLayerAOV. */
struct ViewLayerAOV final : ElemBase {
    std::shared_ptr<ViewLayerAOV> next;
    char name[64] = {};
    int flag = 0;
    /** eViewLayerAOVType: 0 value, 1 color. */
    int type = 0;
    BlendFieldSet present;
};

/** DNA ViewLayerLightgroup. */
struct ViewLayerLightgroup final : ElemBase {
    std::shared_ptr<ViewLayerLightgroup> next;
    char name[64] = {};
    BlendFieldSet present;
};

/** DNA LayerCollection (ViewLayer.layer_collections tree). */
struct LayerCollection final : ElemBase {
    std::shared_ptr<LayerCollection> next;
    /** Collection ID name (LayerCollection.collection). */
    std::string collectionName;
    int flag = 0;
    int runtime_flag = 0;
    ListBase layer_collections; // LayerCollection
    int local_collections_bits = 0;
    BlendFieldSet present;
};

/** DNA ViewLayer (Scene.view_layers, 2.8+). */
struct ViewLayer final : ElemBase {
    std::shared_ptr<ViewLayer> next;
    char name[64] = {};
    int flag = 0;
    ListBase object_bases; // Base
    /** Object name of ViewLayer.basact. */
    std::string basactObject;
    ListBase layer_collections; // LayerCollection
    /** Collection name of ViewLayer.active_collection. */
    std::string activeCollection;
    int layflag = 0;
    int passflag = 0;
    float pass_alpha_threshold = 0.f;
    int cryptomatte_flag = 0;
    int cryptomatte_levels = 0;
    int grease_pencil_flags = 0;
    int samples = 0;
    std::string mat_override;
    std::string world_override;
    std::shared_ptr<IDProperty> id_properties;
    std::shared_ptr<IDProperty> system_properties;
    FreestyleConfig freestyle_config;
    ViewLayerEEVEE eevee;
    ListBase aovs; // ViewLayerAOV
    std::string activeAov;
    ListBase lightgroups; // ViewLayerLightgroup
    std::string activeLightgroup;
    BlendFieldSet present;
};

/** DNA SceneRenderLayer (RenderData.layers, pre-2.8 render layers). */
struct SceneRenderLayer final : ElemBase {
    std::shared_ptr<SceneRenderLayer> next;
    char name[64] = {};
    std::string mat_override;
    std::string world_override;
    std::string light_override;
    int lay = 0;
    int lay_zmask = 0;
    int lay_exclude = 0;
    int layflag = 0;
    int passflag = 0;
    int pass_xor = 0;
    int samples = 0;
    float pass_alpha_threshold = 0.f;
    std::shared_ptr<IDProperty> prop;
    FreestyleConfig freestyleConfig;
    BlendFieldSet present;
};

/** DNA ColorManagedViewSettings (Scene.view_settings). */
struct ColorManagedViewSettings final : ElemBase {
    char look[64] WARN;
    char view_transform[64] WARN;
    float exposure WARN;
    float gamma WARN;
    bool hasLook WARN;
    bool hasViewTransform WARN;
    bool hasExposure WARN;
    bool hasGamma WARN;

    ColorManagedViewSettings() :
            exposure(0.f),
            gamma(1.f),
            hasLook(false),
            hasViewTransform(false),
            hasExposure(false),
            hasGamma(false) {
        memset(look, 0, sizeof look);
        memset(view_transform, 0, sizeof view_transform);
    }
};

// -------------------------------------------------------------------------------
/** Subset of DNA RenderData - frame range / FPS for C0 scene sidecar. */
struct RenderData final : ElemBase {
    /** DNA eHairType (RenderData.hair_type) - closest DNA for cycles_curves.shape. */
    enum HairType {
        Hair_Strand = 0,
        Hair_Strip = 1,
        Hair_Cylinder = 2
    };

    int sfra WARN; ///< Start frame
    int efra WARN; ///< End frame
    short frs_sec WARN; ///< Frames per second (numerator), DNA short
    float frs_sec_base WARN; ///< Frames per second (denominator)
    short hair_type WARN;
    bool hasSfra WARN;
    bool hasEfra WARN;
    bool hasFrsSec WARN;
    bool hasFrsSecBase WARN;
    bool hasHairType WARN;
    /** Timeline / frame state (all optional; see present). */
    int cfra = 0;
    float subframe = 0.f;
    float framelen = 1.f;
    int frame_step = 1;
    int psfra = 0;
    int pefra = 0;
    int flag = 0;
    short actlay = 0;
    /** Output resolution (xsch/ysch; short in old files, int in new). */
    int xsch = 0;
    int ysch = 0;
    bool hasResolution = false;
    /** DNA RenderData.gauss - RNA render.filter_size / Cycles filter_width source. */
    float gauss = 0.f;
    bool hasGauss = false;
    ListBase layers; // SceneRenderLayer (pre-2.8)
    BlendFieldSet present;

    RenderData() :
            sfra(0),
            efra(0),
            frs_sec(0),
            frs_sec_base(0.f),
            hair_type(Hair_Strand),
            hasSfra(false),
            hasEfra(false),
            hasFrsSec(false),
            hasFrsSecBase(false),
            hasHairType(false) {}
};

// -------------------------------------------------------------------------------
/** Subset of DNA UnitSettings - scale_length for metersPerUnit mapping. */
/** DNA UnitSettings — full scalar/array Presence (0al70). */
struct UnitSettings final : ElemBase {
    float scale_length = 0.f;
    char system = '\0';
    char system_rotation = '\0';
    short flag = 0;
    char length_unit = '\0';
    char mass_unit = '\0';
    char time_unit = '\0';
    char temperature_unit = '\0';
    BlendFieldSet present;
};

/**
 * DNA RaytraceEEVEE (embedded in SceneEEVEE.ray_tracing_options). Presence per field.
 */
struct RaytraceEEVEE final : ElemBase {
    float screen_trace_quality = 0.f;
    float screen_trace_thickness = 0.f;
    float trace_max_roughness = 0.f;
    int resolution_scale = 0;
    int flag = 0;
    int denoise_stages = 0;
    float backface_radiance_scale = 0.f;
    BlendFieldSet present;
};

/**
 * DNA SceneEEVEE (Presence per field) — not IDProp; EEVEE lives on Scene.eevee.
 * Host may mirror volumetric / TAA / shadow pools / froxel keys when Present.
 */
struct SceneEEVEE final : ElemBase {
    int flag = 0;
    int gi_diffuse_bounces = 0;
    int gi_cubemap_resolution = 0;
    int gi_visibility_resolution = 0;
    float gi_glossy_clamp = 0.f;
    int gi_irradiance_pool_size = 0;
    int taa_samples = 0;
    int taa_render_samples = 0;
    float volumetric_start = 0.f;
    float volumetric_end = 0.f;
    int volumetric_tile_size = 0;
    int volumetric_samples = 0;
    float volumetric_sample_distribution = 0.f;
    float volumetric_light_clamp = 0.f;
    int volumetric_shadow_samples = 0;
    int volumetric_ray_depth = 0;
    float gtao_distance = 0.f;
    float gtao_thickness = 0.f;
    float fast_gi_bias = 0.f;
    int fast_gi_resolution = 0;
    int fast_gi_step_count = 0;
    int fast_gi_ray_count = 0;
    float fast_gi_quality = 0.f;
    float fast_gi_distance = 0.f;
    float fast_gi_thickness_near = 0.f;
    char fast_gi_method = 0;
    float bokeh_overblur = 0.f;
    float bokeh_max_size = 0.f;
    float bokeh_threshold = 0.f;
    float bokeh_neighbor_max = 0.f;
    int motion_blur_samples = 0;
    int motion_blur_max = 0;
    int motion_blur_steps = 0;
    int motion_blur_position_deprecated = 0;
    float motion_blur_shutter_deprecated = 0.f;
    float motion_blur_depth_scale = 0.f;
    int shadow_cube_size_deprecated = 0;
    int shadow_pool_size = 0;
    int shadow_ray_count = 0;
    int shadow_step_count = 0;
    float shadow_resolution_scale = 0.f;
    float clamp_surface_direct = 0.f;
    float clamp_surface_indirect = 0.f;
    float clamp_volume_direct = 0.f;
    float clamp_volume_indirect = 0.f;
    float direct_light_intensity = 0.f;
    float indirect_light_intensity = 0.f;
    int ray_tracing_method = 0;
    RaytraceEEVEE ray_tracing_options;
    float overscan = 0.f;
    float light_threshold = 0.f;
    float time_limit = 0.f;
    BlendFieldSet present;
};

/** DNA SceneHydra (Presence) — export_method HYDRA/USD. */
struct SceneHydra final : ElemBase {
    enum ExportMethod {
        Export_Hydra = 0,
        Export_Usd = 1
    };
    int export_method WARN;
    bool hasExportMethod WARN;

    SceneHydra() :
            export_method(Export_Hydra),
            hasExportMethod(false) {}
};

/**
 * DNA Brush subset for sculpt cloth Presence.
 * Field list + enums from blender.git makesdna:
 *   DNA_brush_types.h (struct Brush cloth_* / flag2 / boundary_*)
 *   DNA_brush_enums.h (eBrushSculptType / eBrushCloth* / eBrushFlags2 / eBrushBoundaryDeformType)
 * Blender 3.x DNA name `sculpt_tool`; newer files `sculpt_brush_type` (same offset class).
 */
struct Brush final : ElemBase {
    /** DNA eBrushSculptType / SCULPT_BRUSH_TYPE_*. */
    enum SculptTool {
        Sculpt_Cloth = 26, // SCULPT_BRUSH_TYPE_CLOTH
        Sculpt_Boundary = 30 // SCULPT_BRUSH_TYPE_BOUNDARY
    };
    /** DNA eBrushClothDeformType. */
    enum ClothDeform {
        ClothDeform_Drag = 0,
        ClothDeform_Push = 1,
        ClothDeform_Grab = 2,
        ClothDeform_PinchPoint = 3,
        ClothDeform_PinchPerpendicular = 4,
        ClothDeform_Inflate = 5,
        ClothDeform_Expand = 6,
        ClothDeform_SnakeHook = 7
    };
    /** DNA eBrushClothForceFalloffType. */
    enum ClothForceFalloff {
        ClothFalloff_Radial = 0,
        ClothFalloff_Plane = 1
    };
    /** DNA eBrushClothSimulationAreaType. */
    enum ClothSimArea {
        ClothArea_Local = 0,
        ClothArea_Global = 1,
        ClothArea_Dynamic = 2
    };
    /** DNA eBrushBoundaryDeformType. */
    enum BoundaryDeform {
        BoundaryDeform_Bend = 0,
        BoundaryDeform_Expand = 1,
        BoundaryDeform_Inflate = 2,
        BoundaryDeform_Grab = 3,
        BoundaryDeform_Twist = 4,
        BoundaryDeform_Smooth = 5
    };
    /** DNA eBrushBoundaryFalloffType. */
    enum BoundaryFalloff {
        BoundaryFalloff_Constant = 0,
        BoundaryFalloff_Radius = 1,
        BoundaryFalloff_Loop = 2,
        BoundaryFalloff_LoopInvert = 3
    };
    /** DNA eBrushFlags2 cloth bits. */
    enum Flag2 {
        Flag2_ClothPinSimulationBoundary = 1 << 4, // BRUSH_CLOTH_PIN_SIMULATION_BOUNDARY
        Flag2_ClothUseCollision = 1 << 6 // BRUSH_CLOTH_USE_COLLISION
    };

    ID id WARN;
    char sculpt_tool WARN; // sculpt_tool (3.x) or sculpt_brush_type (newer) via Convert
    int size WARN;
    float alpha WARN;
    int flag2 WARN;
    int boundary_deform_type WARN;
    int boundary_falloff_type WARN;
    float boundary_offset WARN;
    int cloth_deform_type WARN;
    int cloth_force_falloff_type WARN;
    int cloth_simulation_area_type WARN;
    float cloth_mass WARN;
    float cloth_damping WARN;
    float cloth_sim_limit WARN;
    float cloth_sim_falloff WARN;
    float cloth_constraint_softbody_strength WARN;
    bool hasSculptTool WARN;
    bool hasFlag2 WARN;
    bool hasClothParms WARN;
    bool hasBoundaryDeform WARN;

    Brush() :
            sculpt_tool(0),
            size(0),
            alpha(0.f),
            flag2(0),
            boundary_deform_type(0),
            boundary_falloff_type(0),
            boundary_offset(0.f),
            cloth_deform_type(0),
            cloth_force_falloff_type(0),
            cloth_simulation_area_type(0),
            cloth_mass(0.f),
            cloth_damping(0.f),
            cloth_sim_limit(0.f),
            cloth_sim_falloff(0.f),
            cloth_constraint_softbody_strength(0.f),
            hasSculptTool(false),
            hasFlag2(false),
            hasClothParms(false),
            hasBoundaryDeform(false) {}
};

/** DNA Sculpt (ToolSettings.sculpt) - gravity Presence; see DNA_scene_types.h. */
struct Sculpt final : ElemBase {
    float gravity_factor WARN;
    Object *gravity_object WARN;
    bool hasGravityFactor WARN;

    Sculpt() :
            gravity_factor(0.f), gravity_object(nullptr), hasGravityFactor(false) {}
};

/** DNA ToolSettings - sculpt pointer. */
struct ToolSettings final : ElemBase {
    std::shared_ptr<Sculpt> sculpt WARN;
};

// -------------------------------------------------------------------------------
struct Scene final : ElemBase {
    ID id FAIL;

    std::shared_ptr<Object> camera WARN;
    std::shared_ptr<World> world WARN;
    std::shared_ptr<Base> basact WARN;
    std::shared_ptr<Collection> master_collection WARN;
    std::shared_ptr<ToolSettings> toolsettings WARN;

    ListBase base;

    RenderData r WARN;
    UnitSettings unit WARN;
    PhysicsSettings physics_settings WARN;
    bool hasPhysicsSettings WARN;
    /** DNA Scene.eevee — Present when SDNA has member (not Cycles IDProp). */
    SceneEEVEE eevee WARN;
    bool hasEevee WARN;
    /** DNA Scene.hydra — Present when SDNA has member. */
    SceneHydra hydra WARN;
    bool hasHydra WARN;
    /** DNA Scene.lay — pre-2.8 visible layer bitmask. */
    int lay WARN;
    bool hasLay WARN;
    /** DNA Scene.view_settings — color management display transform. */
    ColorManagedViewSettings view_settings WARN;
    bool hasViewSettings WARN;
    ColorManagedDisplaySettings display_settings WARN;
    bool hasDisplaySettings WARN;
    ColorManagedColorspaceSettings sequencer_colorspace_settings WARN;
    bool hasSequencerColorspaceSettings WARN;
    ColorManagedColorspaceSettings linear_colorspace_settings WARN;
    bool hasLinearColorspaceSettings WARN;
    /** DNA Scene.view_layers (2.8+). */
    ListBase view_layers; // ViewLayer
    bool hasViewLayers = false;

    Scene() :
            hasPhysicsSettings(false),
            hasEevee(false),
            hasHydra(false),
            lay(0),
            hasLay(false),
            hasViewSettings(false),
            hasDisplaySettings(false),
            hasSequencerColorspaceSettings(false),
            hasLinearColorspaceSettings(false) {}
};

/** DNA FileGlobal (GLOB block) — active scene + file subversion Presence. */
struct FileGlobal final : ElemBase {
    std::shared_ptr<Scene> curscene;
    bool hasCurscene;
    /** DNA FileGlobal.subversion — pairs with header BLENDER_FILE_VERSION. */
    short subversion;
    bool hasSubversion;

    FileGlobal() :
            hasCurscene(false),
            subversion(0),
            hasSubversion(false) {}
};

// -------------------------------------------------------------------------------
struct Image final : ElemBase {
    ID id FAIL;

    /** Legacy DNA `name` or modern `filepath` (FILE_MAX). */
    char name[MaxNameLen] WARN;

    // struct anim *anim;

    short ok, flag;
    short source, type, pad, pad1;
    int lastframe;

    short tpageflag, totbind;
    short xrep, yrep;
    short twsta, twend;
    // unsigned int bindcode;
    // unsigned int *repbind;

    /** Deprecated DNA pointer; often null when packedfiles is used. */
    std::shared_ptr<PackedFile> packedfile;
    /** Blender 2.77+ / 4.x: ListBase of ImagePackedFile. */
    ListBase packedfiles WARN;
    // struct PreviewImage * preview;

    float lastupdate;
    int lastused;
    short animspeed;

    short gen_x, gen_y, gen_type;

    Image() {
        memset(name, 0, sizeof name);
        ok = flag = source = type = pad = pad1 = 0;
        lastframe = 0;
        tpageflag = totbind = xrep = yrep = twsta = twend = 0;
        lastupdate = 0.f;
        lastused = 0;
        animspeed = 0;
        gen_x = gen_y = gen_type = 0;
    }
};

// -------------------------------------------------------------------------------
struct Tex final : ElemBase {

    // actually, the only texture type we support is Type_IMAGE
    enum Type {
        Type_CLOUDS = 1,
        Type_WOOD = 2,
        Type_MARBLE = 3,
        Type_MAGIC = 4,
        Type_BLEND = 5,
        Type_STUCCI = 6,
        Type_NOISE = 7,
        Type_IMAGE = 8,
        Type_PLUGIN = 9,
        Type_ENVMAP = 10,
        Type_MUSGRAVE = 11,
        Type_VORONOI = 12,
        Type_DISTNOISE = 13,
        Type_POINTDENSITY = 14,
        Type_VOXELDATA = 15
    };

    enum ImageFlags {
        ImageFlags_INTERPOL = 1,
        ImageFlags_USEALPHA = 2,
        ImageFlags_MIPMAP = 4,
        ImageFlags_IMAROT = 16,
        ImageFlags_CALCALPHA = 32,
        ImageFlags_NORMALMAP = 2048,
        ImageFlags_GAUSS_MIP = 4096,
        ImageFlags_FILTER_MIN = 8192,
        ImageFlags_DERIVATIVEMAP = 16384
    };

    ID id FAIL;
    // AnimData *adt;

    // float noisesize, turbul;
    // float bright, contrast, rfac, gfac, bfac;
    // float filtersize;

    // float mg_H, mg_lacunarity, mg_octaves, mg_offset, mg_gain;
    // float dist_amount, ns_outscale;

    // float vn_w1;
    // float vn_w2;
    // float vn_w3;
    // float vn_w4;
    // float vn_mexp;
    // short vn_distm, vn_coltype;

    // short noisedepth, noisetype;
    // short noisebasis, noisebasis2;

    // short flag;
    ImageFlags imaflag;
    Type type FAIL;
    // short stype;

    // float cropxmin, cropymin, cropxmax, cropymax;
    // int texfilter;
    // int afmax;
    // short xrepeat, yrepeat;
    // short extend;

    // short fie_ima;
    // int len;
    // int frames, offset, sfra;

    // float checkerdist, nabla;
    // float norfac;

    // ImageUser iuser;

    // bNodeTree *nodetree;
    // Ipo *ipo;
    std::shared_ptr<Image> ima WARN;
    // PluginTex *plugin;
    // ColorBand *coba;
    // EnvMap *env;
    // PreviewImage * preview;
    // PointDensity *pd;
    // VoxelData *vd;

    // char use_nodes;

    Tex() : imaflag(ImageFlags_INTERPOL), type(Type_CLOUDS) {
        // empty
    }
};

// -------------------------------------------------------------------------------
struct MTex final : ElemBase {

    enum Projection {
        Proj_N = 0,
        Proj_X = 1,
        Proj_Y = 2,
        Proj_Z = 3
    };

    enum Flag {
        Flag_RGBTOINT = 0x1,
        Flag_STENCIL = 0x2,
        Flag_NEGATIVE = 0x4,
        Flag_ALPHAMIX = 0x8,
        Flag_VIEWSPACE = 0x10
    };

    enum BlendType {
        BlendType_BLEND = 0,
        BlendType_MUL = 1,
        BlendType_ADD = 2,
        BlendType_SUB = 3,
        BlendType_DIV = 4,
        BlendType_DARK = 5,
        BlendType_DIFF = 6,
        BlendType_LIGHT = 7,
        BlendType_SCREEN = 8,
        BlendType_OVERLAY = 9,
        BlendType_BLEND_HUE = 10,
        BlendType_BLEND_SAT = 11,
        BlendType_BLEND_VAL = 12,
        BlendType_BLEND_COLOR = 13
    };

    enum MapType {
        MapType_COL = 1,
        MapType_NORM = 2,
        MapType_COLSPEC = 4,
        MapType_COLMIR = 8,
        MapType_REF = 16,
        MapType_SPEC = 32,
        MapType_EMIT = 64,
        MapType_ALPHA = 128,
        MapType_HAR = 256,
        MapType_RAYMIRR = 512,
        MapType_TRANSLU = 1024,
        MapType_AMB = 2048,
        MapType_DISPLACE = 4096,
        MapType_WARP = 8192
    };

    /** DNA eMTex_TexCo bits (TEXCO_UV=1<<4, …) - Presence when SDNA has texco. */
    short texco WARN;
    bool hasTexco WARN;

    MapType mapto;

    BlendType blendtype;
    Object *object = nullptr;
    std::shared_ptr<Tex> tex;
    char uvname[32];

    Projection projx, projy, projz;
    char mapping;
    float ofs[3], size[3], rot;

    int texflag;
    short colormodel, pmapto, pmaptoneg;
    // short normapspace, which_output;
    // char brush_map_mode;
    float r, g, b, k WARN;
    float def_var WARN = 1.f;
    bool hasDefVar WARN = false;
    bool hasBlendtype WARN = false;

    // float colfac, varfac;

    float norfac;
    // float dispfac, warpfac;
    float colspecfac, mirrfac, alphafac;
    float difffac, specfac, emitfac, hardfac;
    // float raymirrfac, translfac, ambfac;
    // float colemitfac, colreflfac, coltransfac;
    // float densfac, scatterfac, reflfac;

    /** Particle texture influence factors (DNA MTex) - Presence when SDNA resolves. */
    float timefac WARN;
    float lengthfac WARN;
    float padensfac WARN;
    float lifefac WARN;
    float sizefac WARN;
    bool hasTimefac WARN;
    bool hasLengthfac WARN;
    bool hasPadensfac WARN;
    bool hasLifefac WARN;
    bool hasSizefac WARN;
    // float kinkfac, roughfac;
    // float ivelfac, pvelfac;
    // float shadowfac;
    // float zenupfac, zendownfac, blendfac;

    MTex() = default;
};

// -------------------------------------------------------------------------------
/** DNA BezTriple - FCurve key (vec[1] is the keyframe time/value). */
struct BezTriple final : ElemBase {
    float vec[3][3];
    char ipo;
    // Curve-object control point data (also present in FCurve keys; unused there).
    float tilt, weight, radius;
    char h1, h2, f1, f2, f3, hide, easing, auto_handle_type;
    float back, amplitude, period;

    BezTriple() :
            ipo(0), tilt(0.f), weight(0.f), radius(0.f), h1(0), h2(0), f1(0), f2(0), f3(0), hide(0), easing(0), auto_handle_type(0), back(0.f), amplitude(0.f), period(0.f) {
        memset(vec, 0, sizeof vec);
    }
};

/** DNA BPoint - NURBS / poly control point of a Curve Nurb. */
struct BPoint final : ElemBase {
    float vec[4];
    float tilt, weight;
    unsigned char f1;
    short hide;
    float radius;

    BPoint() :
            tilt(0.f), weight(0.f), f1(0), hide(0), radius(0.f) {
        memset(vec, 0, sizeof vec);
    }
};

/** DNA Nurb - one spline of a legacy Curve (also Surface / Font splines). */
struct Nurb final : ElemBase {
    std::shared_ptr<Nurb> next;
    short type, mat_nr, hide, flag;
    int pntsu, pntsv;
    short resolu, resolv, orderu, orderv, flagu, flagv;
    vector<float> knotsu, knotsv;
    vector<BPoint> bp;
    vector<BezTriple> bezt;
    short tilt_interp, radius_interp;
    int charidx;

    Nurb() :
            type(0), mat_nr(0), hide(0), flag(0), pntsu(0), pntsv(0), resolu(0), resolv(0), orderu(0), orderv(0), flagu(0), flagv(0), tilt_interp(0), radius_interp(0), charidx(0) {}
};

/** DNA Curve (legacy Curve / Surface / Font object data, ID code "CU"). */
/** DNA CharInfo - per-character Font attributes. */
struct CharInfo final : ElemBase {
    float kern;
    short mat_nr;
    int flag;
    CharInfo() :
            kern(0.f), mat_nr(0), flag(0) {}
};

/** DNA TextBox - Font text frame. */
struct TextBox final : ElemBase {
    float x, y, w, h;
    TextBox() :
            x(0.f), y(0.f), w(0.f), h(0.f) {}
};

/** DNA VFont - vector font ID. */
struct VFont final : ElemBase {
    ID id;
    char filepath[1024];
    VFont() {
        memset(filepath, 0, sizeof filepath);
    }
};

/** DNA CurveProfilePoint (Curve.bevel_profile path/table/segments). */
struct CurveProfilePoint final : ElemBase {
    float x, y;
    int flag;
    char h1, h2;
    float h1_loc[2], h2_loc[2];
    CurveProfilePoint() :
            x(0.f), y(0.f), flag(0), h1(0), h2(0) {
        h1_loc[0] = h1_loc[1] = h2_loc[0] = h2_loc[1] = 0.f;
    }
};

/** DNA CurveProfile - custom bevel profile of a Curve. */
struct CurveProfile final : ElemBase {
    short path_len, segments_len;
    int preset;
    vector<CurveProfilePoint> path, table, segments;
    int flag, changed_timestamp;
    /** rctf order: xmin, xmax, ymin, ymax. */
    float view_rect[4], clip_rect[4];
    CurveProfile() :
            path_len(0), segments_len(0), preset(0), flag(0), changed_timestamp(0) {
        for (int i = 0; i < 4; ++i) {
            view_rect[i] = clip_rect[i] = 0.f;
        }
    }
};

struct Curve final : ElemBase {
    ID id;
    ListBase nurb;
    std::shared_ptr<Object> bevobj, taperobj, textoncurve;
    float texspace_location[3], texspace_size[3];
    short ob_type;
    char texspace_flag;
    short twist_mode;
    float twist_smooth, smallcaps_scale;
    int pathlen;
    short bevresol, totcol;
    int flag;
    float offset, extrude, bevel_radius;
    short resolu, resolv, resolu_ren, resolv_ren;
    int actnu, actvert;
    char overflow, spacemode, align_y, bevel_mode, taper_radius_mode, fill_solver, fill_rule;
    float spacing, linedist, shear, fsize, wordspace, ulpos, ulheight, xof, yof, linewidth;
    int len_char32, len;
    char family[64];
    int totbox, actbox;
    float ctime, bevfac1, bevfac2;
    char bevfac1_mapping, bevfac2_mapping;
    std::shared_ptr<AnimData> adt;
    std::shared_ptr<struct Key> key;
    vector<std::shared_ptr<Material>> mat;
    std::shared_ptr<CurveProfile> bevel_profile;
    int pos, selstart, selend;
    /** DNA Curve.str - UTF-8 text body of a Font curve (len bytes). */
    std::string str;
    std::shared_ptr<VFont> vfont, vfontb, vfonti, vfontbi;
    vector<TextBox> tb;
    vector<CharInfo> strinfo;
    CharInfo curinfo;
    bool hasCurve{ false };

    Curve() :
            ob_type(0), texspace_flag(0), twist_mode(0), twist_smooth(0.f), smallcaps_scale(0.f), pathlen(0), bevresol(0), totcol(0), flag(0), offset(0.f), extrude(0.f), bevel_radius(0.f), resolu(0), resolv(0), resolu_ren(0), resolv_ren(0), actnu(0), actvert(0), overflow(0), spacemode(0), align_y(0), bevel_mode(0), taper_radius_mode(0), fill_solver(0), fill_rule(0), spacing(0.f), linedist(0.f), shear(0.f), fsize(0.f), wordspace(0.f), ulpos(0.f), ulheight(0.f), xof(0.f), yof(0.f), linewidth(0.f), len_char32(0), len(0), totbox(0), actbox(0), ctime(0.f), bevfac1(0.f), bevfac2(0.f), bevfac1_mapping(0), bevfac2_mapping(0), pos(0), selstart(0), selend(0) {
        texspace_location[0] = texspace_location[1] = texspace_location[2] = 0.f;
        texspace_size[0] = texspace_size[1] = texspace_size[2] = 1.f;
        memset(family, 0, sizeof family);
    }
};

/** DNA DriverTarget - one input for a DriverVar. */
struct DriverTarget final : ElemBase {
    // *id is polymorphic (Object/Bone ID/...); name+code resolved at Convert.
    std::string id_name;
    std::string id_code; // first 2 chars of ID.name ("OB", "MA", ...)
    std::string rna_path;
    char pchan_name[64];
    short transChan;
    short flag;
    short options;
    int idtype;
    int context_property;
    float fallback_value;
    char rotation_mode;

    DriverTarget() :
            transChan(0),
            flag(0),
            options(0),
            idtype(0),
            context_property(0),
            fallback_value(0.f),
            rotation_mode(0) {
        memset(pchan_name, 0, sizeof pchan_name);
    }
};

/** DNA DriverVar - named variable with up to 8 targets. */
struct DriverVar final : ElemBase {
    std::shared_ptr<ElemBase> next WARN;
    char name[64];
    DriverTarget targets[8];
    short num_targets;
    short type;
    short flag;

    DriverVar() :
            num_targets(0),
            type(0),
            flag(0) {
        memset(name, 0, sizeof name);
    }
};

/** DNA ChannelDriver - expression / aggregate over DriverVars. */
struct ChannelDriver final : ElemBase {
    ListBase variables; // DriverVar
    char expression[256];
    float influence;
    int type;
    int flag;

    ChannelDriver() :
            influence(0.f),
            type(0),
            flag(0) {
        memset(expression, 0, sizeof expression);
    }
};

/** DNA FCurve - one animated RNA path component. */
struct FCurve final : ElemBase {
    enum Extend {
        Extend_Constant = 0,
        Extend_Linear = 1
    };

    std::shared_ptr<ElemBase> next WARN;
    std::shared_ptr<ChannelDriver> driver WARN; // only for AnimData.drivers
    int totvert;
    int array_index;
    short extend WARN; // eFCurve_Extend
    std::string rna_path; // from char *rna_path
    vector<BezTriple> bezt;

    FCurve() :
            totvert(0),
            array_index(0),
            extend(Extend_Constant) {}
};

/** DNA KeyBlock - one shape key. */
struct KeyBlock final : ElemBase {
    std::shared_ptr<ElemBase> next WARN;
    float curval WARN;
    int totelem WARN;
    char name[64];
    /** Mesh keys: totelem XYZ floats from DNA *data (Presence only when resolved). */
    vector<float> co;

    KeyBlock() :
            curval(0.f),
            totelem(0) {
        memset(name, 0, sizeof name);
    }
};

/** DNA Key - shape key container on Mesh.key. */
struct Key final : ElemBase {
    enum Type {
        Type_Normal = 0,
        Type_Relative = 1
    };

    ID id;
    std::shared_ptr<struct AnimData> adt WARN;
    ListBase block; // KeyBlock
    int elemsize WARN;
    int totkey WARN;
    short type WARN;

    Key() :
            elemsize(0),
            totkey(0),
            type(Type_Relative) {}
};

/** DNA Bone - rest pose bone in an Armature. */
struct Bone final : ElemBase {
    std::shared_ptr<ElemBase> next WARN;
    Bone *parent WARN;
    ListBase childbase; // Bone
    char name[64];
    float arm_mat[4][4];

    Bone() :
            parent(nullptr) {
        memset(name, 0, sizeof name);
        for (unsigned i = 0; i < 4; ++i) {
            for (unsigned j = 0; j < 4; ++j) {
                arm_mat[i][j] = (i == j) ? 1.f : 0.f;
            }
        }
    }
};

/** DNA bArmature - Object.data for OB_ARMATURE. */
struct bArmature final : ElemBase {
    ID id;
    ListBase bonebase; // root Bone list
};

/**
 * DNA ActionChannelBag - layered Action FCurve bag (Blender 4.4+ / 5.x).
 * DNA type name is ActionChannelBag (capital B).
 */
struct ActionChannelBag final : ElemBase {
    vector<std::shared_ptr<FCurve>> fcurve_array; // DNA **fcurve_array
};

/** DNA ActionStripKeyframeData - strip payload holding channelbags. */
struct ActionStripKeyframeData final : ElemBase {
    vector<std::shared_ptr<ActionChannelBag>> channelbag_array; // **channelbag_array
};

/** DNA bAction - legacy curves ListBase and/or layered strip keyframe data. */
struct bAction final : ElemBase {
    ID id;
    ListBase curves; // legacy FCurve list (pre-layered)
    vector<std::shared_ptr<ActionStripKeyframeData>> strip_keyframe_data_array;
};

/** DNA NlaStrip - references a bAction on a track. */
struct NlaStrip final : ElemBase {
    std::shared_ptr<ElemBase> next WARN;
    std::shared_ptr<bAction> act;
    char name[64];
    float start, end;
    float actstart WARN;
    float actend WARN;
    float scale WARN;
    float influence WARN;
    float strip_time WARN;
    float repeat WARN;
    float blendin WARN;
    float blendout WARN;
    int blendmode WARN;
    int extendmode WARN;
    int type WARN;
    int flag WARN;
    int action_slot_handle WARN;
    bool hasFlag;

    NlaStrip() :
            start(0.f),
            end(0.f),
            actstart(0.f),
            actend(0.f),
            scale(1.f),
            influence(0.f),
            strip_time(0.f),
            repeat(1.f),
            blendin(0.f),
            blendout(0.f),
            blendmode(0),
            extendmode(0),
            type(0),
            flag(0),
            action_slot_handle(0),
            hasFlag(false) {
        memset(name, 0, sizeof name);
    }
};

/** DNA NlaTrack - list of strips. */
struct NlaTrack final : ElemBase {
    std::shared_ptr<ElemBase> next WARN;
    ListBase strips;
    char name[64];
    int flag WARN;
    int index WARN;
    bool hasFlag;

    NlaTrack() :
            flag(0),
            index(0),
            hasFlag(false) {
        memset(name, 0, sizeof name);
    }
};

/** DNA AnimData - Object.adt / ID animation wrapper. */
struct AnimData final : ElemBase {
    std::shared_ptr<bAction> action;
    ListBase nla_tracks;
    ListBase drivers; // FCurve list with ChannelDriver (separate from Action)
    int flag WARN;
    int act_blendmode WARN;
    int act_extendmode WARN;
    float act_influence WARN;
    int slot_handle WARN;

    AnimData() :
            flag(0),
            act_blendmode(0),
            act_extendmode(0),
            act_influence(0.f),
            slot_handle(0) {}
};

/** Next pointer of a DNA linked-list node, or null if the type is not a list node. */
std::shared_ptr<ElemBase> BlendDnaListNext(const ElemBase &e);

/** ModifierData header for both the plain ModifierData hull and SharedModifierData wrappers. */
const ModifierData *BlendModifierHeader(const ElemBase &e);

/** Sever cyclic DNA next pointers held by the file cache (fuzzed shared_ptr cycles). */
void BlendBreakCachedListCycles(FileDatabase &db);

/** True on first visit; false if this pointer was already seen (cycle). */
struct BlendPtrVisit {
    bool enter(const void *p) {
        return p != nullptr && seen.insert(p).second;
    }

private:
    std::set<const void *> seen;
};

} // namespace Assimp::Blender

#endif
