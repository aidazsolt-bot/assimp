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

/** @file  BlenderIntermediate.h
 *  @brief Internal utility structures for the BlenderLoader. It also serves
 *    as master include file for the whole (internal) Blender subsystem.
 */
#ifndef INCLUDED_AI_BLEND_INTERMEDIATE_H
#define INCLUDED_AI_BLEND_INTERMEDIATE_H

#include "BlenderDNA.h"
#include "BlenderJsonEmit.h"
#include "BlenderLoader.h"
#include "BlenderScene.h"
#include <assimp/anim.h>
#include <assimp/camera.h>
#include <assimp/light.h>
#include <assimp/material.h>
#include <assimp/texture.h>
#include <cstdint>
#include <cstring>
#include <deque>
#include <memory>
#include <set>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace Assimp {
class IOSystem;
}

namespace Assimp {
namespace Blender {

// --------------------------------------------------------------------
/** Mini smart-array to avoid pulling in even more boost stuff. usable with vector and deque */
// --------------------------------------------------------------------
template <template <typename, typename> class TCLASS, typename T>
struct TempArray {
    typedef TCLASS<T *, std::allocator<T *>> mywrap;

    TempArray() = default;

    ~TempArray() {
        for (T *elem : arr) {
            delete elem;
        }
    }

    void dismiss() {
        arr.clear();
    }

    mywrap *operator->() {
        return &arr;
    }

    operator mywrap &() {
        return arr;
    }

    operator const mywrap &() const {
        return arr;
    }

    mywrap &get() {
        return arr;
    }

    const mywrap &get() const {
        return arr;
    }

    T *operator[](size_t idx) const {
        return arr[idx];
    }

    T *&operator[](size_t idx) {
        return arr[idx];
    }

private:
    // no copy semantics
    void operator=(const TempArray &) {
    }

    TempArray(const TempArray & /*arr*/) {
    }

private:
    mywrap arr;
};

#if defined(_MSC_VER) && _MSC_VER < 1900
#pragma warning(disable : 4351)
#endif

// As counter-intuitive as it may seem, a comparator must return false for equal values.
// The C++ standard defines and expects this behavior: true if lhs < rhs, false otherwise.
struct ObjectCompare {
    bool operator()(const Object *left, const Object *right) const {
        // Full-string order. strncmp(..., strlen(left)) treats "store_armature" and
        // "store_armature.001" as equivalent and drops one object from the child set.
        return ::strncmp(left->id.name, right->id.name, MaxNameLen) < 0;
    }
};

// When keeping objects in sets, sort them by their name.
typedef std::set<const Object *, ObjectCompare> ObjectSet;

/** Per-file BlendNodeGraph cache (bNodeTree* -> graph + link index). Defined in BlenderLoader.cpp. */
struct BlendNodeGraphCache;

// --------------------------------------------------------------------
/** ConversionData acts as intermediate storage location for
 *  the various ConvertXXX routines in BlenderImporter.*/
// --------------------------------------------------------------------
struct ConversionData {
    ConversionData(const FileDatabase &db) : sentinel_cnt(), next_texture(), db(db) {
        khrShapes.SetArray();
        khrMaterials.SetArray();
    }

    // As counter-intuitive as it may seem, a comparator must return false for equal values.
    // The C++ standard defines and expects this behavior: true if lhs < rhs, false otherwise.
    struct ObjectCompare {
        bool operator()(const Object *left, const Object *right) const {
            return ::strncmp(left->id.name, right->id.name, MaxNameLen) < 0;
        }
    };

    ObjectSet objects;
    std::set<const Object *> converted_objects;

    TempArray<std::vector, aiMesh> meshes;
    TempArray<std::vector, aiCamera> cameras;
    TempArray<std::vector, aiLight> lights;
    TempArray<std::vector, aiMaterial> materials;
    TempArray<std::vector, aiTexture> textures;

    // set of all materials referenced by at least one mesh in the scene
    std::deque<std::shared_ptr<Material>> materials_raw;

    // counter to name sentinel textures inserted as substitutes for procedural textures.
    unsigned int sentinel_cnt;

