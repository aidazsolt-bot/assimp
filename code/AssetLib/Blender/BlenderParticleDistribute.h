/*
Open Asset Import Library (assimp)
----------------------------------------------------------------------
Copyright (c) 2006-2026, assimp team
----------------------------------------------------------------------
*/

/** @file BlenderParticleDistribute.h
 *  Host-reference FACE distribute math (recipe face_area_seed_v1).
 *
 *  Assimp emit no longer calls this (2026-11-30 DNA/RNA Presence only).
 *  Host should port this recipe when arraysResolved=false and hostEval.recipe
 *  is face_area_seed_v1. Not bit-identical to Blender depsgraph / psys_frand.
 */
#ifndef INCLUDED_AI_BLENDER_PARTICLE_DISTRIBUTE_H
#define INCLUDED_AI_BLENDER_PARTICLE_DISTRIBUTE_H

#include "BlenderScene.h"
#include <vector>

namespace Assimp {
namespace Blender {

struct ParticleFaceDistributeParams {
    int totpart{ 0 };
    int seed{ 0 };
    short from{ 0 }; // PART_FROM_FACE == 1
    short distr{ 0 }; // PART_DISTR_JIT == 0, RAND == 1
    int flag{ 0 }; // PART_TRAND (1<<7), PART_EDISTR (1<<8)
    float jitfac{ 1.f };
    int userjit{ 0 };
    float size{ 1.f };
    float randsize{ 0.f };
    /** RNA hair_length (= DNA normfac*4). 0 => scale uses size only. */
    float hairLength{ 0.f };
    /** Object DNA scale[3] for area weights in object space (Blender PART_EDISTR). */
    float objectScale[3]{ 1.f, 1.f, 1.f };
    std::vector<int> prototypeCounts;
};

struct ParticleFaceDistributeResult {
    std::vector<float> positions; // xyz * N (mesh/object-local)
    std::vector<float> orients; // wxyz * N
    std::vector<float> scales; // uniform * N
    std::vector<int> protoIndices;
    /** Object-space triangle area of the face that received each particle (Presence). */
    std::vector<float> faceArea;
    /** Normalized emit weight faceArea/sumAreas for that face (Presence). */
    std::vector<float> emitWeight;
};

/**
 * Recipe face_area_seed_v1 (Assimp interim / Host port reference):
 *
 * positions[i] (emitterLocal):
 *   - triangulate emitter mesh; weight by object-space area (vert * objectScale)
 *   - pick face: if flagTrand: HashFloat(seed,p+1)*totArea else uniform (p+0.5)/N
 *   - barycentric u,v = HashFloat(seed,p+101/202) jittered by jitfac around 1/3
 *   - pos = w*v0 + u*v1 + v*v2 (mesh-local verts)
 *
 * orients[i] (proxy):
 *   - quat aligning +Z to face normal (NOT Blender pathcache pamat)
 *
 * scales[i] (proxy size_times_hair_length):
 *   - r = HashFloat(seed, p+303)
 *   - psz = size * (1 - randsize * r)
 *   - scale = psz * hair_length   (hair_length=0 => *1)
 *
 * Blender Dupli (object_dupli.cc) for hair+collection is different:
 *   - size = ParticleData.size (psys_frand seeded)
 *   - scale = pathcache chord len (psys_get_dupli_path_transform)
 *   - instance *= size * scale
 *   - orient from path pamat when PART_ROT_VEL
 *
 * Returns true when Mesh has faces and totpart > 0 and from==FACE.
 */
bool BlendDistributeParticlesOnMeshFaces(
        const Mesh &mesh,
        const ParticleFaceDistributeParams &params,
        ParticleFaceDistributeResult &out);

} // namespace Blender
} // namespace Assimp

#endif
