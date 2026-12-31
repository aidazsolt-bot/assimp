# Generic mesh / material / animation sidecar API

BLEND DNA/SDNA/RNA inventory (Arris status + empty Host Look columns):
`doc/BLEND_DNA_RNA_CHECKLIST.md` (Host copy: `RenderAssimp2026/docs/BLEND_DNA_RNA_CHECKLIST.md`).

ABI-safe side channels for importer data that do **not** fit the public
`aiMesh` / `aiMaterial` / `aiAnimation` / `aiScene` layout (avoids the ABI break class of
[PR #6593](https://github.com/assimp/assimp/pull/6593)).

Header: `include/assimp/sidecar.h`

## What it stores

### Mesh sidecar (`aiMeshSidecar`)

Per mesh index (same indexing as `aiScene::mMeshes`):

| Field | Meaning |
|---|---|
| `aiSidecarBuffer[]` | Named attribute buffers (name, component type, tightly packed bytes) |
| `mExtrasJson` | UTF-8 JSON object: merged mesh + primitive `extras` |
| `mExtensionsJson` | UTF-8 JSON object: merged mesh + primitive `extensions` |

Scene metadata: `AI_METADATA_MESH_SIDECAR` (`bool`).

### Material sidecar (`aiMaterialSidecar`)

Per material index (same as `aiScene::mMaterials` / `aiMesh::mMaterialIndex`):

| Field | Meaning |
|---|---|
| `mExtensionsJson` | UTF-8 JSON object of **unmapped** material extensions |

Do **not** put material extensions on `aiMeshSidecar`. Scene metadata:
`AI_METADATA_MATERIAL_SIDECAR` (`bool`).

### Animation sidecar (`aiAnimationSidecar`)

Per animation index (same as `aiScene::mAnimations`):

| Field | Meaning |
|---|---|
| `mExtensionsJson` | UTF-8 JSON: at least `KHR_animation_pointer.channels[]` |
| `aiSidecarBuffer[]` | Named float sampler curves (`sampler_N_input` / `sampler_N_output`) |

Assimp does **not** play pointer animations. The host samples buffers and applies
JSON Pointers. Scene metadata: `AI_METADATA_ANIMATION_SIDECAR` (`bool`).

Lifetime = scene. **Not** preserved by `aiCopyScene` / SceneCombiner.

## Consumer example

```cpp
#include <assimp/sidecar.h>
#include <assimp/Importer.hpp>
#include <assimp/postprocess.h>

Assimp::Importer importer;
const aiScene *scene = importer.ReadFile("model.gltf", aiProcess_ValidateDataStructure);
if (aiSceneHasMeshSidecar(scene)) {
    const aiMeshSidecar *sc = aiGetMeshSidecar(scene, 0);
    for (unsigned int i = 0; i < sc->mNumBuffers; ++i) {
        const aiSidecarBuffer &b = sc->mBuffers[i];
        // b.mName e.g. "_SCALE"; b.mData tightly packed floats/ints
    }
    if (sc->mExtrasJson) {
        // parse JSON string of length sc->mExtrasJsonLength
    }
}
if (aiSceneHasMaterialSidecar(scene)) {
    const aiMaterialSidecar *msc = aiGetMaterialSidecar(scene, mesh->mMaterialIndex);
    // msc->mExtensionsJson: e.g. KHR_materials_iridescence object
}
if (aiSceneHasAnimationSidecar(scene)) {
    const aiAnimationSidecar *asc = aiGetAnimationSidecar(scene, 0);
    // asc->mExtensionsJson: KHR_animation_pointer channels
    // asc->mBuffers: float times / values named by inputBuffer / outputBuffer
}
```

## glTF2 importer behaviour

Standard semantics (`POSITION`, `NORMAL`, `TANGENT`, `TEXCOORD_*`, `COLOR_*`,
`JOINTS_*`, `WEIGHTS_*`) stay on `aiMesh`. Anything else (typically `_`-prefixed
application attributes) is extracted with the same vertex remapping as
positions and attached via `AttachMeshSidecar`.

Mesh- and primitive-level `extras` / `extensions` are serialized to JSON on the
same mesh sidecar bag.

### Material: `KHR_materials_iridescence`

Assimp does **not** yet write typed `AI_MATKEY_IRIDESCENCE_*` properties. Until
that exists, the glTF2 importer attaches a material sidecar whose
`mExtensionsJson` contains only keys **present in the source** (no Assimp
defaults such as factor=0 / ior=1.3 when omitted; no non-finite floats).

Texture objects include a resolved `path` (same rules as `aiMaterial::GetTexture`:
external URI or `*N` embedded). glTF `index` alone is never enough for the
RenderAssimp pack. `texCoord` / transform `scale` are emitted only when authored.

Fixtures: `test/models/glTF2/SidecarCustomAttr/`,
`test/models/glTF2/SidecarIridescence/`.

### Animation: `KHR_animation_pointer`

Classic channels (`target.node` + `translation` / `rotation` / `scale` / `weights`)
still fill `aiNodeAnim` / morph channels.

Channels with `path: "pointer"`:

| Pointer | Assimp behaviour |
|---|---|
| `/nodes/N/translation\|rotation\|scale\|weights` | Mapped to classic `aiNodeAnim` / morph (v1 convenience) |
| Anything else (materials, texture transforms, lights, cameras, ...) | Animation sidecar |

Sidecar JSON (authored keys only) example channel entry:

```json
{
  "sampler": 0,
  "pointer": "/materials/0/pbrMetallicRoughness/baseColorFactor",
  "interpolation": "LINEAR",
  "inputBuffer": "sampler_0_input",
  "outputBuffer": "sampler_0_output",
  "outputComponents": 4
}
```

Buffers are float (`5126`), tightly packed. Input is SCALAR times in seconds.
Output element count matches the accessor (`3x` input count for `CUBICSPLINE`).
An animation that has only pointer channels still creates `aiAnimation` (name /
duration / ticks) with `mNumChannels == 0`; duration is derived from sidecar
input times when needed. `aiProcess_ValidateDataStructure` allows that case when
an animation sidecar is attached.

Fixtures: `SidecarAnimPointerMaterial/`, `SidecarAnimPointerTexTransform/`,
`SidecarAnimPointerMixed/`.

## Babylon mapping (RenderAssimp2026 follow-up)

Goal: feed BabylonNative without `BABYLON.SceneLoader.Append`, using Assimp as
the only importer. Suggested mapping for a future app bridge:

| Assimp | Babylon |
|---|---|
| `aiMesh` positions / normals / UVs / indices | `VertexData` / `BABYLON.Mesh` |
| `aiMaterial` + `GltfMaterial.h` keys | `PBRMaterial` (MR, clearcoat, transmission, volume, sheen, …) |
| `aiAnimation` / node channels | `Animation` / `AnimationGroup` (group packaging is app-side) |
| `aiAnimationSidecar` (`KHR_animation_pointer`) | Host samples buffers + applies pointers (materials / UV transform / ...) |
| `aiMesh::mAnimMeshes` | morph target influences |
| `AI_MATKEY_UVTRANSFORM` | texture `uAng` / `uScale` / `uOffset` |
| Sidecar buffer `"_FOO"` | `mesh.setVerticesData("_FOO", floats, false, components)` or custom `VertexBuffer` |
| Sidecar `mExtrasJson` | `mesh.metadata` / `mesh.extras` |
| Sidecar `mExtensionsJson` | inspect for app-specific extensions not yet mapped to material keys |

Out of scope for the Assimp sidecar branch itself: Embedding bind, replacing
`look_babylon_scene.js` Append, NativeDraco path changes.

### Transmission: file data vs Babylon runtime (honest split)

Symptom often reported when skipping `SceneLoader.Append`:

> Transmission factors are set, but Babylon needs an opaque-scene RTT
> (`TransmissionHelper` from the glTF loader). Assimp pack without Append
> falls back to IBL refraction only - gloss/tint OK, no real see-through
> (e.g. cloth behind dragon glass).

| Piece | In the glTF/model file? | Assimp today | Sidecar? |
|---|---|---|---|
| `KHR_materials_transmission` factor / texture | **Yes** | Already on `aiMaterial` (`AI_MATKEY_TRANSMISSION_FACTOR` / `AI_MATKEY_TRANSMISSION_TEXTURE`) | **No** - not needed |
| `KHR_materials_volume` thickness / attenuation | **Yes** | Already on `aiMaterial` volume keys | **No** - not needed |
| Opaque-scene color buffer / `TransmissionHelper` RTT | **No** - runtime only | Cannot invent a framebuffer | **No** - never |
| Binding `subSurface.refractionTexture` to that RTT | **No** - engine wiring | App / Babylon JS | **No** |

So: Assimp (and sidecar) can deliver **authored** transmission numbers honestly.
They **cannot** deliver "true see-through" - that is Babylon painting an opaque
pass into a render target and sampling it as refraction, which
`babylonjs.loaders` + `TransmissionHelper` set up on Append. Without Append the
host must build the same pass (see `ensureOpaqueTransmissionPass` /
`refractionTexture` in RenderAssimp2026 `look_babylon_scene.js`).

Sidecar is for **missing file payload** (custom attrs, extras JSON), not for
**missing renderer features**.

## Physics sidecar

Scene-level bag for `KHR_implicit_shapes` + `KHR_physics_rigid_bodies` (see `AI_METADATA_PHYSICS_SIDECAR`).

- `aiSceneHasPhysicsSidecar` / `aiGetPhysicsSidecar`
- JSON is built generically by scanning the glTF document:
  - copy root `KHR_implicit_shapes` / `KHR_physics_rigid_bodies` when present
  - walk every `nodes[i]`; if it has `extensions.KHR_physics_rigid_bodies`, append
    `{index,name,KHR_physics_rigid_bodies}` to `nodes[]`
  - `nodeNames[]` lists those names in the same order (fallback `node_<index>` if unnamed)
- `index` is the glTF `nodes[]` array index (not DFS order under Assimp's synthetic ROOT).
- Host walks `nodeNames` / `nodes` - do not hardcode author-specific body names in Assimp.
- Assimp does not simulate; host (Bullet) steps and writes node TRS.
- Collider `geometry.mesh` stays in the JSON bag only. Do **not** promote those
  meshes onto `aiNode::mMeshes` (proxies are often intentionally mesh-less).

### SC4 orphan collider soups (`KHR_physics_collider_meshes`)

Meshes referenced only via `collider.geometry.mesh` (not on any draw node) are
Force-Retrieved into `aiScene::mMeshes` **without** attaching them to
`aiNode::mMeshes`, and their triangle soups are also embedded in the physics
JSON bag:

```json
"KHR_physics_collider_meshes": {
  "meshes": [
    { "index": 37, "name": "proxy-spiral", "positions": [x,y,z,...], "indices": [i0,i1,i2,...] }
  ]
}
```

- `index` = authored glTF mesh index (or BLEND `aiScene::mMeshes` index).
- `positions` = tightly packed float xyz; `indices` = uint triangle list.
- Host should prefer this bag for orphan soups (Presence); may also resolve by
  mesh name from `mMeshes` when Force-Retrieve included them.

Fixture: `test/models/glTF2/SidecarPhysicsRigidBodies/` (generic `BodyDynamic0` /
`BodyKinematic0` names only for local geometry; tests walk JSON structure).

### BLEND `BLEND_physics_*` inventory (Arris)

Soft/cloth/fluid/smoke/particles/rigidbody nodes share:

| Field | Meaning |
|---|---|
| `index` | Pre-order DFS under Assimp `<BlenderRoot>` (same order as Host `skinNodes`) |
| `name` | Blender Object name (`aiNode::mName`) |
| `modifier` / `type` / `settings` | Presence + DNA settings when available |

Fluid / smoke nodes additionally bind the visual mesh:

| Field | Meaning |
|---|---|
| `meshes` | `aiScene::mMeshes` indices on that node |
| `materialIndex` / `materialName` | Primary (`meshes[0]`) material |
| `materials[]` | Unique `{index,name}` for all meshes on the node |
| `settings.fluid_role` | `domain` \| `flow` \| `inflow` \| `outflow` \| `obstacle` \| `collision` \| `guide` \| (`particle`/`control` Elbeem) |
| `settings.domain_type` | authored string `gas` \| `liquid` (omit if unread); Elbeem Domain → `liquid` |
| `settings.cache` | directory + frame range when Domain/Fluidsim `surfdataPath` present |
| `settings.maxres` / `res` / `base_res` | Domain resolution Presence when SDNA resolves |
| `settings.adaptive` | `{margin,res,threshold}` when adapt_* DNA Present; `use_adaptive_domain` when flags bit set |
| `settings.cache_data_format` / `openvdb_data_depth` | OpenVDB cache format/depth Presence (+ `_kind` labels) |
| `settings.flow` | `type` + `flow_type` (`smoke`\|`fire`\|`smoke_fire`\|`liquid`) + density/fuel/temp/behavior |
| `settings.effector` | FluidEffector DNA (surface_distance, guide_mode, …) when EFFEC |
| legacy Fluidsim | `source:FluidsimModifierData` + `fluidsim_type` bits + bake/res/viscosity Presence |

`BLEND_physics_cloth` (sculpt brushes): DNA field list from blender.git `makesdna/DNA_brush_types.h` + `DNA_brush_enums.h` (+ `DNA_scene_types.h` for `Sculpt`). When `sculpt_tool` / `sculpt_brush_type` is Cloth (`26`) or Boundary (`30`), emit inventory `source:Brush` with resolved `sculpt_tool_kind`, cloth block (`cloth_*` + kinds), `flag2` / `cloth_pin_simulation_boundary` / `cloth_use_collision`, and for Boundary also `boundary_deform_*` / `boundary_falloff_*` / `boundary_offset`. Optional `source:Sculpt` with `gravity_factor` and `gravity_object` name when DNA resolves them. Classic `ClothModifierData` / hair `clmd` emit typed `settings.sim_parms` / `coll_parms` Presence (scalars, vgroups, `effector_weights` when the pointer resolves, collision `group` name when set). Dynamic Paint typed `settings.canvas.surfaces[]` and brush `paint_ramp`/`vel_ramp` when DNA converts. Ocean/Solidify bags carry the file SDNA scalars (`geometry_modeCode`, Solidify DNA `offset` plus `thickness`). Geometry Nodes cloth (`NodesModifierData`) in this bag keeps `source:NodesModifierData` plus stored `node_group` / `properties` / `inputs` / `flag` / `bake_target` (no invented `ClothSimSettings`). Probe: `cloth_brushes_demo.blend`, `blender.org__cloth_tear_space_fabric.blend`.

`BLEND_physics_collision`: Collision modifier bind and/or `Object.pd` (PartDeflect) friction/damping Presence — no Name-Score. When `forcefield!=0`: numeric `forcefield` + `forcefield_kind` (`force`/`wind`/`vortex`/… from `ePFieldType`) + `f_strength`. Falloff/flow DNA when Present: `f_damp`/`f_flow`/`f_size`/`f_power`/`maxdist`/`mindist`/`f_power_r`/`maxrad`/`minrad`/`f_noise`/`seed` (omit unread). ParticleSettings bags emit `effector_weights` (`weight[]`, `all`/`weightAll`=weight[0], `global_gravity`) when Converted.

`BLEND_modifier_curve`: CurveModifier DNA — `curveObject`, `defaxis`, optional `vgroup`.

`BLEND_modifier_nodes`: Geometry Nodes hulls that are not name-routed into another physics bag (`source:NodesModifierData`, same `properties`/`inputs`/`node_group` keys as above). Name-routed GN cloth/particle/soft/fluid stay in those bags with the same payload.

`BLEND_physics_particles`: `part_kind` from DNA `eParticleType` (`hair`, `emitter`, `fluid_spray`, …); `ren_as_kind`; `path_start`/`path_end` when SDNA present. When `phystype` SDNA present: numeric `phystype` + `phys_kind` (`newtonian`/`keyed`/`boids`/`fluid`/`no`). Hair thickness Presence when SDNA present: `rad_root`/`rad_tip`/`rad_scale`/`shape`/`shape_flag` (+ `use_close_tip` when `PART_SHAPE_CLOSE_TIP`); Cycles uses these, not `size`. **0al13:** when DNA `rad_*` unresolved, fill from `ParticleSettings.id.properties["cycles"]` (`root_width`→`rad_root`, `tip_width`→`rad_tip`, `radius_scale`→`rad_scale` or Blender default `0.01` when group Present with root/tip, `use_closetip`→`use_close_tip`) — never invent from `size`. **0al6** when SDNA `omat` present: numeric `omat` + `typedMaterial` = PATH object/mesh slot mat name when `omat>=1` resolves (mat ensured in typed scene even if unused on faces); **`settingsMaterial`** = ParticleSettings id when MTex maps queue the synthetic influence mat (0al4). **0al5 Child-Distribution** when SDNA present: `childtype`/`child_type`, `child_nbr`|`child_percent`, `ren_child_nbr`|`child_render_percent`, `child_flag` (+ curve/noise bools when bits set), `childrad`/`childsize`/`childrandsize`/`childflat`/`parents`/`child_seed`, `clumpfac`/`clumppow`, **0al68** `clump_noise_size` + `rough1`/`rough1_size`/`rough2`/`rough2_size`/`rough2_thres`/`rough_end`/`rough_end_shape` (DNA floats; omit unread — Host `do_clump`/`do_rough`), `kink`/`kink_kind` + `kink_amp`/`kink_freq`/`kink_shape`/…, `parting_*`/`branch_thres`/`clength`/`clength_thres`; optional `child_effect`/`child_long_hair`/`child_guide` when `flag` bits set. Host expands children after parents; no invent / no Depsgraph child paths. No invent for dust/damage (no DNA types).

**Emitter / Force Presence (2026-11-26 / 0al47 / 0al48):** classic DNA as above. Geometry Nodes modifier (`NodesModifierData`) Presence on **every** physics bag that holds the hull (`BLEND_physics_particles` / `_cloth` / `_softbody` / `_fluid` and `BLEND_modifier_nodes`): Convert `settings` or 4.x/5.x `settings_legacy`; emit `node_group`, `settingsField`, `flag`, `bake_target` when DNA Present; `properties` = stored IDProperty GROUP children by identifier; `inputs` = `Input_*` / `Socket_*` values labeled from DNA socket names (`bNodeTree.inputs` / `inputs_legacy`, else Group Input node `outputs` identifier->name). Omit `_use_attribute` / `_attribute_name` from `inputs` (they stay in `properties`). Particle convenience keys when those socket labels resolve: `totpart` (`Count`/`Amount`/`Number` only — never from `Lifetime`), `emissionDensity`, `lifetime`, `attractionStrength` + `forcefield_kind:"attraction"`, `gravity[]` + `phys_kind:"newtonian"`. Unmatched GN modifiers are `deferred` into `BLEND_modifier_nodes` (not `unreadable`). Unevaluated GN fracture stays skipped. Stack `$mod.blend.stack` / `stackJson` bag uses the same classifier as Collect (modifier + owning object name). No Name-Score for solver kind; no invented ClothSimSettings from GN. Host Force-Step from these keys.

**0al4 PS density mask / texture influence:** when DNA resolves:

| Key | Meaning |
|---|---|
| `settings.vertexGroups` | Named slots from `ParticleSystem.vgroup[]` → `Object.defbase` / `Mesh.vertex_group_names` (`density`, `length`, …); optional `*Neg` when `vg_neg` bit set |
| `settings.faceMask` / `faceDensity` | Faces with density-VG avg weight > 0 from DNA `MDeformVert` (`faceMaskSource=vertex_group_density`) |
| `settings.densByVert` (0al67) | Continuous dens VG weights `float[nEmitterVerts]` (`densByVertSource=vertex_group_density`); omit when dens VG unread. `faceMask` stays binary dens>0 faces |
| `settings.clump_noise_size` / `rough1*` / `rough2*` / `rough_end*` (0al68) | DNA ParticleSettings floats when SDNA resolves; omit unread (no RNA-default invent). Host applies `do_clump`/`do_rough` |
| `settings.*` ParticleSettings DNA (full scalar/array Presence) | All SDNA-resolved ParticleSettings scalars/arrays under DNA names (2.x-5.x field set from blender.git); omit unread. See `doc/BLEND_PARTICLE_CYCLES_FIELD_INVENTORY.md` |
| `settings.cycles.*` / scene `cycles.*` / `cycles_curves.*` | Engine IDProp shade modules dumped as nested objects when Present; flat `cycles_curves_shape`/`_subdivisions` aliases kept |
| `settings.typedMaterial` | DNA `ParticleSettings` ID name — Host finds typed `aiMaterial` with that `?mat.name` carrying Particle MTex maps |
| `hairPaths.birthFace[]` | Per-strand DNA `ParticleData.num` when resolved (tessellated face index) |
| `hairPaths.fuv[]` | Per-strand DNA `ParticleData.fuv[4]` (birth bary on face) — **0al9** dens sample UV |
| `hairPaths.foffset[]` | Per-strand DNA `ParticleData.foffset` |
| `hairPaths.num_dmcache[]` | Per-strand DNA `ParticleData.num_dmcache` when Present |
| `hairPaths.flag[]` / `unexist[]` | DNA `ParticleData.flag` + `PARS_UNEXIST` bools |
| `hairPaths.alive[]` | DNA `ParticleData.alive` labels (`ALIVE`/`DEAD`/`UNBORN`/`DYING`/`KILLED`); `UNEXIST` if flag bit; omit array unless every hair strand resolves |
| `settings.show_dead` / `show_unborn` | DNA `ParticleSettings.flag` `PART_DIED` / `PART_UNBORN` — true-only Presence (Host default off) |
| `hairPaths.evalFrame` | MeshCache `eval_frame` on same object when Present (**0al3**) |
| `settings.seed` | DNA `ParticleSystem.seed` when Present (`psys_frand`) |
| `hairPaths.weights` / `editflags` | Per-key `HairKey.weight` / `editflag` when present in file SDNA, parallel to `times`. Strand length is DNA `ParticleData.totkey` when that field is Present (packed `hair` block is sliced; no invented keys). |
| `settings.draw_step` | DNA `ParticleSettings.draw_step` (viewport path cache); omit when unread. Same key on C13 PI nodes. |
| `settings.sim_parms` / `coll_parms` | DNA `ParticleSystem.clmd` (hair dynamics) or object `ClothModifierData`: Presence-only ClothSimSettings / ClothCollSettings (no RNA-default fill). `pointCache` from `clmd.point_cache` / modifier `point_cache`. |
| `hairPaths.particleIndices` / `sizes` | Source `ParticleData` index and, when present in file SDNA, `size` per emitted strand; used to associate hair keys with particle data |
| `childHairPaths.fuv` / `birthFace` / `parent` / `foffset` | DNA `ChildParticle` meta when Present (**0al12**: meta ≠ path bake) |
| `childHairPaths.pa` / `w` | Flattened groups of four `ChildParticle.pa` parent indices and `w` interpolation weights, when present in file SDNA |
| `childHairPaths.arraysResolved` / `pathsResolved` | **`true` only with path keys** (`keyCount>0` + `keyCounts[]` + `positions`/`worldPositions`). Meta-only ChildParticle → `arraysResolved:false`, `pathsResolved:false`, `arraysKind:"childParticleMeta"` (+ optional `skipped[]` `BLEND_C14_child_paths_unresolved:…`) |

**Typed Particle MTex (0al4 — Sidecar `textures[]` decommissioned):** when Image resolves, Assimp emits an `aiMaterial` named after `ParticleSettings` with `$mat.blend.particleSettings=1` and per-slot (`aiTextureType_UNKNOWN`):

| Typed key | Meaning |
|---|---|
| `$tex.file` | Embed `*N` or filepath (same as material maps) |
| `$tex.blend.mapto` | Raw DNA `MTex.mapto` bits (PAMAP_*, not material MAP_*) |
| `$tex.blend.mtexSlot` | DNA `mtex[]` index |
| `$tex.blend.particleInfluence` | Comma-separated PAMAP labels (`density`, `length`, `clump`, …) — key=value only, no JSON |
| `$tex.blend.densityFac` / `lengthFac` / … | DNA fac Presence when SDNA resolves |
| `$tex.blend.blendtype` / `defVar` | DNA `MTex.blendtype` / `def_var` for `texture_value_blend` (**0al9**) |
| `$tex.uvwsrc` | When DNA `texco` has `TEXCO_UV` (or named `uvname` without texco): resolved UV index (`uvname` or default/render after `active_rnd` promote) — never invent 0 if unresolved |

Omit keys when DNA missing — no invent. Host filters palate/cavity strands from Presence (not filenames).

**C14 hair paths:** when DNA `ParticleData.hair[]` / `HairKey` resolves, `settings.hairPaths` with
`arraysResolved:true`, `strandCount`/`keyCount`/`keyCounts[]`, flattened `positions[]`
(`positionsSpace=hair` normally, or `world` for `PSYS_GLOBAL_HAIR`; omitted when the system
flag is absent), optional `times[]`, `weights[]`, `editflags[]` and `worldPositions[]`.
`worldPositions` is stored `world_co`, not guaranteed to match the current frame. When
`part_kind=hair` but no keys in file: `hairPathsResolved:false` + scene `skipped[]`
`BLEND_C14_hair_paths_unresolved:…` (no invent; no Depsgraph). OB_CURVE mesh still
typed NotSupported (separate Curve DNA).

**C14 child hair (`childHairPaths`, 0al12):** `arraysResolved` means **Assimp shipped path key
arrays**, same honesty as parent `hairPaths` / C13 — not “any DNA `child[]` field resolved”.
DNA `ChildParticle` yields metadata (`fuv`/`parent`/`birthFace`/`foffset`/`pa`/`w`);
emit those with `arraysResolved:false` + `pathsResolved:false` + `arraysKind:childParticleMeta`.
Host expands SIMPLE/INTERP from `childtype`+`child_nbr` when no path bake.

`BLEND_physics_blast`: ExplodeModifier inventory (`index`/`settings`); Geometry Nodes fracture is listed under scene `skipped[]` (unevaluated - no invent chunks).

### BLEND `srcVert` (DNA totvert map for MDD / Mesh Cache)

Per `aiMesh` (after BLEND convert, **before** JoinVertices / other remap post-steps).
**This is the Host bind map** — Assimp never reads/parses MDD bytes into `aiAnimMesh`.

| Field | Meaning |
|---|---|
| Mesh sidecar buffer `srcVert` | `uint32[mNumVertices]`: `srcVert[iAssimp] = iDna` (`iDna` in `[0, totvert)`) |
| JSON `BLEND_srcVert` | `buffer`/`count`/`totvert`/`componentType=unsignedInt` when map resolved |

UV-splits: several `iAssimp` share the same `iDna`. Host: `pos[iAssimp] = MDD[frame][srcVert[iAssimp]]`.
No invent; omit buffer if unresolved. Disable `aiProcess_JoinVertices` (and similar remaps) when consuming this map.

### BLEND `BLEND_mesh_cache` (0al — paths only)

Mesh Cache / Mesh Sequence Cache inventory in the **Physics** bag (`BLEND_mesh_cache.nodes[]`).
Assimp does **not** decode `.mdd` / `.abc` / `.pc2` (no typed MeshCache morph anim) —
Host loads files via `cachePath` + `srcVert` (like textures / MTL).

| Field | Meaning |
|---|---|
| `index` / `name` / `meshes[]` | Same DFS bind as fluid domain |
| `type` | `mesh_cache` (MDD/PC2) or `mesh_sequence_cache` (Alembic/USD) |
| `settings.cacheKind` | `mdd` \| `pc2` \| `alembic` \| `usd` (DNA type, else authored path suffix) |
| `settings.cacheFileType` | Raw DNA `CacheFile.type` int when MeshSeqCache |
| `settings.cachePath` | DNA filepath Presence (`//…` or absolute); omit if empty |
| `settings.cachePathBlendRelative` | `true` when path starts with `//` |
| `settings.objectPath` | Archive object path (MeshSeqCache) when authored |
| `settings.cacheFile` / frame keys | CacheFile ID name + frame/offset Presence |
| `settings.eval_frame` / `frame_start` / … | MeshCache timing Presence (no invent) |
| `settings.restAvgNormal` | DNA mesh-local average face normal when geometry resolves (0ak eye/mouth shells) |
| `settings.restAvgNormalSpace` | `meshLocal` when `restAvgNormal` present |

Assimp still does **not** evaluate Alembic/MDD into vertex buffers (Host loads cache). `restAvgNormal` is DNA rest Presence only.

Missing path → no `cachePath` + optional scene `skipped[]` `BLEND_mesh_cache_no_path:…`.

### BLEND C13 PointInstancer — DNA / PointCache; Host owns array eval

`BLEND_point_instancers.nodes[]` emits DNA bind for Host. Assimp does **not** invent FACE TRS.

| Arrays | When |
|---|---|
| `arraysResolved:true` + `arraysSource=dna_particles` | Non-hair `ParticleSystem.particles[]` state in world space; `scales[]` is raw particle size, not a complete instance transform |
| `arraysResolved:false` + `hostEval{}` | No resolved instance transforms, including hair object/collection instances — **Host** builds arrays (recipe below) |

| Host-eval DNA Presence (always when PI node emitted) | |
|---|---|
| `totpart` `seed` `size` `randsize` `jitfac` `from`/`from_kind` `distr`/`distr_kind` `flag` `flagTrand` `flagEdistr` | emit/distribute |
| `part_type` `part_kind` `ren_as`/`ren_as_kind` `draw`/`drawRandGr` `rotmode` `avemode` `phasefac` `randphasefac` `avefac` `randrotfac` `tanphase` | type / pick / orient+phase DNA (omit unread) |
| `normfac` `hair_length` (`normfac*4`) `hair_step` `draw_step` `ren_step` `randlength` | hair length / path-res Presence |
| `emitterObjectScale[3]` `emitterMeshIndex` (+ `emitterMeshIndices` if multi) | FACE mesh + area-weight space |
| `prototypes[]` (`name` `count` `nodeIndex` `meshIndex`) | collection/object instances |
| `hostEval` (when arrays unresolved) | `arraysOwner=host`; `hair_path_v1` requests hair-path evaluation when stored particles exist; `face_area_seed_v1` is the documented proxy when they do not |

| PointCache Presence (`pointCache{}`) | When DNA `ParticleSystem.pointcache` / `ptcaches` resolves |
|---|---|
| `flag` / `step` / `startframe` / `endframe` / `totpoint` / `index` / `compression` / `name` | DNA fields when present |
| `cachePath` + optional `cachePathBlendRelative` + `cacheKind=bphys` | DNA `PointCache.path` non-empty — **same Host form as MDD** |
| empty path | no `cachePath`; scene `skipped[]` `BLEND_point_cache_no_path:…` |

#### Host recipe `face_area_seed_v1` (Assimp interim; port in Host)

Reference implementation: `BlenderParticleDistribute.cpp` (not called from emit).

```
positions[i] emitterLocal:
  triangulate emitter mesh; weight by object-space area (vert * emitterObjectScale)
  pick face: flagTrand ? Hash(seed,p+1)*totArea : (p+0.5)/N * totArea
  bary u,v = Hash(seed,p+101/202) jittered by jitfac around 1/3
  pos = w*v0 + u*v1 + v*v2

orients[i] proxy: quat +Z -> face normal  (Blender hair: pathcache pamat)

scales[i] proxy size_times_hair_length:
  r = Hash(seed, p+303)
  scale = size*(1-randsize*r) * hair_length   (hair_length absent => *1)

Blender Dupli (hair + collection) truth:
  size = ParticleData.size (psys_frand tables, seeded)
  scale = pathcache chord len (psys_get_dupli_path_transform)
  instance *= size * scale
```

Assimp does **not** decode `.bphys` / `mem_cache`. Cityscapes: empty `particles[]` + empty PointCache path → Host eval required.

KHR rigid (same bag):

- `collisionFilters` from `RigidBodyOb.col_groups` (`System_N` bits)
- `physicsJoints` + node `joint` from `RigidBodyCon` (limits/motors/springs when flagged)
- Passive children under a parent emit collider-only (Host compounds)
- `Shape_Trimesh` / `Shape_ConvexH` -> `collider.geometry.mesh` + soup in `KHR_physics_collider_meshes` (not empty implicit hull)
- `RBO_FLAG_DISABLED` -> node `trigger` (volume), not a simulated motion body

Domain meshes stay on `aiNode::mMeshes`; Host may hide opaque domains via sidecar.

### BLEND C6 packed Images (Arris)

Blender 2.77+ / 4.x store embeds in `Image.packedfiles` (`ImagePackedFile`), not only
deprecated `Image.packedfile`. Assimp reads both and emits `aiTexture` (`*N`) +
`aiTextureType_BASE_COLOR` / `DIFFUSE` when C6 finds Image Texture links (incl.
`ShaderNodeMix` chains) or falls back to packed paint maps (`layer_*_base.png`)
matched by material name (e.g. splash House of Chores). Grease Pencil strokes are
out of scope.

**Map inventory (2026-11-22 / typed leftover 2026-11-26):** `maps.inventory[]` holds
only what is **not** fully typed. Fully typed = `$tex.file` + `$tex.blend.usage`
(plus socket/node when DNA yields them; `$tex.uvwsrc` when UV resolves) - those
entries are **removed** from inventory. Stay in inventory: linked-but-not-yet-typed,
unlinked / Previz / Image-ID-only (`linked:false`), and teilresolved (embed/path
yes, slot/uvwsrc/usage no) with honest `hasEmbed` / `usageResolved:false` - never
silent-drop. If nothing leftover, omit the key (no empty array). Do not
retro-link unlinked Previz into Body. Particle Fur (0al4): typed
`ParticleSettings` mat + `$tex.blend.particleInfluence`; Sidecar `textures[]`
removed.

**`$tex.blend.socket` / `$tex.blend.fromSocket` (2026-11-27):** on typed inventory
slots, `$tex.blend.socket` = **destination** socket on the consuming node (e.g.
Mix `Fac`). `$tex.blend.fromSocket` = **source** socket on the Image (or walk
start) that feeds that hit (e.g. Image `Color` / `Alpha` into Mix Fac). Presence
only - omit when unread. Host uses `fromSocket` to pick Alpha vs Color-luma for
mixFac without guessing.

**`$tex.blend.usage` Mix Shader Fac ≠ Mix RGB Fac (2026-11-28):** `mixFac` only when
the Image feeds **Mix / MixRGB** Factor (albedo/color mix). Image → **Mix Shader**
Factor → `shaderMixFac` (not an albedo bake weight). Glossy BSDF Color →
`glossyColor` (`aiTextureType_SPECULAR`), not `baseColor`/`mixColor`.

### BLEND World Env / Skymap (Arris)

When `World.nodetree` has Environment Texture (or Image Tex) -> Background ->
World Output with a resolved Image, Assimp embeds it as `aiTexture` and emits
`SceneSidecarJson.BLEND_scene.worldEnv`:

| Key | Meaning |
|-----|---------|
| `image` / `path` | Image datablock name / filepath when present (Image Texture and Environment Texture nodes) |
| `imageAssigned` | Image/Environment Texture nodes: `false` = DNA `bNode.id` is null (truly unassigned); `true` without `image` = referenced but not resolved (extraction gap) |
| `embed` | `*N` scene texture index when packed |
| `projection` | `equirectangular` (authored Env Texture) |
| `strength` | Background Strength only when socket resolved |

Presence: omit `worldEnv` entirely if no Image (solid Background is not a skymap).
BI procedural `TEX_ENVMAP` without Image stays in `skipped[]` (unchanged).

`BLEND_scene.hair_type` / `hair_type_kind`: DNA `RenderData.hair_type`
(`strand`/`strip`/`cylinder`) — omit when unread. **0al13 / 0al20:** `cycles_curves_shape` /
`cycles_curves_subdivisions` come from `Scene.id.properties["cycles_curves"]` **keys**
only — omit when the key is absent (no RNA default `ribbons` / subdiv `2`). Not
overloaded from `hair_type`. Pre-2.80 `rad_scale` / `use_close_tip` only when the
cycles IDProp **key** is Present (no `0.01` / `true` invent). Shader bag Hair BSDF:
`kind:"Hair"` + `component`/`custom1` from `bNode.custom1` (`0=Reflection`,
`1=Transmission`) when `custom1` is Present.

**Engine IDProps / DNA (whitelist Presence):** IDProperty groups named `cycles`,
`cycles_curves`, `cycles_visibility`, `cycles_custom`, `hydra_storm`, `eevee` dump onto
`BLEND_scene` (Scene), `worldEngine` (World), lights[]/cameras[] extras (Lamp/Camera),
material sidecar, particle `settings`, and `$node.blend.engineIdProps` (Object). **0al62:**
`BLEND_scene.cycles` also gets Cycles addon `version_update.py` fills when IDProp keys are
absent (`samples`/`use_adaptive_sampling`/`use_light_tree`/legacy filter/`light_sampling_threshold`
gates) plus DNA `RenderData.gauss` → `filter_width`/`filter_size` when Present. Unset RNA
defaults (e.g. modern `light_sampling_threshold` 0.01) are **not** invented. **EEVEE
is DNA** `Scene.eevee` → `BLEND_scene.eevee{flag, flag-bit bools, taa_*, volumetric_start/end/tile_size/samples/sample_distribution/light_clamp/shadow_samples/ray_depth, …}` when SDNA Present (0al45; omit members the file does not store)
(not an IDProp). **Hydra DNA** `Scene.hydra` → `BLEND_scene.hydra{export_method,_kind}`;
Storm addon IDProp is `hydra_storm` when Present. Addon junk (blenderkit/SunPos/…) is not
dumped.

**0al64 child hair HostEval:** when DNA `ParticleSystem.child[]` is empty and
`ParticleSettings.childtype` is `PART_CHILD_FACES` (RNA INTERPOLATED), emit
`childHairPaths{arraysKind:"hostEval", hostEval:"hair_child_faces_v1", arraysResolved:false}` —
settings Presence only, no invent ChildParticle. Meta `childParticleMeta` wins when DNA
child Present.

**0al65 material Cycles emission_sampling:** `materials[].cycles.emission_sampling` as
int **0..4** (`NONE`/`AUTO`/`FRONT`/`BACK`/`FRONT_BACK`) when IDProp resolves (string
names normalized to int). Files `<= (3,5,3)` with authored `sample_as_light:false` get
`emission_sampling:0` (Cycles `version_update.py`). Omit when unread — do not invent
AUTO from absent keys or from `sample_as_light:true`.

**0al66 show instancer:** when DNA `Object.duplicator_visibility_flag` Present, emit
`$node.blend.showInstancerRender` / `show_instancer_for_render` and
`$node.blend.visibility.show_instancer_for_render` /
`show_instancer_for_viewport` (bits `OB_DUPLI_FLAG_RENDER` / `VIEWPORT`). Files
`< 280.4` without the DNA field: `versioning_280` from particle
`PART_DRAW_EMITTER` / `OB_DUPLI` (particle/dupli objects only). Omit default-true
non-emitter objects — Host unread leaves SELF.

**ViewLayer / RenderLayer / Collection DNA (BLEND):** `BLEND_scene.viewLayers[]` (2.8+ `ViewLayer`):
`name`, `flag` + `use_render` (bit 0, "Use for Rendering"; Blender renders *all* such layers)
and `use_freestyle`, `layflag` + `use_solid/sky/strand/ao/volumes/motion_blur/grease_pencil`,
`passflag` + `pass_names`, `pass_alpha_threshold`, `cryptomatte_*`, `grease_pencil_flags`,
`samples`, `mat_override`, `world_override`, `id_properties`, `system_properties`,
`freestyle_config`, `eevee`, `aovs[]`, `lightgroups[]`, `basact`, `active_collection`,
`layer_collections` (recursive: `collection`, `flag`, `exclude`, `holdout`, `indirect_only`,
`hide_viewport`, `runtime_flag`, `local_collections_bits`, `children`) and `object_bases[]`
(`object`, raw `flag`/`flag_from_collection`/`flag_legacy`/`local_view_bits`/
`local_collections_bits`, decoded `enabled_viewport`, `enabled_render_collection`, `selectable`,
`holdout`, `indirect_only`, `from_dupli`, `from_set`, and derived **`render`** =
layer `use_render` ∧ collection render-enable ∧ ¬`Object.hide_render`). Excluded collections
have no bases. Fields absent from the file's SDNA are omitted. Pre-2.8 files:
`BLEND_scene.referencedMaterials[]` lists every MA that is referenced by another dumped ID
(`mat`/`ma`/`material` ID-pointer fields in `BLEND_scene.dna.ids`, e.g. `MB.<name>.mat`) but is *not*
imported as an aiMaterial: `{name, useNodes, sidecar}` where `sidecar` is the regular material sidecar
(incl. `BLEND_shader_network`), independent of any mesh/tessellation. Unreferenced, unimported MAs are
not emitted. Matching is by ID name (not library-aware). They are not part of `aiScene::mMaterials`. `BLEND_scene.renderLayersLegacy[]` (`SceneRenderLayer`, raw values + `lay*_layers` bit-index
arrays; no derived decision). Timeline: `frame_current`, `subframe`, `framelen`, `frame_step`,
`preview_frame_start/end`, `active_render_layer`. `$node.blend.renderLayers` lists the layer
names rendering the object; `$node.blend.renderable` additionally requires ≥1 of them (when
base flag info exists). `collections[]` now carries all Collection DNA: `flag`, `hide_select`,
`is_master`, `instance_offset`, `owner_id`, `layer`, `color_tag`, `lineart_*`,
`object_links[]`/`child_links[]` (light-linking state, sort indices), `exporters[]`,
`importer`, `id_properties`.

**Animation / physics DNA (BLEND):** `BLEND_scene.dna.ids.<IDcode>.<ID name>` is a generic,
SDNA-reflective dump (`BlenderDnaDump.h`): every field present in the file's SDNA is emitted
(version differences are automatic; absent fields are simply missing). Selection per ID code:
`OB` → `type` (`OB_*` enum, e.g. 1 mesh, 5 metaball, 10 lamp, 11 camera, 25 armature), `data` (name of
the ID it points to) + `dataType` (that ID's code: `ME`/`MB`/`CU`/`LA`/`CA`/`AR`/…; both absent for
empties), `defbase` (vertex-group names/flags), `adt`, `pose` (`chanbase` with full `bPoseChannel`: loc/quat/eul/size/chan_mat/pose_mat/
pose_head/tail…), `rigidbody_object`, `rigidbody_constraint`, `soft`, `pd`, `particlesystem`,
`modifiers` (Armature/Hook/Cloth/Softbody/Fluid/Collision/ParticleSystem/DynamicPaint/Subsurf/Mirror,
Displace and LaplacianSmooth, among others);
`SC` → `adt`, `r` (RenderData incl. `sfra/efra/cfra`), `physics_settings`, `rigidbody_world`;
`AC`, `AR` (`bonebase`: head/tail/roll/bone_mat/arm_*), `KE`; `PA` (`ParticleSettings`
including schedule, lifetime, `effector_weights`, `fluid` = `SPHFluidSettings`, boids, `mtex[]`),
`MB` (`MetaBall` + `elems[]` `MetaElem`), `MA` (legacy `Material` incl. `vol` = `VolumeSettings`,
halo/strand/SSS fields, `mtex[]` slots with `tex`), `TE` (`Tex`); other IDs → `adt`.
`OB.modifiers[]` additionally carries legacy `SmokeModifierData` (`domain` = `SmokeDomainSettings`,
`flow` = `SmokeFlowSettings`, `coll`) and `FluidsimModifierData`. `OB.particlesystem[]` includes the
particle array (`ParticleData`: state/velocity/birth/death, `hair[]` `HairKey` with `weight`)
and `clmd` cloth settings. `mtex[18]` is emitted as an array with `null` for empty slots.
`ParticleSystem.clmdStatus` distinguishes null, resolved and unresolved pointers when that field
is visited. The generic dump has traversal and array limits: `_truncated:true` on the dumped ID
or root struct reports a limit reached; its absence is not a completeness guarantee (some fields
and pointers are intentionally skipped). The separate C14 arrays are not subject to that budget.
When reached, `ParticleSystem.particles` and its saved `HairKey` arrays are not cut at the
generic array or scalar budget. `ParticleData.boid` denotes one `BoidParticle`, not the rest of
its shared block.

**Review required:** The dumper's limits are Assimp limits, not Blender format limits:
600,000 scalar values per root, 65,536 entries for limited arrays, depth 24, and 200,000
elements per linked list. Review their necessity and impact on saved-data completeness,
including the scoped ParticleData and IDProperty exceptions, and how to handle malformed
inputs and cycles without silently omitting valid stored data.

Stored `IDProperty` pointers named `properties` or `system_properties` are traversed. Their raw
SDNA fields are retained and `value` additionally contains the typed stored payload: numeric
scalars and arrays, strings, byte-string arrays, ID names, or embedded/property-pointer arrays.
Groups are in `data.group`; `valueStatus` reports unsupported or unresolved payloads.
The specialized Node/engine IDProperty paths also retain stored string lengths and double-array
precision. These additions do not make the generic DNA dump a complete archive.
Node trees (`nodetree`), caches and GPU data are skipped. `source.framesPerSecond` /
`timeCodesPerSecond` and `aiAnimation::mTicksPerSecond` come from `Scene.r.frs_sec`
(DNA `short`) / `frs_sec_base`.
Structs are objects, `ListBase` an array of objects (each with `_dna`), ID pointers the ID name,
bone/group references the name. Runtime pointers, `_pad`, and particle/path-cache data are skipped.
Action FCurve `bezt`/`fpt` arrays are emitted, including authored handles and interpolation fields.
NLA strips retain raw timing/influence/flag values and expose derived mute, time-control, reverse,
and sync-length flags; tracks expose mute/disabled/solo/protected state and identify muted,
protected `[Action Stash]` tracks. NLA timing and influence curves are source data, not an evaluated
stack. Skinning `aiBone::mOffsetMatrix` is `inverse(armatureWorld * bone.arm_mat) * meshWorld`,
using saved object world matrices when present and parent/local transforms otherwise; unresolved
parent cycles or bone-parent transforms without saved world matrices are reported and not guessed.
Non-finite floats are the strings `"nan"`, `"inf"`, `"-inf"` (e.g. layered-Action strip
`frame_end`). Rest geometry comes from `Bone.head/tail/roll/arm_mat`. `OB.pose.chanbase[]` is the
stored pose state and `Scene.r.cfra`/`subframe` records the current timeline position when present;
stored pose matrices are not guaranteed to have been evaluated for that frame. The DNA sidecar
explicitly marks that no evaluated pose is emitted. Direct Action transforms that fit `aiAnimation`
are emitted as typed animations, but constraint/IK evaluation, drivers, and NLA stack blending are
not evaluated. To construct an animation frame, evaluate the source FCurves and NLA/driver/
constraint dependencies in Blender; rest geometry comes from `Bone.head/tail/roll/arm_mat`.
Object and bone channels belonging to the same object's Action share one `aiAnimation`;
its animation-pointer sidecar attaches to that animation when the object and Action identities match.
Sidecars without a typed animation remain available with their original JSON and buffers through
`aiGetNumUnboundAnimationSidecars` and `aiGetUnboundAnimationSidecar` (the latter also returns the
source name). These are not entries in `aiScene::mAnimations`; hosts must use the new getters.
An Action on a camera targets the camera node and does not by itself animate a mesh.
4.4+ layered Actions: `layer_array`, `slot_array`, `strip_keyframe_data_array`, `channelbag_array`.

**0al18 Light RNA `use_shadow`:** when `Lamp`/`Light.mode` SDNA Present, emit
`$light.blend.castShadow` / `$light.blend.useShadow` and `lights[].cast_shadow` /
`lights[].use_shadow`. Value is RNA after Blender versioning, not raw bit0 alone:
`versioning_280` `LA_SHAD_RAY` (1<<13) promotes to `LA_SHADOW`; `versioning_402.39`
overwrites from Light `cycles.cast_shadow` IDProp when that **key** is Present (no
default invent). 0al14 `lights[].cycles.cast_shadow` stays when the group Present.
MIS stays IDProp-only.

**0al19 Typed `aiLight` + Lamp DNA Presence:** every `Object` with Lamp/Light data
emits a typed `aiScene::mLights[]` entry (`mName` matches the object node) with Assimp
fields filled from DNA when Present: `mType` (Hemi -> DIRECTIONAL), `mPosition=(0,0,0)`,
`mDirection`/`mUp` (-Z/+Y for sun/spot/area), `mColor*` = `color*energy` when both
Present, spot cones, area `mSize`, attenuation only when `coeff_*` SDNA Present (no
dist invent). Same DNA also lands on `$light.blend.*` and `lights[]`. Mesh Emission
shaders stay materials, not extra `aiLight`s.

**0al20 Invent decommission:** omit sidecar keys when the DNA/IDProp **key** is absent.
Unread is **not** the number `0` / `false` / `24` / RNA default. Authored `0` is
emitted only when that key is Present. No RNA-default fill (`ribbons`, subdiv `2`,
`rad_scale=0.01`, `use_close_tip=true`). No `energy=1` / `spotblend=0` / `fps=24` /
`metersPerUnit=1` substitutes. Scene FPS / unit scale / frame range only when
`RenderData` / `UnitSettings` SDNA Present. Typed `aiAnimation.mTicksPerSecond` is
set to DNA FPS when Present (including authored `0`); when unread the Assimp ABI
default stays unspecified — Host must not treat ABI `0` as FPS `0`. `use_close_tip`
is `true`/`false` when `shape_flag` or cycles `use_closetip` is Present.

### BLEND Drivers (`BLEND_drivers`, C5)

Blender Drivers live on `AnimData.drivers` (FCurve list) with `FCurve.driver` ->
`ChannelDriver` (`expression`, `type`, `variables` / `DriverVar` / `DriverTarget`).
They are **not** Action/NLA FCurves. Assimp reads the DNA and emits Presence-only
JSON and buffers on an unbound `aiAnimationSidecar` named `BLEND_drivers`:

```json
"BLEND_drivers": {
  "owners": [
    {
      "idCode": "OB",
      "idName": "caruncle",
      "drivers": [
        {
          "rnaPath": "modifiers[\"Mesh Cache\"].eval_frame",
          "arrayIndex": 0,
          "type": 1,
          "typeName": "PYTHON",
          "flag": 25,
          "expression": "var+4",
          "variables": [
            {
              "name": "var",
              "type": 0,
              "typeName": "SINGLE_PROP",
              "targets": [
                {
                  "idCode": "OB",
                  "idName": "shading mask ctrl",
                  "idtype": 16975,
                  "rnaPath": "[\"cacheFrame\"]",
                  "transformChannel": 0,
                  "transformChannelName": "LOC_X"
                }
              ]
            }
          ],
          "keyInputBuffer": "drv0_times",
          "keyOutputBuffer": "drv0_values"
        }
      ]
    }
  ]
}
```

| Key | Meaning |
|-----|---------|
| `owners[].idCode` / `idName` | Driven ID (`OB` + Object name from `Object.adt`) |
| `rnaPath` / `arrayIndex` | Driven RNA path on that ID (FCurve) |
| `type` / `typeName` | DNA `eDriver_Types` (+ label when known) |
| `expression` | ChannelDriver expression when non-empty |
| `variables[]` | DriverVar name/type + `targets[]` (id, rnaPath, bone, transformChannel, ...) |
| `keyInputBuffer` / `keyOutputBuffer` | Optional generator FCurve keys (BezTriple) as float buffers |

Presence: omit empty expression / unresolved id / zero `num_targets` slots.
Assimp does **not** evaluate Python/expressions - Host samples deps + runs the
driver. Model-independent: any Object with `adt->drivers` contributes.

### BLEND C7 Sidecar-Graph + Host-Shader (no Assimp bake)

Policy: Assimp emits the authored Cycles/EEVEE graph for Host Looks to implement;
Assimp does **not** CPU-eval Brick/ColorRamp into typed maps.

- `BLEND_shader.addShader:true` when Material Output peels `ShaderNodeAddShader`.
- Emission sibling under Add: merge `emissionStrength` when resolved; procedural
  Emission Color stays in the network (no invent flat Ke).
- `BLEND_shader_network` (`eval:"host"`, `assimpEval:false`):
  - **Structure (link DAG, Presence):** `roots[]` = Material Output node names when
    present; per node `parents[]` / `children[]` = unique upstream / downstream
    neighbors from `bNodeLink` (omit empty). Socket-level refs remain in `links[]`.
    Not typed `aiNode` children - Sidecar only. Typed Principled / image slots stay
    on `aiMaterial` via the existing flatten path.
  - nodes: idname/name, `category` / `menuPath` from blender.git
    `scripts/startup/bl_ui/node_add_menu_shader.py` (dictionary; `ShaderNodeTexCoord`
    is Input; `ShaderNodeMix` / `ShaderNodeMapRange` follow DNA `data_type`),
    `properties{}` with RNA names after DNA read / load versioning (plus already-emitted
    custom1/custom2 RNA names and converted storage scalars), `procedural`/`kind`
    (incl. `Mapping`, `UVMap`, `TexCoord`, `MixShader`, `Fresnel`, `Principled`/`Glass`/
    `Glossy`/`Diffuse`/`ShaderToRGB`/`EeveeSpecular`/`TexIES`), **unlinked input defaults**
    (`value` / `rgba` / `vector` / `rotation`; SOCK_INT / SOCK_MENU integer; SOCK_BOOLEAN
    JSON bool; SOCK_STRING string; omit when unread, never RNA default `1`), **ColorBand**
    stops for `ShaderNodeValToRGB`.
    `inSockets[]` / `outSockets[]` carry DNA ListBase `index`, `typeName`, and the
    same defaults when DNA resolves. Host builds its own DAG IR from `nodes[]` +
    `links[]` (`from`/`fromSock`/`to`/`toSock`). Assimp does **not** emit Merkle
    hashes, `useCount`, `usedBy`, `shared`, `isFinal`, `is_reachable`, CSE, or
    bake-point marks. `eeveeRoots[]` / `cyclesRoots[]` are graph roots whose DNA
    `target` is `ALL`/`EEVEE` or `ALL`/`CYCLES`; `activeEeveeOutputs[]` /
    `activeCyclesOutputs[]` are those with `isActiveOutput`. `attributeBindings[]`
    lists UVMap / VertexColor / Attribute node names for mesh primvar bind (empty
    UV/color layer = `activeUv` / `activeColor`; no invented layer name).
    Group expand / Reroute stay authored Presence (`kind:"Group"` / `NodeReroute`);
    Host may inline groups and drop reroutes for its IR.
    **Node `custom1`/`custom2`:** when the file SDNA stores the field, emit DNA
    `custom1`/`custom2` plus the RNA name for Shader modules that map those fields
    (Glossy/Glass/Refraction/Principled/Metallic/Sheen `distribution`; Hair/Toon
    `component`; Principled `subsurface_method`; Metallic `fresnel_type`; Scatter
    `phase`; Mapping `vector_type`; Mix `data_type`; VectorMath `operation`;
    Combine/Separate Color `mode`; Brick `offset_frequency`/`squash_frequency`;
    Clamp `clamp_type`; plus Bump/UV/TexCoord/Wireframe/AO/Bevel/Displacement
    booleans and samples).
    Unknown enum integers keep `custom1`/`custom2` and omit the RNA name.
    Glossy RNA `distribution` is DNA `bNode.custom1` (`BECKMANN`/`GGX`/
    `ASHIKHMIN_SHIRLEY`/`MULTI_GGX`). Omit when `custom1` is unread.
    **Repeat zone storage:** `GeometryNodeRepeatInput` / `GeometryNodeRepeatOutput`
    emit file-SDNA `storageDump` (`NodeGeometryRepeatInput.output_node_id`;
    `NodeGeometryRepeatOutput` `items[]` / `items_num` / `active_index` /
    `next_identifier` / `inspection_index` when those members exist in the file).
    Omit the dump when storage or the SDNA struct is unread.
    **ShaderNodeScript:** `script.bytecode` / `bytecode_hash` when Present; `script.source`
    = DNA Text UTF-8 when resolved (also under `script.text.source`; omit if unread).
  - **UVMap (2026-11-29):** `ShaderNodeUVMap` → `kind:"UVMap"` + `uv_map` from DNA
    `NodeShaderUVMap.uv_map` when non-empty (empty = active/render UV - omit key).
    Vector out stays in `links[]` (e.g. UVMap.UV → Mapping.Vector / TexImage.Vector).
    Also still drives typed `$tex.uvwsrc` when a TexImage walks to that UVMap.
  - **Fresnel (2026-11-29d):** `ShaderNodeFresnel` → `kind:"Fresnel"`; IOR/Normal in
    `inputs[]`; Fac → MixShader via `links[]` (Enterprise Decals pattern). No invent IOR.
  - **MixRGB / Mix Color `blend_type` (2026-11-28b/c):** MixRGB / `ShaderNodeMixRGB`:
    `blend_typeCode` + `blend_type` from DNA `custom1` (`MA_RAMP_*`) + `useAlpha` /
    `clamp` from `custom2` bits. Modern `ShaderNodeMix` color: same keys from DNA
    `NodeShaderMix` storage (`blend_type`, `clamp_factor`→`clampFactor`,
    `clamp_result`→`clamp`) when storage resolves; omit when unread. Never invent.
    **Per-node Host gate:** modern Mix Color also emits `hostEval:"optional"` —
    Host Fac bakery may ignore until wired. Bag-level `eval:"host"` /
    `assimpEval:false` / `$mat.blend.shaderNetworkEval=host` do **not** mean
    “skip this node”; they mean Assimp does not CPU-eval the graph.
  - **Math / MapRange (2026-11-28d):** `ShaderNodeMath` → `kind:"Math"`,
    `operationCode`/`operation` from `custom1`, `clamp` from `custom2`;
    `ShaderNodeMapRange` → `kind:"MapRange"`, `interpolation(+Code)`, `clamp`,
    optional `dataTypeCode` from `NodeMapRange` storage. Both `hostEval:"optional"`.
  - **Material Output target + sockets (2026-11-29):** `ShaderNodeOutputMaterial`
    → `kind:"OutputMaterial"`. When DNA resolves: `targetCode` + `target`
    (`ALL`/`EEVEE`/`CYCLES` from `bNode.custom1` / `SHD_OUTPUT_*`); `flag` +
    `isActiveOutput` from `bNode.flag` / `NODE_DO_OUTPUT`. Omit those keys when
    the DNA field is unread (no invent `ALL` / `isActiveOutput:true`).
    Surface / Volume / Displacement / Thickness stay in `inputs[]` + `links[]`
    `toSock` (generic socket walk; unlinked defaults only if socket DNA read).
    World Output in a bag: `kind:"OutputWorld"` + same target/flag keys.
    Image → Output Thickness: typed `$tex.blend.usage=thickness`; Displacement
    already `displacement`. Mix Shader Fac/A/B unchanged (`shaderMixFac`).
  - **Other shader Outputs (2026-11-29b):** `ShaderNodeOutputLight` /
    `OutputWorld` / `OutputLineStyle` / `OutputAOV` get `kind` in the bag.
    Light/World: same `target`/`flag` as Material. LineStyle: `blend_type` from
    `custom1` (`MA_RAMP_*`) + `useAlpha`/`clamp` from `custom2` (not engine
    target). AOV: `aovName` from DNA `NodeShaderOutputAOV.name` when resolved;
    no `target`. Material bag `roots[]` stay Material Output; AOV names in
    `aovRoots[]`. Light bag on scene `lights[].BLEND_shader_network`; World bag
    as scene `worldShaderNetwork`; Freestyle as scene `lineStyles[]`. Typed
    usages: `lightSurface`, `aovColor`/`aovValue`, `lineStyleColor`/`Fac`/`Alpha`.
  - **ColorBand aliases (2026-11-28c):** beside numeric `ipotype`, emit
    `ipotypeName` / `ipotypeHue`+`ipotypeHueName` / `colorMode`+`colorModeName`
    when enum known (`LINEAR`/`EASE`/…, `RGB`/`HSV`/`HSL`, `NEAR`/…).
  - **ShaderNodeGroup expand (2026-11-28b):** DNA-resolved group trees are inlined
    into the same bag under `GroupInstanceName/InnerNode` names, with bridge
    `links[]` across Group Input/Output so HostEval can walk Fac-prep chains
    (e.g. MixRGB→Invert→Bright/Contrast→Mix Shader) without inventing group
    internals. Group stub keeps `kind:"Group"`, `expanded:true` when inlined,
    optional `groupTree` from DNA `bNodeTree.id.name`. Unresolved group id → stub
    only (no invent). Nested groups recurse (depth cap).
  - **ShaderNodeMapping** Location/Rotation/Scale: Presence `vector` from SOCK_VECTOR
    socket defaults when unlinked; pre-2.81 files from DNA `TexMapping` storage
    (`source:"TexMapping"`) — Image and procedural paths.
    **Policy:** BLEND does **not** flatten Mapping into typed `$tex.uvtrafo`
    (`aiUVTransform`). DNA is 3D Loc/Rot/Scale + `vector_type` (Point/Texture/…);
    that is not a clean 2D UV trafo per map slot. Keep Mapping in this network bag;
    Host applies for Image and procedural (Brick, etc.).
  - Musgrave/Noise Presence: `musgraveType` (DNA `SHD_MUSGRAVE_*` /
    `NodeTexNoise.type`) + optional `musgraveTypeName` when known; omit if unread
    **0al74:** `NodeTexNoise` storage `dimensions` / `type` / `typeName` /
    `normalize` are emitted as after Blender load versioning of that file
    (`!ATLEAST(281,7)` shader `dimensions=3`; `!ATLEAST(400,16)` `normalize=1`;
    `!ATLEAST(401,4)` `type=FBM`). Files already past a gate keep authored
    storage. Members missing from this file's SDNA are still written by those
    load gates, so the versioned value is Presence of the loaded node. Unread
    and unversioned members stay omitted. Probe: `tiger.blend` 2.80.
  - links: from/to node + sockets (incl. group-bridge links when expanded)
  - `hostProcedural`: `TexBrick` / `ColorRamp` / `TexNoise` / `TexMusgrave` when
    DNA present (same walk as MATKEY below; includes kinds inside expanded groups)
- **CurveMapping nodes (RGB Curves / Vector Curves / Float Curve):** each such node in
  `BLEND_shader_network.nodes[]` carries `curveMapping` = the complete DNA `CurveMapping`
  (SDNA-reflective, only fields present in the file): `flag` (`1` DO_CLIP, `2` PREMULLED,
  `16` EXTEND_EXTRAPOLATE, `32` USE_WRAPPING), `cur`, `preset`, `curr`/`clipr` rects,
  `black`/`white`/`bwmul`/`sample`, `tone`, and `cm[4]` (R,G,B,Combined; X,Y,Z for vectors; Float
  curve uses `cm[0]`). Each `CurveMap`: `totpoint`, `flag` (legacy per-curve flags), `range`,
  `mintable`/`maxtable`, `ext_in`/`ext_out`, `premul_ext_*`, `default_handle_type`, `extend_mode`
  when in the SDNA, and `curve[]` = control points `{x, y, flag, shorty}` (point `flag`:
  `1` select, `2` vector handle, `4` auto-anim handle). LUT `table`/`premultable` are runtime and
  normally not in the file (emitted only when stored). When the node's storage cannot be
  dumped, `curveMappingStatus` is `"storageNull"` or `"unresolved"` instead (never silent).
  Interpolation is Blender's curve-map spline (auto handles; `flag & 2` = vector/linear handle)
  evaluated over `[curr.xmin, curr.xmax]`; extrapolation uses `ext_in`/`ext_out` when
  `CurveMapping.flag & 16` (older files: `CurveMap.flag & 1`), else clamps.
- **Typed Presence gate (MATKEY mirrors, no invent):** when the network bag is
  attached for a material:
  - `$mat.blend.shaderNetworkEval` = `"host"` (Assimp does not CPU-eval)
  - `$mat.blend.hostProcedural` = comma list of the same tokens as bag
    `hostProcedural[]` when non-empty; omit key when empty
  Host may open the network JSON only when these Presence keys say so.
- **DNA `Material.blend_method` / `alpha_threshold` (2026-12-01):** when SDNA
  resolves `blend_method`, emit typed keys Host already reads for other formats
  (no invent from “tex has alpha”; omit when field absent):
  | DNA | Typed |
  |-----|--------|
  | `SOLID` | `AI_MATKEY_GLTF_ALPHAMODE`=`OPAQUE` + `$mat.blend.blendMethod`=`OPAQUE` |
  | `CLIP` | `MASK` + `$mat.blend.blendMethod`=`CLIP`; `AI_MATKEY_GLTF_ALPHACUTOFF` when `alpha_threshold` present |
  | `HASHED` / `BLEND` | `BLEND` + `$mat.blend.blendMethod`=`HASHED`\|`BLEND` |
  Optional material sidecar `BLEND_alpha.{blendMethod,alphaThreshold}` mirrors the
  same Presence. `AI_MATKEY_OPACITY` still only from authored Principled Alpha
  (or other DNA opacity when already Present) — never invent `1.0`.
- **Material settings outside the node tree (EEVEE / Cycles / any engine):**
  `BLEND_material_settings` emits DNA `Material` fields when SDNA Present:
  `blend_method`, `alpha_threshold`, `surface_render_method` (`DITHERED`/`BLENDED`),
  `shadow_method` (DNA `blend_shadow`), `displacement_method` (`BUMP`/`DISPLACEMENT`/`BOTH`),
  `thickness_mode`, `volume_intersection_method`, `refraction_depth`, and `blend_flag`
  bits (`use_backface_culling`, `use_screen_refraction`, `hide_backface`, …).
  Omit a key when the SDNA field is unread. Cycles material IDProps stay under
  `cycles{}` (`volume_sampling`, `volume_interpolation`, `emission_sampling`,
  `displacement_method` on older files, …) with `*Name` aliases when the authored
  enum resolves. Do not invent RNA defaults such as `MULTIPLE_IMPORTANCE`.
  Object DNA `shadow_terminator_*` (Blender 4.5+; previously `Object.cycles`) is
  `$node.blend.shadowTerminator` when Present. Engine IDProp groups also dump
  `arnold` / `renderman` / `luxcore` / `octane` / `appleseed` / `rpr` / `hydra`
  when those groups exist. Assimp does **not** translate the tree to UsdPreviewSurface
  or MaterialX; Host binds mesh CustomData / `attributeBindings[]`. USD `purpose`
  is not a `.blend` DNA field and is omitted.
- Host Look may generate diffuse/emissive maps from that bag (Cityscapes facade /
  window lights). **Look-specific Bake/render** in the renderer remains an
  optional alternate path (not Assimp Authoring-Bake).
- Scene `skipped[]` still lists `BLEND_shader_network_full_nodegraph`: Assimp does
  **not** CPU-eval the graph; structure+params Presence is not full eval.

## USD / BLEND scene bag (C0 / S0-S8)

Scene timing/units/cameras/volumes/composition JSON lives on **`aiSceneSidecar`**
(heap UTF-8 via `aiGetSceneSidecar` / `aiSceneHasSceneSidecar`). Do **not** store
the bag as `aiString` under `SceneSidecarJson` (`AI_MAXLEN` truncates).

| Key / API | Type | Meaning |
|---|---|---|
| `aiGetSceneSidecar` / `AI_METADATA_SCENE_SIDECAR` (`HasSceneSidecar`) | heap JSON / bool | Full scene bag (unlimited) |
| `AI_METADATA_SCENE_SIDECAR_JSON` (`SceneSidecarJson`) | legacy name only | Deprecated as value channel; Host must use `aiGetSceneSidecar` |
| `AI_METADATA_SOURCE_FORMAT` | `aiString` | `usd` / `usda` / `usdc` / `usdz` / `blend` |

JSON shape (schemaVersion 1):

```json
{
  "schemaVersion": 1,
  "source": {
    "format": "usda",
    "upAxis": "Y|Z|X",
    "metersPerUnit": 1.0,
    "timeCodesPerSecond": 24.0,
    "framesPerSecond": 24.0,
    "startTimeCode": 1.0,
    "endTimeCode": 100.0
  }
}
```

Source: TinyUSDZ `Stage::metas()` (preferred) / `RenderScene::meta`.
Non-finite `endTimeCode` is omitted. Host uses this for Session frame loop;
Assimp does not evaluate USD composition beyond the loaded stage snapshot.

Fixture: `test/models/USD/SidecarSceneTiming/SidecarSceneTiming.usda`.
Test: `utUSDImport.sceneTimingSidecarS0Test` (requires `ASSIMP_BUILD_USD_IMPORTER`).

### USD S1-S8 category bags (`feature/usd-sidecar`)

| Slice | Channel | Contents |
|---|---|---|
| S1 | `aiMeshSidecar.mExtensionsJson` | `primPath`, `primvars` (texcoord slots, normals, displayColor/Opacity), blendShapes, skel |
| S2 | `aiAnimationSidecar` | `USD_skel_channels[]`, `blendshapeWeights[]` when TinyUSDZ emits clips |
| S3 | `aiMaterialSidecar` | `UsdPreviewSurface` remainder (diffuse/metallic/roughness/ior/clearcoat/…) |
| S4 | `aiSceneSidecar` | `cameras[]`, `lights[]` (RenderScene + stage walk) |
| S5 | `aiPhysicsSidecar` | `USD_physics_rigid.nodes[]` + optional `mass` from `physics:mass` |
| S6 | (same physics bag) | Soft/cloth USD schemas recorded when present; else listed under `skipped` |
| S7 | `aiSceneSidecar` + Physics bag | `volumes[]` = Principled fog mats **and** OB_VOLUME object bags (`kind=Volume`, `$node.blend.volume` twin: `filepathDna` + host-relative `filepath`, `materials[]`; no VDB voxels) … `pointInstancers[]` stub. **BLEND C13** Physics `BLEND_point_instancers.nodes[]`: DNA bind and non-hair particle states when present; hair instance transforms remain unresolved. Optional `pointCache{}` with MDD-like `cachePath` when DNA path non-empty (Host loads `.bphys`; no Assimp invent / no mesh_face_eval). Typed empty `Modifier:*` / `ParticleSystem:*` children under the owning object (DNA list order; after nested object kids). Scene bag heap. |
| S8 | `aiSceneSidecar` | `composition.defaultPrim/doc`, `skipped[]` (curves, MaterialX, Hydra, payload/reference, USDA sanitize notes) |

**BLEND Camera DOF (0al73):** `cameras[].BLEND_camera_dof.enabled` follows DNA `CameraDOFSettings.flag & CAM_DOF_ENABLED` (bit 0). `dna.use_dof` is emitted when `flag` resolves. A bound `focusObject` does not force `enabled:true`. Legacy pre-2.8 `Camera.dof_ob` still emits `enabled:true` with `source:Camera.dof_ob`. Probe: `Water Caustics.blend` Camera `enabled:false`, `dna.flag:0`, `dna.use_dof:false`, `focusObject:"Room"`.

**BLEND Host read:** Scene-Cam = `BLEND_scene.camera`/`cameraIndex` + `cameras[].sceneCamera`. C13 = `BLEND_point_instancers`. For non-hair `arraysSource=dna_particles`, `positions[]` and `orients[]` are stored particle state in Blender world space (`positionsSpace` and `orientsSpace` are `world`); `scales[]` is raw `ParticleData.size` (`scalesMeaning=particle_size`), not a complete instance transform. The state is stored data, not necessarily evaluated for the current frame. The Host must convert world state before parenting and handle the prototype transform. Hair object/collection instances need evaluated hair-path transforms; their arrays are unresolved even when `ParticleData` exists. Raw state and hair keys remain in the DNA and particle sidecars. For those systems `hostEval.recipe=hair_path_v1` requests Host hair-path evaluation; if unsupported, it must not be silently treated as a different recipe. Otherwise `hostEval.recipe=face_area_seed_v1` describes a Host proxy, not Blender's exact evaluated result. Optional `pointCache.cachePath` is like MDD. Full guide: RenderAssimp `docs/ASSIMP_REQUEST_sidecars_blend_usd.md` + skill `assimp-c13-host-array-eval`.

**BLEND JSON emit (0al21 / 0al45):** Scene / material / mesh / volume / physics / C13 / C14 / KHR / anim-pointer / driver bags are RapidJSON `Document`s (CopyFrom / MergeObject). Serialize to UTF-8 only at sidecar attach. Do **not** splice nested bags with string `substr` / hand commas. Modifier stack also has `$mod.blend.stackJson` (RapidJSON array of `{slot,name,typeLabel,class,bag}`). Semicolon `$mod.blend.stack` and comma `$mod.blend.meshes` remain as ABI aliases; `$mod.blend.meshesJson` is the int array. Console logs and DNA binary `Parse()` stay non-JSON (**SC11** remainder).

**BLEND modifier stack on typed `aiNode`:** Empty children `Modifier:<DNA name>` then `ParticleSystem:<DNA name>` under the owning object (omit if name unread). Optional marker meta `$node.blend.modifierType` / `$node.blend.modifierIndex` / `$node.blend.particleSystem` (+ settings/totpart/ren_as when DNA resolves). Owner Presence keys `$mod.blend.count`, `$mod.blend.stack` (`slot:name:typeLabel:class[:bag]` semicolon-separated; `class` = `applied`|`deferred`|`unreadable`), `$mod.blend.stackJson`, optional `$mod.blend.meshes` / `$mod.blend.meshesJson`. Mirror/Subsurf/Bevel are `deferred` (Host evaluates DNA payload). Deferred detail stays in Physics bags with matching `stackSlot` + `emitClass`. **Unreadable** = DNA lists the modifier but Assimp cannot emit a real payload without inventing (e.g. Lattice/Boolean/unevaluated GN fracture) → scene `skipped[]` token `BLEND_modifier_unreadable:Obj/Mod:Type` (or specific `BLEND_physics_blast_geometry_nodes_unevaluated:…`); no fake meshes/maps. Other `NodesModifierData` hulls are `deferred` (bag `nodes` / `cloth` / `particles` / …) with stored IDProperty payload.

**BLEND linked Group/Collection instances (2026-12-02):** `ExpandDupliInstance` still emits **per-instance** trees (EMPTY TRS + member meshes). Linked `aiMaterial` slots are shared by DNA `Material*` identity within the linked `FileDatabase` (not by display name; local override copies stay distinct). Instance EMPTY Presence: `$node.blend.instanceCollection` or `$node.blend.groupName`, optional `$node.blend.library` (DNA path), plus empty typed marker child `Collection:<name>` / `Group:<name>`. Do **not** collapse instance meshes/modifiers when sharing materials.

**BLEND FileGlobal.curscene (2026-12-03):** `ExtractScene` prefers DNA `FileGlobal.curscene` (GLOB) for the active Scene; falls back to lowest `FileBlockHead::start` when GLOB/curscene missing. Emits `BLEND_scene.*` from that scene only.

**BLEND object/mesh material slots (2026-12-03):** Effective shading material = `Object.matbits`/`colbits` → OBJECT vs DATA (`Object.mat[]` vs `Mesh.mat[]`), then face `mat_nr`. Log `matSlots object=… mesh=…` + per-slot lines; mesh sidecar `BLEND_mesh_materials` with `objectName` / `meshDataName` / `matSlotLink` / `slot` / `mat` / `faceCount` when DNA resolves. No invent when link unread.

**BLEND armature binding (2026-12-04):** Mesh sidecar `BLEND_skinningBinding` records `sourceObject`, `meshData`, `armatureModifierCount`, `bindingStatus` and a `modifiers` array before geometric modifiers. Each entry has the zero-based `modifierIndex` in `Object.modifiers`, `modifierName` and `dataResolved`; `armatureObject` and `vertexGroupMask` are present only when their DNA resolves. `deformflag` is present when DNA `ArmatureModifierData.deformflag` resolves. Mesh sidecar also carries authored `vertex_group_names[]` and `deformVerts[]` (`def_nr`/`weight` per DNA vert from `CD_MDEFORMVERT` / legacy `*dvert`) when those paths resolve. Index `deformVerts` with `BLEND_srcVert` when emit verts differ from DNA `totvert`. Typed `aiMesh.mBones` are emitted only when the Armature modifier is Assimp linear blend skinning: `deformflag` has `ARM_DEF_VGROUP`, no `ARM_DEF_ENVELOPE`, no `ARM_DEF_QUATERNION`, and the armature pose has no constraint DNA. Otherwise `bindingStatus=blender_deform_host` and Host reads sidecar weights, `deformflag` and pose constraint DNA. Parenting or matching vertex-group names alone do not imply skinning. Multiple modifiers and unresolved data are reported rather than evaluated. `bound` describes source-weight emission, not Blender modifier evaluation. `weightTransfers` records modifier index, name, type and `preserved`, `unresolved`, `not_evaluated` or `not_applicable`; `finalWeightsStatus` distinguishes source weights, preserved weights, unresolved input/transfer and modifiers not evaluated. Preservation describes Assimp's output weights, not Blender frame parity. **UV1:** a present corner UV layer is emitted on typed `aiMesh` including all-zero coords and Blender 5.x AttributeStorage `storage_type=SINGLE`.

The scene DNA object modifier list retains source order and attempts each modifier's file-SDNA fields, subject to the generic dump limits and exclusions above. Readable Armature modifiers are deferred to the binding sidecar, not evaluated. F-Curve modifier DNA resolves known `data` types from the source SDNA and reports `dataStatus` (`resolved`, `null`, or `unresolved`) plus the decoded `disabled` and `muted` flags; absence of a type or field is not filled with defaults.

Host-probe hardening (2026-11-19):

- **UsdGeomGprim tessellation:** `Cube` / `Sphere` / `Cylinder` / `Cone` / `Capsule` -> `aiMesh` when TinyUSDZ leaves them as Xform-only (`USDGprimMesh`).
- **Empty-mesh stages:** Volume-only / payload-only sets `AI_SCENE_FLAGS_INCOMPLETE` so ValidateDS does not hard-fail; sidecars still emit.
- **TinyUSDZ patch (not Assimp ASCII strip):** accept UsdPhysics `kilogramsPerUnit`; ignore other unknown stage/prim metas (e.g. `Usd_DCE_Params`); recognize distinct `Physics*API` vs Apple `Preliminary_Physics*API` tokens (`contrib/tinyusdz/patches/`).
- **Composition honesty:** `payload` / `references` -> `skipped[]` entry `composition:payload_or_reference:<path>` (no nullptr child path).

Fixtures: `test/models/USD/SidecarCategories/SidecarCategories.usda`,
`SidecarGprimPhysics/SidecarGprimPhysics.usda`,
`SidecarPayloadHonesty/SidecarPayloadHonesty.usda`.
Tests: `utUSDImport.categorySidecarsS1toS8Test`, `gprimPhysicsTessellationTest`,
`payloadCompositionHonestyTest`.
Spec map: RenderAssimp `docs/ASSIMP_REQUEST_sidecars_blend_usd.md`.

**BLEND rig playback data (0al34, 2026-12-07):**
- `BLEND_skinningBinding.bindMatrices` (A3): bone offset = `inverse(armatureWorld * bone.arm_mat) * meshWorld`, computed in double. Matrices are emitted exactly as computed (no snapping); the report holds `affineExact`/`nonAffine`, `maxBottomRowResidual` and `nonAffineBones[]`.
- `BLEND_skinningBinding.armatureInput` (A1 / 0al49 / 0al36): the Armature modifier input in `mesh_local` space. Assimp does **not** expand Mirror/Subsurf, so the live `aiMesh` is the DNA mesh. `kind: emitted_mesh` + `status: complete` + `emittedMeshIsDnaBase:true` + `topologySource: aiMesh` + `baseVertexCount` / `baseFaceCount` from that mesh (never `unavailable` only because post-Armature Subsurf is deferred). Host Subsurf reads polygon topology from `aiMesh` faces plus `faceSmooth` / `cornerEdge` / creases. `kind: pre_subdivision_base` is the older expanded-mesh path (buffers `basePositions`, CSR weights, `inverseBind`) and is not used when Assimp leaves the DNA mesh intact. Probe: `cat.blend` Cube.001 5662 verts / 1416 faces.
- Authored topology helpers stay 1:1 with that `aiMesh` (0al36 / 0al2): `srcVert`, `faceSmooth`, `cornerEdge`, `sharpEdge`, `loopEdgeCrease` / `loopVertexCrease` (float per corner) when the file authors them. Polygon smooth/creases from DNA (`MPoly.flag`/`MEdge.crease`/`CD_CREASE`, CustomData and AttributeStorage `sharp_face`/`crease_edge`/`crease_vert`/`.corner_edge`). A buffer is omitted when unread. Probe: `cat.blend` Cube.001 `loopEdgeCrease` 5662 (DNA `MEdge.crease` authored, values 0).
- `BLEND_skinningBinding.preArmature` / `postArmature` (A2 / 0al49): `modifiers[]` before/after Armature. Status `deferred_host` (never `unsupported` solely because Assimp skips eval). Host order: preArmature (e.g. Mirror) then skin then postArmature (Subsurf). `preArmature.mirror` carries authored `axis`/`flag`/`tolerance`/`mirrorOb`/`uvOffset`/`bisectThreshold` when file SDNA has them, `evaluatedByAssimp:false`. `postArmature.subdivision` carries `subdivType`/`levels`/`renderLevels`/crease/`uvSmooth`/`quality`/`boundarySmooth` when Present, `evaluatedByAssimp:false`. `finalWeightsStatus=source_weights` is the Armature-input set; deferred mods do not clobber it. `$mod.blend.stackJson` bag for Mirror/Subsurf is `skinning_binding`. Assimp emits no stencils or baked poses (A4).
- `BLEND_actionIdentity` in each typed animation sidecar (A5): `action`, `ownerObject`, `isActiveAction`, `occurrences[]` (source, track/strip names and raw flags, frame range, influence, blend/extend mode, repeat, scale).
- Out of scope: Assimp does not bake or solve (A4 baked poses, IK). Not emitted: decoded cache payloads and Presence beyond the generic DNA dump for 0al35 (baked PointCache frames, Mantaflow cache decoding, Blast shards, USD joints/VDB).

**BLEND cache references (`settings.pointCache`):** `BLEND_physics_softbody`, `BLEND_physics_cloth` and `BLEND_physics_particles` nodes carry the authored DNA `PointCache` header, no decoding: `flag` plus `baked`/`outdated`/`simulationValid`/`baking`/`diskCache`/`framesSkipped`/`external`/`readInfo`/`ignoreLibpath` (PTCACHE_* bits), `simframe`, `lastExact`, `lastValid`, `startframe`, `endframe`, `step`, `totpoint`, `index`, `compression`, `name`, `path` + `pathBlendRelative` (only when the DNA string is non-empty), `cachedFramesLen`, `cachedFrames[]` (DNA `cached_frames` bytes as ints when the pointer resolves), `prevName` (when non-empty) and `info`. DNA `PointCache` has **no checksum field**; Host validity uses `cachedFramesLen` / `cachedFrames` / `outdated` / `lastExact`. `diskCache` false with `cachedFramesLen > 0` means the frames are stored in the .blend; the full `mem_cache` is in `BLEND_scene.dna`. Fluid domains emit `cache.directory`, `directoryBlendRelative`, `data_format`, `frame_start`, `frame_end`, `type`. Smoke and Fluid domain nodes carry `settings.pointCaches[]` (same keys; one entry per `ptcaches` element, from the domain DNA). Rigid Body: the cache belongs to `Scene.rigidbody_world`, so `BLEND_physics_rigidbody.world` holds `source`, `scene`, `group` and `pointCache` (plus `status`/`unread[]`); body nodes have no cache field in DNA. Mesh Cache / Sequence Cache paths stay in `BLEND_mesh_cache`.

**In-blend PointCache frames (`memCache`):** caches stored inside the .blend (flag `DISK_CACHE` not set) are emitted as authored: `pointCache.memCache.frames[] = {frame, totpoint, dataTypes, flag, buffers{index|location|velocity|rotation|avelocity_xconst|size|times|boids -> buffer index}, extra[]{type, totdata, buffer}}` plus `timing {fps, fpsBase, frameStart, frameEnd}` from the scene. The raw arrays live in `aiPhysicsSidecar::mBuffers` (`mNumBuffers`; Float for vectors, UnsignedInt for `index`, raw `BoidData`/`ParticleSpring` bytes as UnsignedByte with `mNumComponents` 1), converted to host endianness, de-duplicated by source address; the buffer names are `pointcache/<index>/<array>`. Applies to soft body, cloth, particles, smoke/fluid domains and the Rigid Body world. Nothing is evaluated or resampled; external `.bphys`/`.uni`/`.vdb` files are only referenced.

**Physics node `status` / `unread[]`:** every node in the physics bags carries `status` (`complete`, `partial`, `unresolved`) and, when something exists but is not read (in-blend frame arrays are read, see `memCache`), `unread[]` of `{field, reason}`. Reasons: `external_bphys_files_not_read`, `in_blend_cache_payload_not_decoded`, `external_cache_files_not_read`, `external_cache_file_not_read`, `node_not_in_emitted_hierarchy` (status `unresolved`; sculpt brush nodes are exempt). Authored values are never defaulted.

### BLEND compressed containers + DNA (Host probe 2026-11-19)

- Gzip (`.blend` with `1f 8b`) and **Zstandard** (`28 b5 2f fd`, Blender 3+ default,
  often multi-frame) are decompressed in `ParseMagicToken` before DNA parse
  (`ASSIMP_BLEND_SUPPORT_ZSTD`).
- Fixture: `test/models/BLEND/BlenderDefault_250_zstd.blend`
  (`utBlenderImporter.importBlenderDefault250ZstdCompressed`).
- Empty `mesh->mat[]` slots are skipped in UV/texture mapping and `BuildMaterials`
  (avoids SEGV on large fluid demos such as `lava_fluid-viscosity-demo.blend`).
- DNA `TYPE`/`TLEN`/`STRC` padding follows Blender `pad_up_4` relative to the
  **SDNA blob base** (not absolute file offset). DNA1 bodies can start at
  `file_off % 4 != 0` while markers stay aligned inside the DNA payload.

### BLEND file format version 0 vs 1 (Blender 5.0+ LargeBHead8)

Blender low-level container (see `BLO_core_blend_header.hh` / `BLO_core_bhead.hh`):

| Format | Header | Block header | Notes |
|---|---|---|---|
| **v0** | 12 bytes `BLENDER` + `[-_]` + `[vV]` + 3-digit ver | `BHead4` (4-byte ptr) or `SmallBHead8` (8-byte ptr) | Blender <=4.x write path |
| **v1** | 17 bytes `BLENDER` + `17` + `-` + `01` + `v` + 4-digit ver | always **`LargeBHead8`** (`code`, `SDNAnr`, `old`, `len` i64, `nr` i64) | Blender 5.0+; blocks can exceed 2GiB |

Assimp decodes v0/v1 before DNA walk. Unknown format version (`>01`) or bad header ->
`DeadlyImportError` with header dump (no silent mis-parse).

`SceneSidecarJson.source` / `BLEND_file` include:

| Key | Meaning |
|---|---|
| `formatVersion` | `0` or `1` |
| `blenderFileVersion` | integer from header (`282`, `500`, …) |

Fixture: `BlenderFormatV1_Header.blend` (ZSTD + `BLENDER17-01v0500`).
Test: `importBlenderFormatV1Header`.

Blender 5+ meshes often leave classic `*mvert` / `*mloop` / `*mpoly` null and
store geometry in `AttributeStorage` (see blender.git
`DNA_attribute_types.h` / `BKE_attribute_enums.hh`: `position` Float3 on Point,
`.corner_vert` Int32 on Corner) plus `face_offset_indices` (DNA rename of
`poly_offset_indices`). Assimp hydrates those into the classic arrays in
`BlenderMeshAttributes.cpp` before `ConvertMesh` (shared generated block
addresses are disambiguated by size and locality).

## BLEND typed vs sidecar map

See `doc/BLEND_DNA_EMIT_MAP.md` for DNA field ownership (typed `ai*` / node metadata vs sidecar bags) and ParticleSettings key table.