    // next texture ID for each texture type, respectively (incl. SHEEN..GLTF_MR)
    unsigned int next_texture[AI_TEXTURE_TYPE_MAX + 1];

    // Dedupe embedded aiTexture by Blender Image* (packedfiles / packedfile).
    std::unordered_map<const Image *, unsigned int> embeddedImageTexIndex;

    // Objects with AnimData (Object TRS -> aiNodeAnim), filled during ConvertNode.
    std::vector<const Object *> trs_anim_objects;
    // Camera objects (legacy list; also in trs_anim_objects).
    std::vector<const Object *> camera_objects;
    /** DOF focus empties / objects (TRS Action -> aiNodeAnim), filled from Camera DNA. */
    std::vector<const Object *> camera_focus_objects;
    /** Directory of the .blend currently being converted (// relative DNA base). */
    std::string blendDirectory;
    /**
     * Directory of the host/main .blend opened by InternReadFile.
     * Linked lib ConversionData keeps blendDirectory = lib dir but hostBlendDirectory
     * = main scene so Image paths rematerialize relative to classroom.blend.
     */
    std::string hostBlendDirectory;
    /** Optional IO for MeshCache MDD load. */
    Assimp::IOSystem *io = nullptr;
    /** Shape-key targets attached to aiMeshes (for weight-curve morph anim). */
    struct ShapeKeyMeshRef {
        std::string meshName;
        std::vector<std::string> keyNames;
        const Key *key = nullptr;
        const Object *obj = nullptr;
    };
    std::vector<ShapeKeyMeshRef> shapeKeyMeshes;
    /** MeshCache MDD -> aiMeshAnim produced during ConvertMesh. */
    std::vector<aiAnimation *> pendingMeshAnims;
    /** Per aiCamera name: RapidJSON object for SceneSidecarJson.cameras[] merge (DOF bind). */
    BlendJsonExtraMap cameraSidecarExtras;
    /** Armature objects (bone hierarchy + pose Action -> aiNodeAnim). */
    std::vector<const Object *> armature_objects;
    /**
     * Map Armature Object name -> bone rest name used as aiNode::mName
     * (unique: "ArmatureObj|BoneName") for pose channel targeting.
     */
    std::unordered_map<std::string, std::unordered_map<std::string, std::string>> armatureBoneNodeNames;

    /** Parsed linked .blend (stable FileDatabase address). */
    struct LinkedBlendFile {
        FileDatabase db;
        Scene scene;
        std::string resolvedPath;
        char versionStr[16];
        std::vector<std::shared_ptr<Group>> groups;
        std::vector<std::shared_ptr<Collection>> collections;
        std::vector<std::shared_ptr<Library>> libraries;

        LinkedBlendFile() {
            versionStr[0] = '\0';
        }
    };
    std::unordered_map<std::string, std::shared_ptr<LinkedBlendFile>> linkedBlends;
    std::vector<std::string> linkedLoadStack;
    /** DNA Library.filename values from the opened file (Presence). */
    std::vector<std::string> hostLibraryFilenames;
    std::vector<std::shared_ptr<Library>> hostLibraries;
    /** aiMaterial already built from a linked FileDatabase (append after host BuildMaterials). */
    std::vector<aiMaterial *> linkedBuiltMaterials;
    /** Parallel to linkedBuiltMaterials: S3 JSON bodies produced in the lib ConversionData. */
    std::vector<rapidjson::Document> linkedMaterialSidecarJson;
    /**
     * Linked DNA Material* (stable within a LinkedBlendFile FileDatabase) -> index in
     * linkedBuiltMaterials. Reuse slots across ExpandDupliInstance expands so HostEval
     * does not bake N copies of the same library material.
     */
    std::unordered_map<const Material *, unsigned> linkedMaterialDnaIndex;
    std::unordered_set<aiMesh *> linkedMeshes;

    // original file data
    const FileDatabase &db;

    /** Shader nodetree walk cache for this ConversionData (DNA trees, no invent). */
    std::shared_ptr<BlendNodeGraphCache> nodeGraphs;

    /** 0al16: Object → collection membership + scene-draw renderable (DNA-derived). */
    struct ObjectCollectionInfo {
        std::vector<std::string> collections; ///< all DNA collections/groups containing object
        std::vector<std::string> sceneCollections; ///< subset under Scene Collection tree / layers
        std::unordered_set<std::string> collectionSet;
        std::unordered_set<std::string> sceneCollectionSet;
        bool renderable = true; ///< standalone scene draw (collection/layer algebra)
        bool hasRenderable = false;
        bool hasCollections = false;
        /** 2.8+: names of ViewLayers (VIEW_LAYER_RENDER) in which the object is rendered. */
        std::vector<std::string> renderLayers;
    };
    std::unordered_map<const Object *, ObjectCollectionInfo> objectCollectionInfo;
    /** RapidJSON bags for BLEND_scene.collections / collectionTree (owned Documents). */
    rapidjson::Document blendSceneCollections;
    rapidjson::Document blendSceneCollectionTree;
    /** BLEND_scene.viewLayers (2.8+ ViewLayer DNA) and renderLayersLegacy (SceneRenderLayer DNA). */
    rapidjson::Document blendSceneViewLayers;
    rapidjson::Document blendSceneRenderLayersLegacy;
    /** BLEND_scene.dna: generic all-fields dump of animation/physics/rest-pose DNA (BlenderDnaDump.h). */
    rapidjson::Document blendSceneDna;
    /** Materials in the file not imported as aiMaterial (prototype/linked-only): name + sidecar. */
    rapidjson::Document blendSceneRefMaterials;

    // Parallel to meshes[]: CustomData/primvar JSON for aiMeshSidecar (S1).
    std::vector<rapidjson::Document> meshSidecarJson;
    /** Extra typed sidecar buffers keyed by the final aiMesh (survives mesh replacement). */
    struct MeshExtraBuffer {
        std::string name;
        unsigned int numElements{ 0 };
        unsigned int numComponents{ 1 };
        unsigned int componentType{ 0 };
        std::vector<uint8_t> bytes;
    };
    std::unordered_map<const aiMesh *, std::vector<MeshExtraBuffer>> meshExtraBuffers;
    /** Source DNA polygons of each converted aiMesh face, in face order (polygon meshes only). */
    struct MeshPolySource {
        const Mesh *mesh = nullptr;
        std::vector<int32_t> polys;
    };
    std::unordered_map<const aiMesh *, MeshPolySource> meshPolySources;
    /** Parallel to meshes[]: Assimp-vert -> DNA totvert index (C14/MDD bind). Empty if unresolved. */
    std::vector<std::vector<int32_t>> meshSrcVertDna;

    // Parallel to materials[]: S3 BLEND_shader (+ optional principled) JSON bodies.
    std::vector<rapidjson::Document> materialSidecarJson;

    // Physics modifier inventory (S5/S6) - filled while walking objects.
    // Each entry is a complete JSON object without `index`; ConvertBlendFile
    // injects hierarchy DFS index (same order as Host skinNodes flatten).
    struct PhysicsInvNode {
        std::string name;
        rapidjson::Document json;
    };
    std::vector<PhysicsInvNode> physicsSoftNodes;
    std::vector<PhysicsInvNode> physicsClothNodes;
    /** Geometry Nodes modifiers that are not name-routed into another physics bag. */
    std::vector<PhysicsInvNode> physicsNodesModifierNodes;
    std::vector<PhysicsInvNode> physicsFluidNodes;
    std::vector<PhysicsInvNode> physicsSmokeNodes;
    std::vector<PhysicsInvNode> physicsRigidNodes;
    /** Binary payloads authored in the .blend and referenced from physics JSON by index (PointCache frame arrays). */
    struct PhysicsBuffer {
        std::string name;
        unsigned int numElements{ 0 };
        unsigned int numComponents{ 1 };
        unsigned int componentType{ 0 };
        std::vector<uint8_t> bytes;
    };
    std::vector<PhysicsBuffer> physicsBuffers;
    std::unordered_map<uint64_t, int> physicsBufferByAddress;
    /** Rigid Body world Presence (Scene.rigidbody_world: group + PointCache reference); empty object when absent. */
    rapidjson::Document rigidWorldPointCache;
    std::vector<PhysicsInvNode> physicsParticleNodes;
    std::vector<PhysicsInvNode> physicsJointNodes;
    std::vector<PhysicsInvNode> physicsBlastNodes;
    std::vector<PhysicsInvNode> physicsOceanNodes;
    std::vector<PhysicsInvNode> physicsDynamicPaintNodes;
    std::vector<PhysicsInvNode> physicsSolidifyNodes;
    /** 0al: Mesh Cache / Mesh Sequence Cache path inventory (Physics bag). */
    std::vector<PhysicsInvNode> meshCacheNodes;
    /** Collision modifier + Object.pd (PartDeflect) inventory. */
    std::vector<PhysicsInvNode> physicsCollisionNodes;
    /** Curve modifier (deform along curve) inventory. */
    std::vector<PhysicsInvNode> physicsCurveNodes;
    /** Modifier-prop / pointer anim channels for aiAnimationSidecar (C5). */
    struct AnimPointerChannel {
        std::string actionName;
        std::string nodeName;
        const Object *object = nullptr;
        const bAction *action = nullptr;
        std::string rnaPath;
        int arrayIndex{ 0 };
        std::vector<float> times;
        std::vector<float> values;
    };
    std::vector<AnimPointerChannel> animPointerChannels;
    /** One place an Action is referenced from an object's AnimData (active slot or NLA strip). */
    struct ActionOccurrence {
        std::string source; // "active" | "nla_strip"
        std::string trackName;
        std::string stripName;
        int trackIndex{ -1 };
        int trackFlag{ 0 };
        int stripFlag{ 0 };
        bool hasTrackFlag{ false };
        bool hasStripFlag{ false };
        float stripStart{ 0.f };
        float stripEnd{ 0.f };
        float influence{ 0.f };
        int blendMode{ 0 };
        int extendMode{ 0 };
        float repeat{ 1.f };
        float scale{ 1.f };
    };
    struct TypedActionSource {
        const Object *object;
        const bAction *action;
        const aiAnimation *animation;
        std::vector<ActionOccurrence> occurrences;
    };
    std::vector<TypedActionSource> typedActionSources;
    /** DNA Drivers (AnimData.drivers / ChannelDriver) for Animation sidecar. */
    struct DriverTargetEmit {
        std::string idCode;
        std::string idName;
        std::string rnaPath;
        std::string bone;
        short transChan{ 0 };
        short flag{ 0 };
        short options{ 0 };
        int idtype{ 0 };
        int contextProperty{ 0 };
        float fallbackValue{ 0.f };
        bool hasFallback{ false };
        bool hasOptions{ false };
        bool hasContextProperty{ false };
        bool hasRotationMode{ false };
        char rotationMode{ 0 };
    };
    struct DriverVarEmit {
        std::string name;
        short type{ 0 };
        short flag{ 0 };
        std::vector<DriverTargetEmit> targets;
    };
    struct DriverChannelEmit {
        std::string ownerName;
        std::string ownerIdCode; // "OB" when from Object.adt
        std::string rnaPath;
        int arrayIndex{ 0 };
        int type{ 0 };
        int flag{ 0 };
        float influence{ 0.f };
        bool hasInfluence{ false };
        std::string expression;
        std::vector<DriverVarEmit> variables;
        std::vector<float> keyTimes; // optional generator FCurve keys
        std::vector<float> keyValues;
    };
    std::vector<DriverChannelEmit> driverChannels;
    /** Scene volumes[] entries (Principled Volume bind). */
    std::vector<rapidjson::Document> volumeJsonEntries;
    /** C13 PointInstancer pending (particle collection/object instances). */
    struct PointInstancerPending {
        std::string emitterName;
        std::string systemName;
        std::string settingsName;
        std::string collectionName;
        std::string instanceObjectName;
        short ren_as{ 0 };
        short from{ 0 };
        short distr{ 0 };
        int flag{ 0 };
        int totpart{ 0 };
        int seed{ 0 };
        float size{ 0.f };
        float randsize{ 0.f };
        float jitfac{ 0.f };
        short part_type{ 0 };
        short phystype{ 0 };
        short draw_as{ 0 };
        int draw{ 0 };
        int userjit{ 0 };
        int grid_res{ 10 };
        float grid_rand{ 0.f };
        float randlife{ 0.f };
        float randlength{ 0.f };
        short hair_step{ 5 };
        short draw_step{ 2 };
        short ren_step{ 3 };
        /** DNA normfac; emit hair_length = normfac*4 when hasHairLength. */
        float normfac{ 1.f };
        short rotmode{ 0 };
        short avemode{ 0 };
        float phasefac{ 0.f };
        float randphasefac{ 0.f };
        float avefac{ 0.f };
        float randrotfac{ 0.f };
        float tanphase{ 0.f };
        /** DNA Object.scale for Host FACE area-weight (PART_EDISTR object space). */
        float emitterObjectScale[3]{ 1.f, 1.f, 1.f };
        std::string part_kind;
        std::string ren_as_kind;
        std::string from_kind;
        std::string distr_kind;
        bool hasPartType{ false };
        bool hasHairLength{ false };
        bool hasRotmode{ false };
        bool hasAvemode{ false };
        bool hasPhasefac{ false };
        bool hasRandphasefac{ false };
        bool hasAvefac{ false };
        bool hasRandrotfac{ false };
        bool hasTanphase{ false };
        bool hasEmitterObjectScale{ false };
        bool hasPhystype{ false };
        bool hasDrawAs{ false };
        bool hasDraw{ false };
        bool hasUserjit{ false };
        bool hasGridRes{ false };
        bool hasGridRand{ false };
        bool hasRandlife{ false };
        bool hasRandlength{ false };
        bool hasHairStep{ false };
        bool hasDrawStep{ false };
        bool hasRenStep{ false };
        std::vector<std::string> prototypeNames;
        std::vector<int> prototypeCounts;
        std::vector<int> prototypeIndices;
        std::vector<float> positions; // xyz * N from non-hair ParticleData.state.co
        std::vector<float> orients; // wxyz * N
        std::vector<float> scales; // uniform * N = DNA ParticleData.size
        std::vector<int> protoIndices; // per-instance prototype slot
        bool arraysResolved{ false };
        bool needsHairPathEvaluation{ false };
        /** "dna_particles" when arraysResolved (no mesh_face_eval invent). */
        std::string arraysSource;
        /** Coordinate spaces of resolved arrays, when known. */
        std::string positionsSpace;
        std::string scalesSpace;
        /**
         * DNA PointCache Presence (MDD-like Host bind): path + frame/totpoint meta.
         * Assimp does not decode .bphys; omit cachePath when DNA path empty.
         */
        bool hasPointCache{ false };
        int pointCacheFlag{ 0 };
        int pointCacheStep{ 0 };
        int pointCacheStartframe{ 0 };
        int pointCacheEndframe{ 0 };
        int pointCacheTotpoint{ 0 };
        int pointCacheIndex{ 0 };
        short pointCacheCompression{ 0 };
        std::string pointCacheName;
        std::string pointCachePath;
        bool hasPointCacheFlag{ false };
        bool hasPointCacheStep{ false };
        bool hasPointCacheStartframe{ false };
        bool hasPointCacheEndframe{ false };
        bool hasPointCacheTotpoint{ false };
        bool hasPointCacheIndex{ false };
        bool hasPointCacheCompression{ false };
        bool hasPointCacheName{ false };
        bool hasPointCachePath{ false };
    };
    std::vector<PointInstancerPending> pointInstancers;
    /** Material indices with resolved Principled Volume (parallel to materials_raw). */
    std::vector<char> materialHasPrincipledVolume;
    rapidjson::Document khrShapes;
    rapidjson::Document khrMaterials;
    int khrShapeCount{ 0 };
    int khrMatCount{ 0 };

    /** Pending KHR rigid body node (index / filters / joints filled at emit). */
    struct KhrBodyPending {
        std::string name;
        std::string motionType; // empty => collider-only (compound child)
        float mass{ 0.f };
        int shapeIdx{ -1 };
        int matIdx{ -1 };
        int colGroups{ 0 };
        /** Scene mesh index for mesh/convex/trimesh colliders (-1 = implicit shape). */
        int meshIdx{ -1 };
        bool convexHull{ false };
        /** RBO_FLAG_DISABLED -> KHR trigger volume (not a simulated body). */
        bool isTrigger{ false };
    };
    std::vector<KhrBodyPending> khrBodies;

    /** Pending RigidBodyCon -> KHR physicsJoints + node joint attachment. */
    struct KhrJointPending {
        std::string constraintName;
        std::string ob1Name;
        std::string ob2Name;
        short type{ 0 };
        int flag{ 0 };
        float breaking_threshold{ 0.f };
        float limit_lin_x_lower{ 0.f }, limit_lin_x_upper{ 0.f };
        float limit_lin_y_lower{ 0.f }, limit_lin_y_upper{ 0.f };
        float limit_lin_z_lower{ 0.f }, limit_lin_z_upper{ 0.f };
        float limit_ang_x_lower{ 0.f }, limit_ang_x_upper{ 0.f };
        float limit_ang_y_lower{ 0.f }, limit_ang_y_upper{ 0.f };
        float limit_ang_z_lower{ 0.f }, limit_ang_z_upper{ 0.f };
        float spring_stiffness_x{ 0.f }, spring_stiffness_y{ 0.f }, spring_stiffness_z{ 0.f };
        float spring_stiffness_ang_x{ 0.f }, spring_stiffness_ang_y{ 0.f }, spring_stiffness_ang_z{ 0.f };
        float spring_damping_x{ 0.f }, spring_damping_y{ 0.f }, spring_damping_z{ 0.f };
        float spring_damping_ang_x{ 0.f }, spring_damping_ang_y{ 0.f }, spring_damping_ang_z{ 0.f };
        float motor_lin_target_velocity{ 0.f };
        float motor_ang_target_velocity{ 0.f };
        float motor_lin_max_impulse{ 0.f };
        float motor_ang_max_impulse{ 0.f };
    };
    std::vector<KhrJointPending> khrJoints;

    std::vector<std::string> skippedCategories;

    /** Compact BLEND_scene.worldEnv JSON object (Presence - omit when empty). */
    rapidjson::Document worldEnv;
    /** Full HostEval bag for World.nodetree (ShaderNodeOutputWorld). */
    rapidjson::Document worldShaderNetwork;
    /** Per aiLight name: RapidJSON object for lights[] merge (sunAngle / shader network). */
    BlendJsonExtraMap lightSidecarExtras;
    /** FreestyleLineStyle shader bags (ShaderNodeOutputLineStyle). */
    std::vector<rapidjson::Document> lineStyleJsonEntries;

    /**
     * 0al4: ParticleSettings with resolved MTex Images - typed materials emitted
     * after BuildMaterials (Presence typedMaterial = settings DNA name).
     */
    std::vector<const ParticleSettings *> pendingParticleMtex;
};
#if defined(_MSC_VER) && _MSC_VER < 1900
#pragma warning(default : 4351)
#endif

// ------------------------------------------------------------------------------------------------
inline const char *GetTextureTypeDisplayString(Tex::Type t) {
    switch (t) {
    case Tex::Type_CLOUDS: return "Clouds";
    case Tex::Type_WOOD: return "Wood";
    case Tex::Type_MARBLE: return "Marble";
    case Tex::Type_MAGIC: return "Magic";
    case Tex::Type_BLEND: return "Blend";
    case Tex::Type_STUCCI: return "Stucci";
    case Tex::Type_NOISE: return "Noise";
    case Tex::Type_PLUGIN: return "Plugin";
    case Tex::Type_MUSGRAVE: return "Musgrave";
    case Tex::Type_VORONOI: return "Voronoi";
    case Tex::Type_DISTNOISE: return "DistortedNoise";
    case Tex::Type_ENVMAP: return "EnvMap";
    case Tex::Type_IMAGE: return "Image";
    default:
        break;
    }
    return "<Unknown>";
}

} // namespace Blender
} // namespace Assimp

#endif // ! INCLUDED_AI_BLEND_INTERMEDIATE_H
