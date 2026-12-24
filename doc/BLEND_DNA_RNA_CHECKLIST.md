# BLEND DNA / SDNA / RNA checklist

**Source (DNA):** blender.git `source/blender/makesdna/DNA_*` (this machine).
**SDNA:** the on-disk struct dictionary inside each `.blend` (names may be pre-rename; Arris maps `Lamp`↔`Light`).
**RNA:** `bpy.types.*` / versioning - same datablocks with renamed members and IDProp groups (`cycles`, `cycles_curves`, …).
**Arris:** `feature/blend-sidecar` Convert hull + emit. Unread key = omit (not `0`).
**Host columns:** fill later per Look / pipeline. Empty cell = not recorded.
**Rev:** 2026-12-07 — 0al34/0al35 delivery notes (§2 PointCache, §10); 2026-12-05 — omit semantics + Host consume + documented invent exceptions (this Host copy).

Same file twin: Assimp `doc/BLEND_DNA_RNA_CHECKLIST.md` (sync in an Arris session; Host agents do not edit Assimp trees).

Generated from blender DNA headers + Arris `Structure::Convert<*>` / `ReadField`/`Get("…")`.
Not a dump of every `bpy.types` RNA property (thousands). Field-level tables cover render-critical DNA;
full struct catalog is by DNA header. Editor DNA (`wm*`, `Screen`, `Space*`, `Theme*`) is **N/A**.
Depsgraph (RNA + intern + Dupli/pathcache) and RNA/DNA defaults are in §8–§9.
Omit / Host consume policy: **§0** (and §9.5 exceptions).

## 0. Omit semantics (0al20) — what missing emit means

When Arris **does not emit** a sidecar/typed key, that is **not** permission to apply Blender RNA/DNA defaults on Host.

Omit means **exactly one** of:

| Case | Meaning | Who acts |
|------|---------|----------|
| **A — not in this `.blend`** | SDNA member / IDProp key / pointer truly absent for this file version (or authored empty). There is no authored value to deliver. | Correct omit. Host leaves `have*`/`has*` false. |
| **B — DNA/IDProp unread by Arris** | Value exists in blender DNA/IDProp (or after versioning) but Convert/emit path is missing or incomplete. | Arris gap → `docs/ASSIMP_REQUEST_*.md` + bpy/DNA probe. Host still must **not** invent. |

**Never means:** "Blender would use RNA default X, so Host/Cycles/shade may invent X as Presence."

**Authored zero:** emit `0` / `false` only when the SDNA/IDProp **key** was Present. Unread ≠ `0`.

**Diagnose order:** native bpy / DNA / IDProp → Sidecar key?  
- DNA/key absent → case A.  
- DNA/key Present, bag omit → case B (request doc).  
- Bag Present → Host wire (`have*` / skip / Look pack).

**Host consume (default):** gate on Presence (`have*` / `has*` / omit). Do not fill RNA defaults (`rad_scale=0.01`, `ribbons`, subdiv `2`, IOR `1.5`, FPS `24`, …). Engine socket defaults when unread are runtime behavior, not authored Presence.

**Exception — explicit user order only:** invent / Host overwrite / RNA-ish fallback is allowed **only** when the user orders it **in that turn**. Then it **must** be recorded in **§9.5** (what, why, where in Host, date). Undocumented invents stay forbidden (`no-invent-hardcode-fallbacks`).

## Legend

| Arris | Meaning |
|-------|---------|
| `typed` | Assimp `aiScene` field / node / mesh / light / camera / material |
| `sidecar` | Presence JSON / `$meta` / physics / shader network |
| `typed+sidecar` | both |
| `marker` | empty `Modifier:*` / `ParticleSystem:*` child |
| `read` | DNA field decoded into Convert hull |
| `partial` | some fields / inventory only |
| `unread` | Arris has no Convert for this member, **or** Convert exists but key was not Present → no emit (see §0 case A/B) |
| `N/A` | editor/UI; not a render import |
| `—` | DNA member not in Arris Convert |
| `omit` | Key not emitted. See §0: either absent in this `.blend` (A) or Arris DNA path not wired (B). **Not** "emit RNA default". |
| `unread (eval)` | Depsgraph/Dupli/pathcache runtime product (Assimp does not run Depsgraph) |

Unread ≠ `0`. Authored `0`/`false` only when the SDNA/IDProp **key** is Present (0al20).

### Host Look columns

| Col | Look / pipeline (`Look::BackendId`) |
|-----|--------------------------------------|
| U | Unified (0) |
| SC | SpecConform (1) |
| BN | BabylonNative (2) |
| Fil | Filament (3) |
| Slim | Slim (4) |
| WB | Blender Workbench |
| EEVEE | Blender EEVEE |
| Cyc | Blender Cycles |
| UCyc | UnifiedCycles (6) |

Suggested cell values: `—` unused, `skip` Look does not consume, `Presence` reads sidecar, `typed` reads ai*, `partial`, `done`, `open`.

---

## 1. ID datablocks (`.blend` DNA codes)

| Code | DNA | RNA | Arris | Notes | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------|-----|-----|-------|-------|---|---|---|---|---|---|---|---|---|
| `SC` | `Scene` | `bpy.types.Scene` | typed+sidecar | scene bag, view_settings, eevee/hydra, cycles IDProp |  |  |  |  |  |  |  |  |  |
| `LI` | `Library` | `bpy.types.Library` | typed+sidecar | linked blends; filepath |  |  |  |  |  |  |  |  |  |
| `OB` | `Object` | `bpy.types.Object` | typed+sidecar | hierarchy, hide, visibility, lights, markers |  |  |  |  |  |  |  |  |  |
| `ME` | `Mesh` | `bpy.types.Mesh` | typed+sidecar | verts/loops/uv; CustomData; srcVert |  |  |  |  |  |  |  |  |  |
| `CU` | `Curve` | `bpy.types.Curve` | unread | legacy curve ID; no Convert |  |  |  |  |  |  |  |  |  |
| `MB` | `MetaBall` | `bpy.types.MetaBall` | unread |  |  |  |  |  |  |  |  |  |  |
| `MA` | `Material` | `bpy.types.Material` | typed+sidecar | C6 flatten + shader network; GP style stub |  |  |  |  |  |  |  |  |  |
| `TE` | `Tex` | `bpy.types.Texture` | partial | BI Tex; Image path; no procedural invent |  |  |  |  |  |  |  |  |  |
| `IM` | `Image` | `bpy.types.Image` | typed+sidecar | packed + filepath |  |  |  |  |  |  |  |  |  |
| `LT` | `Lattice` | `bpy.types.Lattice` | unread |  |  |  |  |  |  |  |  |  |  |
| `LA` | `Light` | `bpy.types.Light` | typed+sidecar | aiLight + $light.blend.* + lights[]; 0al17-20 |  |  |  |  |  |  |  |  |  |
| `CA` | `Camera` | `bpy.types.Camera` | typed+sidecar | clip; DOF meta; no FOV invent |  |  |  |  |  |  |  |  |  |
| `KE` | `Key` | `bpy.types.Key / ShapeKey` | typed+sidecar | aiAnimMesh + morph anim |  |  |  |  |  |  |  |  |  |
| `WO` | `World` | `bpy.types.World` | typed+sidecar | worldEnv; shader network; sampling Presence |  |  |  |  |  |  |  |  |  |
| `SR` | `bScreen` | `bpy.types.Screen` | N/A | editor |  |  |  |  |  |  |  |  |  |
| `VF` | `VFont` | `bpy.types.VectorFont` | unread |  |  |  |  |  |  |  |  |  |  |
| `TX` | `Text` | `bpy.types.Text` | unread |  |  |  |  |  |  |  |  |  |  |
| `SK` | `Speaker` | `bpy.types.Speaker` | unread |  |  |  |  |  |  |  |  |  |  |
| `SO` | `Sound` | `bpy.types.Sound` | unread |  |  |  |  |  |  |  |  |  |  |
| `GR` | `Collection` | `bpy.types.Collection` | typed+sidecar | tree, hide_render, sceneLinked; Group hull |  |  |  |  |  |  |  |  |  |
| `AR` | `bArmature` | `bpy.types.Armature` | typed | bones + pose Actions |  |  |  |  |  |  |  |  |  |
| `AC` | `bAction` | `bpy.types.Action` | typed+sidecar | TRS/pose/shape; pointer sidecar |  |  |  |  |  |  |  |  |  |
| `NT` | `bNodeTree` | `bpy.types.NodeTree` | sidecar | shader network; not typed ShaderNode kids |  |  |  |  |  |  |  |  |  |
| `BR` | `Brush` | `bpy.types.Brush` | sidecar | sculpt cloth brushes inventory |  |  |  |  |  |  |  |  |  |
| `PA` | `ParticleSettings` | `bpy.types.ParticleSettings` | sidecar | C13/C14 settings; not typed aiParticle |  |  |  |  |  |  |  |  |  |
| `GD` | `bGPdata` | `legacy GPencil` | unread | legacy GP |  |  |  |  |  |  |  |  |  |
| `WM` | `wmWindowManager` | `bpy.types.WindowManager` | N/A | editor |  |  |  |  |  |  |  |  |  |
| `MC` | `MovieClip` | `bpy.types.MovieClip` | unread |  |  |  |  |  |  |  |  |  |  |
| `MS` | `Mask` | `bpy.types.Mask` | unread |  |  |  |  |  |  |  |  |  |  |
| `LS` | `FreestyleLineStyle` | `bpy.types.FreestyleLineStyle` | partial | nodetree emit if Present |  |  |  |  |  |  |  |  |  |
| `PL` | `Palette` | `bpy.types.Palette` | unread |  |  |  |  |  |  |  |  |  |  |
| `PC` | `PaintCurve` | `bpy.types.PaintCurve` | unread |  |  |  |  |  |  |  |  |  |  |
| `CF` | `CacheFile` | `bpy.types.CacheFile` | sidecar | Alembic/MDD path Presence |  |  |  |  |  |  |  |  |  |
| `WS` | `WorkSpace` | `bpy.types.WorkSpace` | N/A | editor |  |  |  |  |  |  |  |  |  |
| `LP` | `LightProbe` | `bpy.types.LightProbe` | unread | EEVEE probes |  |  |  |  |  |  |  |  |  |
| `CV` | `Curves` | `bpy.types.Curves` | unread | new hair curves object |  |  |  |  |  |  |  |  |  |
| `PT` | `PointCloud` | `bpy.types.PointCloud` | unread |  |  |  |  |  |  |  |  |  |  |
| `VO` | `Volume` | `bpy.types.Volume` | unread | OpenVDB volume ID |  |  |  |  |  |  |  |  |  |
| `GP` | `GreasePencil` | `bpy.types.GreasePencil` | partial | ID hull only; no stroke tessellation |  |  |  |  |  |  |  |  |  |

SDNA rename: on-disk `Lamp` = RNA/DNA `Light` (`dna_rename_defs.h`).

---

## 2. Field-level (render-critical DNA)

Arris column: `read` = Convert reads the SDNA member. Emit still Presence-gated (omit if unread).

### Light / Lamp (`Light` / Convert `Lamp`)

RNA `bpy.types.Light`. Arris Convert is `Lamp`. 0al17 radius/exposure/normalize; 0al18 use_shadow; 0al19 typed aiLight; 0al20 no ctor-zero copy.

DNA members in `DNA_light_types.h`: **37**. Arris Convert `Lamp`: **yes**.

| DNA member | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `id_type` | — |  |  |  |  |  |  |  |  |  |
| `id` | read |  |  |  |  |  |  |  |  |  |
| `type` | read |  |  |  |  |  |  |  |  |  |
| `flag` | read |  |  |  |  |  |  |  |  |  |
| `mode` | read |  |  |  |  |  |  |  |  |  |
| `r` | read |  |  |  |  |  |  |  |  |  |
| `temperature` | — |  |  |  |  |  |  |  |  |  |
| `energy` | read |  |  |  |  |  |  |  |  |  |
| `exposure` | read |  |  |  |  |  |  |  |  |  |
| `radius` | read |  |  |  |  |  |  |  |  |  |
| `spotsize` | read |  |  |  |  |  |  |  |  |  |
| `spotblend` | read |  |  |  |  |  |  |  |  |  |
| `area_shape` | read |  |  |  |  |  |  |  |  |  |
| `_pad1` | — |  |  |  |  |  |  |  |  |  |
| `area_size` | read |  |  |  |  |  |  |  |  |  |
| `area_sizey` | read |  |  |  |  |  |  |  |  |  |
| `area_sizez` | read |  |  |  |  |  |  |  |  |  |
| `area_spread` | — |  |  |  |  |  |  |  |  |  |
| `sun_angle` | read |  |  |  |  |  |  |  |  |  |
| `pr_texture` | — |  |  |  |  |  |  |  |  |  |
| `use_nodes` | — |  |  |  |  |  |  |  |  |  |
| `clipsta` | — |  |  |  |  |  |  |  |  |  |
| `clipend_deprecated` | — |  |  |  |  |  |  |  |  |  |
| `cascade_max_dist` | — |  |  |  |  |  |  |  |  |  |
| `cascade_exponent` | — |  |  |  |  |  |  |  |  |  |
| `cascade_fade` | — |  |  |  |  |  |  |  |  |  |
| `cascade_count` | — |  |  |  |  |  |  |  |  |  |
| `diff_fac` | — |  |  |  |  |  |  |  |  |  |
| `spec_fac` | — |  |  |  |  |  |  |  |  |  |
| `transmission_fac` | — |  |  |  |  |  |  |  |  |  |
| `volume_fac` | — |  |  |  |  |  |  |  |  |  |
| `att_dist` | — |  |  |  |  |  |  |  |  |  |
| `shadow_filter_radius` | — |  |  |  |  |  |  |  |  |  |
| `shadow_maximum_resolution` | — |  |  |  |  |  |  |  |  |  |
| `shadow_jitter_overblur` | — |  |  |  |  |  |  |  |  |  |
| `energy_deprecated` | — |  |  |  |  |  |  |  |  |  |
| `_pad2` | — |  |  |  |  |  |  |  |  |  |

### Object (`Object` / Convert `Object`)

RNA `bpy.types.Object`. TRS typed; hide/visibility sidecar; modifiers/psys markers.

DNA members in `DNA_object_types.h`: **81**. Arris Convert `Object`: **yes**.

| DNA member | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `id_type` | — |  |  |  |  |  |  |  |  |  |
| `id` | read |  |  |  |  |  |  |  |  |  |
| `type` | read |  |  |  |  |  |  |  |  |  |
| `partype` | — |  |  |  |  |  |  |  |  |  |
| `par1` | — |  |  |  |  |  |  |  |  |  |
| `parsubstr` | — |  |  |  |  |  |  |  |  |  |
| `parent_bone_head_tail_factor` | — |  |  |  |  |  |  |  |  |  |
| `_pad4` | — |  |  |  |  |  |  |  |  |  |
| `proxy` | read |  |  |  |  |  |  |  |  |  |
| `proxy_group` | read |  |  |  |  |  |  |  |  |  |
| `proxy_from` | read |  |  |  |  |  |  |  |  |  |
| `nullptr` | — |  |  |  |  |  |  |  |  |  |
| `data` | read |  |  |  |  |  |  |  |  |  |
| `avs` | — |  |  |  |  |  |  |  |  |  |
| `mpath` | — |  |  |  |  |  |  |  |  |  |
| `effect` | — |  |  |  |  |  |  |  |  |  |
| `defbase` | read |  |  |  |  |  |  |  |  |  |
| `fmaps` | — |  |  |  |  |  |  |  |  |  |
| `modifiers` | read |  |  |  |  |  |  |  |  |  |
| `greasepencil_modifiers` | — |  |  |  |  |  |  |  |  |  |
| `shader_fx` | — |  |  |  |  |  |  |  |  |  |
| `mode` | — |  |  |  |  |  |  |  |  |  |
| `restore_mode` | — |  |  |  |  |  |  |  |  |  |
| `matbits` | — |  |  |  |  |  |  |  |  |  |
| `totcol` | read |  |  |  |  |  |  |  |  |  |
| `actcol` | — |  |  |  |  |  |  |  |  |  |
| `loc` | — |  |  |  |  |  |  |  |  |  |
| `scale` | read |  |  |  |  |  |  |  |  |  |
| `dsize` | — |  |  |  |  |  |  |  |  |  |
| `dscale` | — |  |  |  |  |  |  |  |  |  |
| `rot` | — |  |  |  |  |  |  |  |  |  |
| `quat` | — |  |  |  |  |  |  |  |  |  |
| `dquat` | — |  |  |  |  |  |  |  |  |  |
| `rotAxis` | — |  |  |  |  |  |  |  |  |  |
| `rotAngle` | read |  |  |  |  |  |  |  |  |  |
| `lay` | read |  |  |  |  |  |  |  |  |  |
| `flag` | — |  |  |  |  |  |  |  |  |  |
| `colbits` | read |  |  |  |  |  |  |  |  |  |
| `transflag` | — |  |  |  |  |  |  |  |  |  |
| `protectflag` | — |  |  |  |  |  |  |  |  |  |
| `trackflag` | — |  |  |  |  |  |  |  |  |  |
| `nlaflag` | — |  |  |  |  |  |  |  |  |  |
| `_pad1` | — |  |  |  |  |  |  |  |  |  |
| `duplicator_visibility_flag` | — |  |  |  |  |  |  |  |  |  |
| `OB_DUPLI_FLAG_RENDER` | — |  |  |  |  |  |  |  |  |  |
| `base_flag` | — |  |  |  |  |  |  |  |  |  |
| `base_local_view_bits` | — |  |  |  |  |  |  |  |  |  |
| `col_group` | — |  |  |  |  |  |  |  |  |  |
| `rotmode` | read |  |  |  |  |  |  |  |  |  |
| `boundtype` | — |  |  |  |  |  |  |  |  |  |
| `collision_boundtype` | — |  |  |  |  |  |  |  |  |  |
| `dtx` | — |  |  |  |  |  |  |  |  |  |
| `dt` | — |  |  |  |  |  |  |  |  |  |
| `empty_drawtype` | read |  |  |  |  |  |  |  |  |  |
| `empty_drawsize` | read |  |  |  |  |  |  |  |  |  |
| `instance_faces_scale` | — |  |  |  |  |  |  |  |  |  |
| `index` | — |  |  |  |  |  |  |  |  |  |
| `actdef` | — |  |  |  |  |  |  |  |  |  |
| `color` | — |  |  |  |  |  |  |  |  |  |
| `visibility_flag` | read |  |  |  |  |  |  |  |  |  |
| `softflag` | — |  |  |  |  |  |  |  |  |  |
| `shapenr` | — |  |  |  |  |  |  |  |  |  |
| `shapeflag` | — |  |  |  |  |  |  |  |  |  |
| `_pad3` | — |  |  |  |  |  |  |  |  |  |
| `constraints` | — |  |  |  |  |  |  |  |  |  |
| `hooks` | — |  |  |  |  |  |  |  |  |  |
| `particlesystem` | read |  |  |  |  |  |  |  |  |  |
| `pc_ids` | — |  |  |  |  |  |  |  |  |  |
| `ima_ofs` | — |  |  |  |  |  |  |  |  |  |
| `iuser` | — |  |  |  |  |  |  |  |  |  |
| `empty_image_visibility_flag` | — |  |  |  |  |  |  |  |  |  |
| `empty_image_depth` | — |  |  |  |  |  |  |  |  |  |
| `empty_image_flag` | — |  |  |  |  |  |  |  |  |  |
| `modifier_flag` | — |  |  |  |  |  |  |  |  |  |
| `shadow_terminator_normal_offset` | — |  |  |  |  |  |  |  |  |  |
| `shadow_terminator_geometry_offset` | — |  |  |  |  |  |  |  |  |  |
| `shadow_terminator_shading_offset` | — |  |  |  |  |  |  |  |  |  |
| `lineart` | — |  |  |  |  |  |  |  |  |  |
| `light_linking` | — |  |  |  |  |  |  |  |  |  |
| `runtime` | — |  |  |  |  |  |  |  |  |  |
| `const` | — |  |  |  |  |  |  |  |  |  |

### Mesh (`Mesh` / Convert `Mesh`)

RNA `bpy.types.Mesh`. Geometry typed; CustomData sidecar; srcVert for mesh_cache.

DNA members in `DNA_mesh_types.h`: **54**. Arris Convert `Mesh`: **yes**.

| DNA member | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `id_type` | — |  |  |  |  |  |  |  |  |  |
| `id` | read |  |  |  |  |  |  |  |  |  |
| `verts_num` | read |  |  |  |  |  |  |  |  |  |
| `edges_num` | read |  |  |  |  |  |  |  |  |  |
| `faces_num` | read |  |  |  |  |  |  |  |  |  |
| `corners_num` | read |  |  |  |  |  |  |  |  |  |
| `face_offset_indices` | read |  |  |  |  |  |  |  |  |  |
| `vert_data` | read |  |  |  |  |  |  |  |  |  |
| `edge_data` | read |  |  |  |  |  |  |  |  |  |
| `face_data` | read |  |  |  |  |  |  |  |  |  |
| `corner_data` | read |  |  |  |  |  |  |  |  |  |
| `vertex_group_names` | read |  |  |  |  |  |  |  |  |  |
| `vertex_group_active_index` | — |  |  |  |  |  |  |  |  |  |
| `attributes_active_index` | — |  |  |  |  |  |  |  |  |  |
| `totselect` | — |  |  |  |  |  |  |  |  |  |
| `act_face` | — |  |  |  |  |  |  |  |  |  |
| `texspace_location` | — |  |  |  |  |  |  |  |  |  |
| `texspace_size` | — |  |  |  |  |  |  |  |  |  |
| `texspace_flag` | — |  |  |  |  |  |  |  |  |  |
| `editflag` | — |  |  |  |  |  |  |  |  |  |
| `flag` | — |  |  |  |  |  |  |  |  |  |
| `smoothresh_legacy` | read |  |  |  |  |  |  |  |  |  |
| `remesh_voxel_size` | — |  |  |  |  |  |  |  |  |  |
| `remesh_voxel_adaptivity` | — |  |  |  |  |  |  |  |  |  |
| `face_sets_color_seed` | — |  |  |  |  |  |  |  |  |  |
| `face_sets_color_default` | — |  |  |  |  |  |  |  |  |  |
| `active_color_attribute` | — |  |  |  |  |  |  |  |  |  |
| `default_color_attribute` | — |  |  |  |  |  |  |  |  |  |
| `active_uv_map_attribute` | — |  |  |  |  |  |  |  |  |  |
| `default_uv_map_attribute` | — |  |  |  |  |  |  |  |  |  |
| `stencil_uv_map_attribute` | — |  |  |  |  |  |  |  |  |  |
| `clone_uv_map_attribute` | — |  |  |  |  |  |  |  |  |  |
| `symmetry` | — |  |  |  |  |  |  |  |  |  |
| `remesh_mode` | — |  |  |  |  |  |  |  |  |  |
| `totcol` | — |  |  |  |  |  |  |  |  |  |
| `cd_flag` | — |  |  |  |  |  |  |  |  |  |
| `subdiv` | read |  |  |  |  |  |  |  |  |  |
| `subdivr` | read |  |  |  |  |  |  |  |  |  |
| `subsurftype` | read |  |  |  |  |  |  |  |  |  |
| `mpoly` | read |  |  |  |  |  |  |  |  |  |
| `mloop` | read |  |  |  |  |  |  |  |  |  |
| `mvert` | read |  |  |  |  |  |  |  |  |  |
| `medge` | read |  |  |  |  |  |  |  |  |  |
| `dvert` | read |  |  |  |  |  |  |  |  |  |
| `mtface` | read |  |  |  |  |  |  |  |  |  |
| `tface` | read |  |  |  |  |  |  |  |  |  |
| `mcol` | read |  |  |  |  |  |  |  |  |  |
| `mface` | read |  |  |  |  |  |  |  |  |  |
| `fdata_legacy` | read |  |  |  |  |  |  |  |  |  |
| `totface_legacy` | read |  |  |  |  |  |  |  |  |  |
| `_pad1` | — |  |  |  |  |  |  |  |  |  |
| `radial_symmetry` | — |  |  |  |  |  |  |  |  |  |
| `runtime` | — |  |  |  |  |  |  |  |  |  |
| `const` | — |  |  |  |  |  |  |  |  |  |

### Material (`Material` / Convert `Material`)

RNA `bpy.types.Material`. Nodes -> typed C6 + BLEND_shader_network. Unlinked unread omit.

DNA members in `DNA_material_types.h`: **37**. Arris Convert `Material`: **yes**.

| DNA member | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `id_type` | — |  |  |  |  |  |  |  |  |  |
| `id` | read |  |  |  |  |  |  |  |  |  |
| `flag` | read |  |  |  |  |  |  |  |  |  |
| `surface_render_method` | — |  |  |  |  |  |  |  |  |  |
| `_pad1` | — |  |  |  |  |  |  |  |  |  |
| `r` | read |  |  |  |  |  |  |  |  |  |
| `specr` | read |  |  |  |  |  |  |  |  |  |
| `alpha` | read |  |  |  |  |  |  |  |  |  |
| `ray_mirror` | read |  |  |  |  |  |  |  |  |  |
| `spec` | read |  |  |  |  |  |  |  |  |  |
| `gloss_mir` | read |  |  |  |  |  |  |  |  |  |
| `roughness` | read |  |  |  |  |  |  |  |  |  |
| `metallic` | read |  |  |  |  |  |  |  |  |  |
| `use_nodes` | read |  |  |  |  |  |  |  |  |  |
| `pr_type` | — |  |  |  |  |  |  |  |  |  |
| `pr_texture` | read |  |  |  |  |  |  |  |  |  |
| `pr_flag` | — |  |  |  |  |  |  |  |  |  |
| `index` | read |  |  |  |  |  |  |  |  |  |
| `line_col` | — |  |  |  |  |  |  |  |  |  |
| `line_priority` | — |  |  |  |  |  |  |  |  |  |
| `vcol_alpha` | read |  |  |  |  |  |  |  |  |  |
| `paint_active_slot` | — |  |  |  |  |  |  |  |  |  |
| `paint_clone_slot` | — |  |  |  |  |  |  |  |  |  |
| `tot_slots` | — |  |  |  |  |  |  |  |  |  |
| `displacement_method` | — |  |  |  |  |  |  |  |  |  |
| `thickness_mode` | — |  |  |  |  |  |  |  |  |  |
| `alpha_threshold` | read |  |  |  |  |  |  |  |  |  |
| `refract_depth` | — |  |  |  |  |  |  |  |  |  |
| `blend_method` | read |  |  |  |  |  |  |  |  |  |
| `MA_BM_SOLID` | — |  |  |  |  |  |  |  |  |  |
| `blend_shadow` | — |  |  |  |  |  |  |  |  |  |
| `MA_BS_SOLID` | — |  |  |  |  |  |  |  |  |  |
| `blend_flag` | — |  |  |  |  |  |  |  |  |  |
| `volume_intersection_method` | — |  |  |  |  |  |  |  |  |  |
| `inflate_bounds` | — |  |  |  |  |  |  |  |  |  |
| `_pad3` | — |  |  |  |  |  |  |  |  |  |
| `gpumaterial` | — |  |  |  |  |  |  |  |  |  |

### Camera (`Camera` / Convert `Camera`)

RNA `bpy.types.Camera`. Clip typed when >0 path still uses DNA values when Present; DOF meta.

DNA members in `DNA_camera_types.h`: **41**. Arris Convert `Camera`: **yes**.

| DNA member | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `id_type` | — |  |  |  |  |  |  |  |  |  |
| `id` | read |  |  |  |  |  |  |  |  |  |
| `type` | read |  |  |  |  |  |  |  |  |  |
| `_pad0` | — |  |  |  |  |  |  |  |  |  |
| `composition_guide_flags` | — |  |  |  |  |  |  |  |  |  |
| `flag` | read |  |  |  |  |  |  |  |  |  |
| `_pad1` | — |  |  |  |  |  |  |  |  |  |
| `passepartalpha` | — |  |  |  |  |  |  |  |  |  |
| `clip_start` | — |  |  |  |  |  |  |  |  |  |
| `lens` | read |  |  |  |  |  |  |  |  |  |
| `sensor_x` | read |  |  |  |  |  |  |  |  |  |
| `shiftx` | read (`$cam.blend.shift_x`, with `shifty` → `shift_y`) |  |  |  |  |  |  |  |  |  |
| `dof_distance` | — |  |  |  |  |  |  |  |  |  |
| `sensor_fit` | read (`$cam.blend.sensor_fit` AUTO/HORIZONTAL/VERTICAL) |  |  |  |  |  |  |  |  |  |
| `panorama_type` | — |  |  |  |  |  |  |  |  |  |
| `_pad2` | — |  |  |  |  |  |  |  |  |  |
| `fisheye_fov` | — |  |  |  |  |  |  |  |  |  |
| `fisheye_lens` | — |  |  |  |  |  |  |  |  |  |
| `latitude_min` | — |  |  |  |  |  |  |  |  |  |
| `longitude_min` | — |  |  |  |  |  |  |  |  |  |
| `fisheye_polynomial_k0` | — |  |  |  |  |  |  |  |  |  |
| `fisheye_polynomial_k1` | — |  |  |  |  |  |  |  |  |  |
| `fisheye_polynomial_k2` | — |  |  |  |  |  |  |  |  |  |
| `fisheye_polynomial_k3` | — |  |  |  |  |  |  |  |  |  |
| `fisheye_polynomial_k4` | — |  |  |  |  |  |  |  |  |  |
| `central_cylindrical_range_u_min` | — |  |  |  |  |  |  |  |  |  |
| `central_cylindrical_range_u_max` | — |  |  |  |  |  |  |  |  |  |
| `central_cylindrical_range_v_min` | — |  |  |  |  |  |  |  |  |  |
| `central_cylindrical_range_v_max` | — |  |  |  |  |  |  |  |  |  |
| `central_cylindrical_radius` | — |  |  |  |  |  |  |  |  |  |
| `_pad3` | — |  |  |  |  |  |  |  |  |  |
| `custom_filepath` | — |  |  |  |  |  |  |  |  |  |
| `custom_bytecode_hash` | — |  |  |  |  |  |  |  |  |  |
| `custom_bytecode` | — |  |  |  |  |  |  |  |  |  |
| `custom_mode` | — |  |  |  |  |  |  |  |  |  |
| `_pad4` | — |  |  |  |  |  |  |  |  |  |
| `dof_ob` | read |  |  |  |  |  |  |  |  |  |
| `gpu_dof` | read |  |  |  |  |  |  |  |  |  |
| `bg_images` | — |  |  |  |  |  |  |  |  |  |
| `composition_guide_color` | — |  |  |  |  |  |  |  |  |  |
| `runtime` | — |  |  |  |  |  |  |  |  |  |

### World (`World` / Convert `World`)

RNA `bpy.types.World`. worldEnv Presence; no IBL invent.

DNA members in `DNA_world_types.h`: **22**. Arris Convert `World`: **yes**.

| DNA member | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `id_type` | — |  |  |  |  |  |  |  |  |  |
| `id` | read |  |  |  |  |  |  |  |  |  |
| `_pad0` | — |  |  |  |  |  |  |  |  |  |
| `texact` | — |  |  |  |  |  |  |  |  |  |
| `mistype` | — |  |  |  |  |  |  |  |  |  |
| `horr` | — |  |  |  |  |  |  |  |  |  |
| `exposure` | — |  |  |  |  |  |  |  |  |  |
| `mode` | — |  |  |  |  |  |  |  |  |  |
| `flag` | — |  |  |  |  |  |  |  |  |  |
| `misi` | — |  |  |  |  |  |  |  |  |  |
| `aodist` | — |  |  |  |  |  |  |  |  |  |
| `probe_resolution` | — |  |  |  |  |  |  |  |  |  |
| `sun_threshold` | — |  |  |  |  |  |  |  |  |  |
| `sun_angle` | — |  |  |  |  |  |  |  |  |  |
| `sun_shadow_maximum_resolution` | — |  |  |  |  |  |  |  |  |  |
| `sun_shadow_jitter_overblur` | — |  |  |  |  |  |  |  |  |  |
| `sun_shadow_filter_radius` | — |  |  |  |  |  |  |  |  |  |
| `pr_texture` | — |  |  |  |  |  |  |  |  |  |
| `use_nodes` | — |  |  |  |  |  |  |  |  |  |
| `_pad1` | — |  |  |  |  |  |  |  |  |  |
| `gpumaterial` | — |  |  |  |  |  |  |  |  |  |
| `last_update` | — |  |  |  |  |  |  |  |  |  |

### Scene (`Scene` / Convert `Scene`)

RNA `bpy.types.Scene`. FPS/units/frame Presence-gated; eevee/hydra DNA; view_settings.

DNA members in `DNA_scene_types.h`: **32**. Arris Convert `Scene`: **yes**.

| DNA member | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `id_type` | — |  |  |  |  |  |  |  |  |  |
| `id` | read |  |  |  |  |  |  |  |  |  |
| `base` | read |  |  |  |  |  |  |  |  |  |
| `basact` | read |  |  |  |  |  |  |  |  |  |
| `cursor` | — |  |  |  |  |  |  |  |  |  |
| `lay` | read |  |  |  |  |  |  |  |  |  |
| `layact` | — |  |  |  |  |  |  |  |  |  |
| `_pad2` | — |  |  |  |  |  |  |  |  |  |
| `flag` | — |  |  |  |  |  |  |  |  |  |
| `use_nodes` | — |  |  |  |  |  |  |  |  |  |
| `_pad3` | — |  |  |  |  |  |  |  |  |  |
| `nodetree` | — |  |  |  |  |  |  |  |  |  |
| `compositing_node_group` | — |  |  |  |  |  |  |  |  |  |
| `compositor_effects` | — |  |  |  |  |  |  |  |  |  |
| `markers` | — |  |  |  |  |  |  |  |  |  |
| `transform_spaces` | — |  |  |  |  |  |  |  |  |  |
| `orientation_slots` | — |  |  |  |  |  |  |  |  |  |
| `fps_info` | — |  |  |  |  |  |  |  |  |  |
| `depsgraph_hash` | — |  |  |  |  |  |  |  |  |  |
| `playback_loop_mode` | — |  |  |  |  |  |  |  |  |  |
| `_pad7` | — |  |  |  |  |  |  |  |  |  |
| `active_keyingset` | — |  |  |  |  |  |  |  |  |  |
| `keyingsets` | — |  |  |  |  |  |  |  |  |  |
| `view_settings` | read |  |  |  |  |  |  |  |  |  |
| `display_settings` | — |  |  |  |  |  |  |  |  |  |
| `sequencer_colorspace_settings` | — |  |  |  |  |  |  |  |  |  |
| `view_layers` | — |  |  |  |  |  |  |  |  |  |
| `layer_properties` | — |  |  |  |  |  |  |  |  |  |
| `simulation_frame_start` | — |  |  |  |  |  |  |  |  |  |
| `simulation_frame_end` | — |  |  |  |  |  |  |  |  |  |
| `runtime` | — |  |  |  |  |  |  |  |  |  |
| `const` | — |  |  |  |  |  |  |  |  |  |

### ParticleSettings (`ParticleSettings` / Convert `ParticleSettings`)

RNA `bpy.types.ParticleSettings`. Sidecar only. hair_length RNA = DNA `normfac*4`. rad_* omit if key absent.

DNA members in `DNA_particle_types.h`: **80**. Arris Convert `ParticleSettings`: **yes**.

| DNA member | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `id_type` | — |  |  |  |  |  |  |  |  |  |
| `id` | read |  |  |  |  |  |  |  |  |  |
| `flag` | read |  |  |  |  |  |  |  |  |  |
| `_pad1` | — |  |  |  |  |  |  |  |  |  |
| `type` | read |  |  |  |  |  |  |  |  |  |
| `from` | read |  |  |  |  |  |  |  |  |  |
| `distr` | read |  |  |  |  |  |  |  |  |  |
| `texact` | — |  |  |  |  |  |  |  |  |  |
| `phystype` | read |  |  |  |  |  |  |  |  |  |
| `rotmode` | read |  |  |  |  |  |  |  |  |  |
| `avemode` | — |  |  |  |  |  |  |  |  |  |
| `reactevent` | — |  |  |  |  |  |  |  |  |  |
| `draw` | read |  |  |  |  |  |  |  |  |  |
| `draw_size` | — |  |  |  |  |  |  |  |  |  |
| `draw_as` | read |  |  |  |  |  |  |  |  |  |
| `childtype` | read |  |  |  |  |  |  |  |  |  |
| `_pad2` | — |  |  |  |  |  |  |  |  |  |
| `ren_as` | read |  |  |  |  |  |  |  |  |  |
| `subframes` | — |  |  |  |  |  |  |  |  |  |
| `draw_col` | — |  |  |  |  |  |  |  |  |  |
| `draw_step` | — |  |  |  |  |  |  |  |  |  |
| `hair_step` | read |  |  |  |  |  |  |  |  |  |
| `adapt_angle` | — |  |  |  |  |  |  |  |  |  |
| `disp` | — |  |  |  |  |  |  |  |  |  |
| `integrator` | — |  |  |  |  |  |  |  |  |  |
| `rotfrom` | — |  |  |  |  |  |  |  |  |  |
| `kink` | read |  |  |  |  |  |  |  |  |  |
| `kink_axis` | — |  |  |  |  |  |  |  |  |  |
| `bb_align` | — |  |  |  |  |  |  |  |  |  |
| `bb_tilt` | — |  |  |  |  |  |  |  |  |  |
| `bb_vel_head` | — |  |  |  |  |  |  |  |  |  |
| `bb_vel_tail` | — |  |  |  |  |  |  |  |  |  |
| `color_vec_max` | — |  |  |  |  |  |  |  |  |  |
| `sta` | read |  |  |  |  |  |  |  |  |  |
| `timetweak` | — |  |  |  |  |  |  |  |  |  |
| `jitfac` | read |  |  |  |  |  |  |  |  |  |
| `totpart` | read |  |  |  |  |  |  |  |  |  |
| `time_flag` | — |  |  |  |  |  |  |  |  |  |
| `_pad0` | — |  |  |  |  |  |  |  |  |  |
| `normfac` | read |  |  |  |  |  |  |  |  |  |
| `reactfac` | — |  |  |  |  |  |  |  |  |  |
| `ob_vel` | — |  |  |  |  |  |  |  |  |  |
| `avefac` | — |  |  |  |  |  |  |  |  |  |
| `mass` | read |  |  |  |  |  |  |  |  |  |
| `acc` | — |  |  |  |  |  |  |  |  |  |
| `randlength` | read |  |  |  |  |  |  |  |  |  |
| `child_flag` | read |  |  |  |  |  |  |  |  |  |
| `_pad3` | — |  |  |  |  |  |  |  |  |  |
| `child_percent` | read |  |  |  |  |  |  |  |  |  |
| `parents` | read |  |  |  |  |  |  |  |  |  |
| `childrad` | read |  |  |  |  |  |  |  |  |  |
| `clumpfac` | read |  |  |  |  |  |  |  |  |  |
| `kink_amp` | read |  |  |  |  |  |  |  |  |  |
| `kink_amp_clump` | read |  |  |  |  |  |  |  |  |  |
| `kink_extra_steps` | read |  |  |  |  |  |  |  |  |  |
| `_pad4` | — |  |  |  |  |  |  |  |  |  |
| `kink_axis_random` | read |  |  |  |  |  |  |  |  |  |
| `rough1` | — |  |  |  |  |  |  |  |  |  |
| `rough2` | — |  |  |  |  |  |  |  |  |  |
| `rough_end` | — |  |  |  |  |  |  |  |  |  |
| `clength` | read |  |  |  |  |  |  |  |  |  |
| `parting_fac` | read |  |  |  |  |  |  |  |  |  |
| `parting_min` | read |  |  |  |  |  |  |  |  |  |
| `branch_thres` | read |  |  |  |  |  |  |  |  |  |
| `draw_line` | — |  |  |  |  |  |  |  |  |  |
| `path_start` | read |  |  |  |  |  |  |  |  |  |
| `trail_count` | — |  |  |  |  |  |  |  |  |  |
| `keyed_loops` | — |  |  |  |  |  |  |  |  |  |
| `clump_noise_size` | — |  |  |  |  |  |  |  |  |  |
| `bending_random` | — |  |  |  |  |  |  |  |  |  |
| `instance_weights` | read |  |  |  |  |  |  |  |  |  |
| `force_group` | — |  |  |  |  |  |  |  |  |  |
| `use_modifier_stack` | — |  |  |  |  |  |  |  |  |  |
| `_pad5` | — |  |  |  |  |  |  |  |  |  |
| `shape_flag` | read |  |  |  |  |  |  |  |  |  |
| `_pad6` | — |  |  |  |  |  |  |  |  |  |
| `twist` | — |  |  |  |  |  |  |  |  |  |
| `_pad8` | — |  |  |  |  |  |  |  |  |  |
| `shape` | read |  |  |  |  |  |  |  |  |  |
| `rad_root` | read |  |  |  |  |  |  |  |  |  |

### ParticleSystem (`ParticleSystem` / Convert `ParticleSystem`)

RNA `bpy.types.ParticleSystem`. Marker + settings bind; HairKeys when DNA written; PointCache path.

DNA members in `DNA_particle_types.h`: **24**. Arris Convert `ParticleSystem`: **yes**.

| DNA member | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `part` | read |  |  |  |  |  |  |  |  |  |
| `particles` | read |  |  |  |  |  |  |  |  |  |
| `child` | read |  |  |  |  |  |  |  |  |  |
| `childcachebufs` | — |  |  |  |  |  |  |  |  |  |
| `targets` | — |  |  |  |  |  |  |  |  |  |
| `name` | — |  |  |  |  |  |  |  |  |  |
| `cfra` | — |  |  |  |  |  |  |  |  |  |
| `seed` | read |  |  |  |  |  |  |  |  |  |
| `flag` | — |  |  |  |  |  |  |  |  |  |
| `totpart` | read |  |  |  |  |  |  |  |  |  |
| `recalc` | — |  |  |  |  |  |  |  |  |  |
| `target_psys` | — |  |  |  |  |  |  |  |  |  |
| `_pad1` | — |  |  |  |  |  |  |  |  |  |
| `_pad2` | — |  |  |  |  |  |  |  |  |  |
| `vgroup` | read |  |  |  |  |  |  |  |  |  |
| `vg_neg` | read |  |  |  |  |  |  |  |  |  |
| `_pad3` | — |  |  |  |  |  |  |  |  |  |
| `ptcaches` | read |  |  |  |  |  |  |  |  |  |
| `fluid_springs` | — |  |  |  |  |  |  |  |  |  |
| `tot_fluidsprings` | — |  |  |  |  |  |  |  |  |  |
| `tree` | — |  |  |  |  |  |  |  |  |  |
| `dt_frac` | — |  |  |  |  |  |  |  |  |  |
| `lattice_strength` | — |  |  |  |  |  |  |  |  |  |
| `batch_cache` | — |  |  |  |  |  |  |  |  |  |

### RenderData (`RenderData` / Convert `RenderData`)

Nested Scene.r. FPS `frs_sec`/`frs_sec_base`; hair_type DNA ≠ cycles_curves_shape.

DNA members in `DNA_scene_types.h`: **82**. Arris Convert `RenderData`: **yes**.

| DNA member | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `im_format` | — |  |  |  |  |  |  |  |  |  |
| `cfra` | — |  |  |  |  |  |  |  |  |  |
| `subframe` | — |  |  |  |  |  |  |  |  |  |
| `psfra` | — |  |  |  |  |  |  |  |  |  |
| `images` | — |  |  |  |  |  |  |  |  |  |
| `flag` | — |  |  |  |  |  |  |  |  |  |
| `framelen` | — |  |  |  |  |  |  |  |  |  |
| `frame_step` | — |  |  |  |  |  |  |  |  |  |
| `dimensionspreset` | — |  |  |  |  |  |  |  |  |  |
| `size` | — |  |  |  |  |  |  |  |  |  |
| `xsch` | — |  |  |  |  |  |  |  |  |  |
| `ysch` | — |  |  |  |  |  |  |  |  |  |
| `tilex` | — |  |  |  |  |  |  |  |  |  |
| `tiley` | — |  |  |  |  |  |  |  |  |  |
| `color_mode` | — |  |  |  |  |  |  |  |  |  |
| `imtype` | — |  |  |  |  |  |  |  |  |  |
| `subimtype` | — |  |  |  |  |  |  |  |  |  |
| `quality` | — |  |  |  |  |  |  |  |  |  |
| `use_lock_interface` | — |  |  |  |  |  |  |  |  |  |
| `_pad7` | — |  |  |  |  |  |  |  |  |  |
| `scemode` | — |  |  |  |  |  |  |  |  |  |
| `mode` | — |  |  |  |  |  |  |  |  |  |
| `frs_sec` | read |  |  |  |  |  |  |  |  |  |
| `alphamode` | — |  |  |  |  |  |  |  |  |  |
| `_pad0` | — |  |  |  |  |  |  |  |  |  |
| `border` | — |  |  |  |  |  |  |  |  |  |
| `layers` | — |  |  |  |  |  |  |  |  |  |
| `actlay` | — |  |  |  |  |  |  |  |  |  |
| `_pad1` | — |  |  |  |  |  |  |  |  |  |
| `xasp` | — |  |  |  |  |  |  |  |  |  |
| `ppm_factor` | — |  |  |  |  |  |  |  |  |  |
| `ppm_base` | — |  |  |  |  |  |  |  |  |  |
| `frs_sec_base` | read |  |  |  |  |  |  |  |  |  |
| `gauss` | — |  |  |  |  |  |  |  |  |  |
| `color_mgt_flag` | — |  |  |  |  |  |  |  |  |  |
| `dither_intensity` | — |  |  |  |  |  |  |  |  |  |
| `bake_mode` | — |  |  |  |  |  |  |  |  |  |
| `bake_flag` | — |  |  |  |  |  |  |  |  |  |
| `bake_margin` | — |  |  |  |  |  |  |  |  |  |
| `bake_margin_type` | — |  |  |  |  |  |  |  |  |  |
| `pic` | — |  |  |  |  |  |  |  |  |  |
| `stamp` | — |  |  |  |  |  |  |  |  |  |
| `R_STAMP_MEMORY` | — |  |  |  |  |  |  |  |  |  |
| `stamp_font_id` | — |  |  |  |  |  |  |  |  |  |
| `_pad3` | — |  |  |  |  |  |  |  |  |  |
| `stamp_udata` | — |  |  |  |  |  |  |  |  |  |
| `fg_stamp` | — |  |  |  |  |  |  |  |  |  |
| `bg_stamp` | — |  |  |  |  |  |  |  |  |  |
| `seq_prev_type` | — |  |  |  |  |  |  |  |  |  |
| `seq_flag` | — |  |  |  |  |  |  |  |  |  |
| `_pad5` | — |  |  |  |  |  |  |  |  |  |
| `simplify_subsurf` | — |  |  |  |  |  |  |  |  |  |
| `simplify_subsurf_render` | — |  |  |  |  |  |  |  |  |  |
| `simplify_gpencil` | — |  |  |  |  |  |  |  |  |  |
| `simplify_particles` | — |  |  |  |  |  |  |  |  |  |
| `simplify_particles_render` | — |  |  |  |  |  |  |  |  |  |
| `simplify_volumes` | — |  |  |  |  |  |  |  |  |  |
| `line_thickness_mode` | — |  |  |  |  |  |  |  |  |  |
| `unit_line_thickness` | — |  |  |  |  |  |  |  |  |  |
| `engine` | — |  |  |  |  |  |  |  |  |  |
| `perf_flag` | — |  |  |  |  |  |  |  |  |  |
| `anisotropic_filter` | — |  |  |  |  |  |  |  |  |  |
| `_pad8` | — |  |  |  |  |  |  |  |  |  |
| `preview_pixel_size` | — |  |  |  |  |  |  |  |  |  |
| `_pad4` | — |  |  |  |  |  |  |  |  |  |
| `views` | — |  |  |  |  |  |  |  |  |  |
| `actview` | — |  |  |  |  |  |  |  |  |  |
| `views_format` | — |  |  |  |  |  |  |  |  |  |
| `_pad9` | — |  |  |  |  |  |  |  |  |  |
| `hair_type` | read |  |  |  |  |  |  |  |  |  |
| `hair_subdiv` | — |  |  |  |  |  |  |  |  |  |
| `motion_blur_shutter` | — |  |  |  |  |  |  |  |  |  |
| `motion_blur_position` | — |  |  |  |  |  |  |  |  |  |
| `compositor_device` | — |  |  |  |  |  |  |  |  |  |
| `compositor_cache_flags` | — |  |  |  |  |  |  |  |  |  |
| `_pad10` | — |  |  |  |  |  |  |  |  |  |
| `compositor_precision` | — |  |  |  |  |  |  |  |  |  |
| `compositor_denoise_device` | — |  |  |  |  |  |  |  |  |  |
| `compositor_denoise_preview_quality` | — |  |  |  |  |  |  |  |  |  |
| `compositor_denoise_final_quality` | — |  |  |  |  |  |  |  |  |  |
| `time_jump_delta` | — |  |  |  |  |  |  |  |  |  |
| `time_jump_unit` | — |  |  |  |  |  |  |  |  |  |

### UnitSettings (`UnitSettings` / Convert `UnitSettings`)

Scene.unit.scale_length -> metersPerUnit only when SDNA Present.

DNA members in `DNA_scene_types.h`: **9**. Arris Convert `UnitSettings`: **yes**.

| DNA member | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `scale_length` | read |  |  |  |  |  |  |  |  |  |
| `system` | — |  |  |  |  |  |  |  |  |  |
| `system_rotation` | — |  |  |  |  |  |  |  |  |  |
| `flag` | — |  |  |  |  |  |  |  |  |  |
| `length_unit` | — |  |  |  |  |  |  |  |  |  |
| `mass_unit` | — |  |  |  |  |  |  |  |  |  |
| `time_unit` | — |  |  |  |  |  |  |  |  |  |
| `temperature_unit` | — |  |  |  |  |  |  |  |  |  |
| `_pad` | — |  |  |  |  |  |  |  |  |  |

### AnimData (`AnimData` / Convert `AnimData`)

Object/Key/… adt. Actions typed; drivers sidecar BLEND_drivers.

DNA members in `DNA_anim_types.h`: **19**. Arris Convert `AnimData`: **yes**.

| DNA member | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `action` | read |  |  |  |  |  |  |  |  |  |
| `slot_handle` | — |  |  |  |  |  |  |  |  |  |
| `last_slot_identifier` | — |  |  |  |  |  |  |  |  |  |
| `_pad0` | — |  |  |  |  |  |  |  |  |  |
| `tmpact` | — |  |  |  |  |  |  |  |  |  |
| `tmp_slot_handle` | — |  |  |  |  |  |  |  |  |  |
| `tmp_last_slot_identifier` | — |  |  |  |  |  |  |  |  |  |
| `_pad1` | — |  |  |  |  |  |  |  |  |  |
| `nla_tracks` | read |  |  |  |  |  |  |  |  |  |
| `act_track` | — |  |  |  |  |  |  |  |  |  |
| `actstrip` | — |  |  |  |  |  |  |  |  |  |
| `drivers` | read |  |  |  |  |  |  |  |  |  |
| `overrides` | — |  |  |  |  |  |  |  |  |  |
| `driver_array` | — |  |  |  |  |  |  |  |  |  |
| `flag` | — |  |  |  |  |  |  |  |  |  |
| `act_blendmode` | — |  |  |  |  |  |  |  |  |  |
| `act_extendmode` | — |  |  |  |  |  |  |  |  |  |
| `act_influence` | — |  |  |  |  |  |  |  |  |  |
| `_pad2` | — |  |  |  |  |  |  |  |  |  |

### bAction (`bAction` / Convert `bAction`)

RNA `bpy.types.Action`. mTicksPerSecond = DNA FPS when Present; ABI 0 is unspecified.

DNA members in `DNA_action_types.h`: **18**. Arris Convert `bAction`: **yes**.

| DNA member | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `id_type` | — |  |  |  |  |  |  |  |  |  |
| `id` | read |  |  |  |  |  |  |  |  |  |
| `layer_array_num` | — |  |  |  |  |  |  |  |  |  |
| `layer_active_index` | — |  |  |  |  |  |  |  |  |  |
| `slot_array_num` | — |  |  |  |  |  |  |  |  |  |
| `last_slot_handle` | — |  |  |  |  |  |  |  |  |  |
| `strip_keyframe_data_array_num` | — |  |  |  |  |  |  |  |  |  |
| `_pad0` | — |  |  |  |  |  |  |  |  |  |
| `curves` | read |  |  |  |  |  |  |  |  |  |
| `groups` | — |  |  |  |  |  |  |  |  |  |
| `markers` | — |  |  |  |  |  |  |  |  |  |
| `flag` | — |  |  |  |  |  |  |  |  |  |
| `active_marker` | — |  |  |  |  |  |  |  |  |  |
| `idroot` | — |  |  |  |  |  |  |  |  |  |
| `_pad1` | — |  |  |  |  |  |  |  |  |  |
| `frame_start` | — |  |  |  |  |  |  |  |  |  |
| `preview` | — |  |  |  |  |  |  |  |  |  |
| `const` | — |  |  |  |  |  |  |  |  |  |

### bNodeTree (`bNodeTree` / Convert `bNodeTree`)

RNA `bpy.types.NodeTree`. Sidecar network; HostEval. Not typed children.

DNA members in `DNA_node_types.h`: **29**. Arris Convert `bNodeTree`: **yes**.

| DNA member | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `id_type` | — |  |  |  |  |  |  |  |  |  |
| `id` | read |  |  |  |  |  |  |  |  |  |
| `owner_id` | — |  |  |  |  |  |  |  |  |  |
| `typeinfo` | — |  |  |  |  |  |  |  |  |  |
| `idname` | — |  |  |  |  |  |  |  |  |  |
| `description` | — |  |  |  |  |  |  |  |  |  |
| `view_center` | — |  |  |  |  |  |  |  |  |  |
| `view_width` | — |  |  |  |  |  |  |  |  |  |
| `next_node_identifier_seed` | — |  |  |  |  |  |  |  |  |  |
| `nodes` | read |  |  |  |  |  |  |  |  |  |
| `links` | read |  |  |  |  |  |  |  |  |  |
| `type` | — |  |  |  |  |  |  |  |  |  |
| `cur_index` | — |  |  |  |  |  |  |  |  |  |
| `flag` | — |  |  |  |  |  |  |  |  |  |
| `chunksize` | — |  |  |  |  |  |  |  |  |  |
| `execution_mode` | — |  |  |  |  |  |  |  |  |  |
| `precision` | — |  |  |  |  |  |  |  |  |  |
| `color_tag` | — |  |  |  |  |  |  |  |  |  |
| `default_group_node_width` | — |  |  |  |  |  |  |  |  |  |
| `viewer_border` | — |  |  |  |  |  |  |  |  |  |
| `inputs_legacy` | — |  |  |  |  |  |  |  |  |  |
| `outputs_legacy` | — |  |  |  |  |  |  |  |  |  |
| `tree_interface` | — |  |  |  |  |  |  |  |  |  |
| `active_viewer_key` | — |  |  |  |  |  |  |  |  |  |
| `nested_node_refs_num` | — |  |  |  |  |  |  |  |  |  |
| `nested_node_refs` | — |  |  |  |  |  |  |  |  |  |
| `runtime` | — |  |  |  |  |  |  |  |  |  |
| `const` | — |  |  |  |  |  |  |  |  |  |
| `r_tree` | — |  |  |  |  |  |  |  |  |  |

### bNode (`bNode` / Convert `bNode`)

idname/type/custom1/flag/storage. Hair component from custom1.

DNA members in `DNA_node_types.h`: **25**. Arris Convert `bNode`: **yes**.

| DNA member | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `outputs` | read |  |  |  |  |  |  |  |  |  |
| `name` | — |  |  |  |  |  |  |  |  |  |
| `identifier` | — |  |  |  |  |  |  |  |  |  |
| `flag` | read |  |  |  |  |  |  |  |  |  |
| `idname` | — |  |  |  |  |  |  |  |  |  |
| `typeinfo` | — |  |  |  |  |  |  |  |  |  |
| `type_legacy` | read |  |  |  |  |  |  |  |  |  |
| `ui_order` | — |  |  |  |  |  |  |  |  |  |
| `custom1` | read |  |  |  |  |  |  |  |  |  |
| `custom3` | — |  |  |  |  |  |  |  |  |  |
| `warning_propagation` | — |  |  |  |  |  |  |  |  |  |
| `_pad` | — |  |  |  |  |  |  |  |  |  |
| `storage` | read |  |  |  |  |  |  |  |  |  |
| `prop` | — |  |  |  |  |  |  |  |  |  |
| `system_properties` | — |  |  |  |  |  |  |  |  |  |
| `location` | — |  |  |  |  |  |  |  |  |  |
| `width` | — |  |  |  |  |  |  |  |  |  |
| `locx_legacy` | — |  |  |  |  |  |  |  |  |  |
| `offsetx_legacy` | — |  |  |  |  |  |  |  |  |  |
| `label` | — |  |  |  |  |  |  |  |  |  |
| `color` | — |  |  |  |  |  |  |  |  |  |
| `num_panel_states` | — |  |  |  |  |  |  |  |  |  |
| `panel_states_array` | — |  |  |  |  |  |  |  |  |  |
| `runtime` | — |  |  |  |  |  |  |  |  |  |
| `const` | — |  |  |  |  |  |  |  |  |  |

### Collection (`Collection` / Convert `Collection`)

hide_render, children, objects. 0al16 tree + renderable inventory.

DNA members in `DNA_collection_types.h`: **20**. Arris Convert `Collection`: **yes**.

| DNA member | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `id_type` | — |  |  |  |  |  |  |  |  |  |
| `id` | read |  |  |  |  |  |  |  |  |  |
| `owner_id` | — |  |  |  |  |  |  |  |  |  |
| `gobject` | read |  |  |  |  |  |  |  |  |  |
| `children` | read |  |  |  |  |  |  |  |  |  |
| `_pad0` | — |  |  |  |  |  |  |  |  |  |
| `active_exporter_index` | — |  |  |  |  |  |  |  |  |  |
| `exporters` | — |  |  |  |  |  |  |  |  |  |
| `importer` | — |  |  |  |  |  |  |  |  |  |
| `layer` | — |  |  |  |  |  |  |  |  |  |
| `instance_offset` | read |  |  |  |  |  |  |  |  |  |
| `flag` | read |  |  |  |  |  |  |  |  |  |
| `color_tag` | — |  |  |  |  |  |  |  |  |  |
| `_pad1` | — |  |  |  |  |  |  |  |  |  |
| `lineart_usage` | — |  |  |  |  |  |  |  |  |  |
| `lineart_flags` | — |  |  |  |  |  |  |  |  |  |
| `lineart_intersection_mask` | — |  |  |  |  |  |  |  |  |  |
| `lineart_intersection_priority` | — |  |  |  |  |  |  |  |  |  |
| `view_layer` | — |  |  |  |  |  |  |  |  |  |
| `runtime` | — |  |  |  |  |  |  |  |  |  |

### Image (`Image` / Convert `Image`)

filepath + packedfile. Linked-lib // rematerialize.

DNA members in `DNA_image_types.h`: **32**. Arris Convert `Image`: **yes**.

| DNA member | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `id_type` | — |  |  |  |  |  |  |  |  |  |
| `id` | read |  |  |  |  |  |  |  |  |  |
| `filepath` | read |  |  |  |  |  |  |  |  |  |
| `anims` | — |  |  |  |  |  |  |  |  |  |
| `renderslots` | — |  |  |  |  |  |  |  |  |  |
| `render_slot` | — |  |  |  |  |  |  |  |  |  |
| `flag` | read |  |  |  |  |  |  |  |  |  |
| `source` | read |  |  |  |  |  |  |  |  |  |
| `type` | read |  |  |  |  |  |  |  |  |  |
| `lastframe` | read |  |  |  |  |  |  |  |  |  |
| `seam_margin` | — |  |  |  |  |  |  |  |  |  |
| `_pad2` | — |  |  |  |  |  |  |  |  |  |
| `packedfile` | read |  |  |  |  |  |  |  |  |  |
| `packedfiles` | read |  |  |  |  |  |  |  |  |  |
| `autosave_packedfiles` | — |  |  |  |  |  |  |  |  |  |
| `_pad3` | — |  |  |  |  |  |  |  |  |  |
| `gen_x` | read |  |  |  |  |  |  |  |  |  |
| `gen_y` | read |  |  |  |  |  |  |  |  |  |
| `gen_type` | read |  |  |  |  |  |  |  |  |  |
| `gen_flag` | — |  |  |  |  |  |  |  |  |  |
| `gen_depth` | — |  |  |  |  |  |  |  |  |  |
| `gen_color` | — |  |  |  |  |  |  |  |  |  |
| `aspx` | — |  |  |  |  |  |  |  |  |  |
| `colorspace_settings` | — |  |  |  |  |  |  |  |  |  |
| `alpha_mode` | — |  |  |  |  |  |  |  |  |  |
| `_pad` | — |  |  |  |  |  |  |  |  |  |
| `eye` | — |  |  |  |  |  |  |  |  |  |
| `views_format` | — |  |  |  |  |  |  |  |  |  |
| `active_tile_index` | — |  |  |  |  |  |  |  |  |  |
| `tiles` | — |  |  |  |  |  |  |  |  |  |
| `views` | — |  |  |  |  |  |  |  |  |  |
| `runtime` | — |  |  |  |  |  |  |  |  |  |

### CacheFile (`CacheFile` / Convert `CacheFile`)

Alembic/USD cache paths for MeshSeq.

DNA members in `DNA_cachefile_types.h`: **22**. Arris Convert `CacheFile`: **yes**.

| DNA member | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `id_type` | — |  |  |  |  |  |  |  |  |  |
| `id` | read |  |  |  |  |  |  |  |  |  |
| `object_paths` | — |  |  |  |  |  |  |  |  |  |
| `layers` | — |  |  |  |  |  |  |  |  |  |
| `filepath` | — |  |  |  |  |  |  |  |  |  |
| `is_sequence` | — |  |  |  |  |  |  |  |  |  |
| `forward_axis` | — |  |  |  |  |  |  |  |  |  |
| `up_axis` | — |  |  |  |  |  |  |  |  |  |
| `override_frame` | read |  |  |  |  |  |  |  |  |  |
| `scale` | — |  |  |  |  |  |  |  |  |  |
| `frame` | read |  |  |  |  |  |  |  |  |  |
| `frame_offset` | read |  |  |  |  |  |  |  |  |  |
| `flag` | — |  |  |  |  |  |  |  |  |  |
| `type` | read |  |  |  |  |  |  |  |  |  |
| `_pad1` | — |  |  |  |  |  |  |  |  |  |
| `active_layer` | — |  |  |  |  |  |  |  |  |  |
| `_pad2` | — |  |  |  |  |  |  |  |  |  |
| `velocity_unit` | — |  |  |  |  |  |  |  |  |  |
| `velocity_name` | — |  |  |  |  |  |  |  |  |  |
| `_pad3` | — |  |  |  |  |  |  |  |  |  |
| `handle_filepath` | — |  |  |  |  |  |  |  |  |  |
| `handle_readers` | — |  |  |  |  |  |  |  |  |  |

### PointCache (`PointCache` / Convert `PointCache`)

particles .bphys path Presence; Assimp does not decode.

DNA members in `DNA_pointcache_types.h`: **21**. Arris Convert `PointCache`: **yes**.

| DNA member | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `flag` | read |  |  |  |  |  |  |  |  |  |
| `step` | read |  |  |  |  |  |  |  |  |  |
| `simframe` | read |  |  |  |  |  |  |  |  |  |
| `startframe` | read |  |  |  |  |  |  |  |  |  |
| `endframe` | read |  |  |  |  |  |  |  |  |  |
| `editframe` | — |  |  |  |  |  |  |  |  |  |
| `last_exact` | read |  |  |  |  |  |  |  |  |  |
| `last_valid` | read |  |  |  |  |  |  |  |  |  |
| `_pad` | — |  |  |  |  |  |  |  |  |  |
| `totpoint` | read |  |  |  |  |  |  |  |  |  |
| `index` | read |  |  |  |  |  |  |  |  |  |
| `compression` | read |  |  |  |  |  |  |  |  |  |
| `_pad0` | — |  |  |  |  |  |  |  |  |  |
| `name` | read |  |  |  |  |  |  |  |  |  |
| `prev_name` | read |  |  |  |  |  |  |  |  |  |
| `info` | read |  |  |  |  |  |  |  |  |  |
| `path` | read |  |  |  |  |  |  |  |  |  |
| `cached_frames` | read |  |  |  |  |  |  |  |  |  |
| `cached_frames_len` | read |  |  |  |  |  |  |  |  |  |
| `_pad1` | — |  |  |  |  |  |  |  |  |  |
| `mem_cache` | — |  |  |  |  |  |  |  |  |  |

**Emit (2026-12-07, PointCache remainder 2026-12-24):** `settings.pointCaches[]` on Smoke/Fluid domain nodes and `BLEND_physics_rigidbody.world.pointCache` (RigidBodyWorld) use the same keys. `settings.pointCache` on `BLEND_physics_softbody`/`_cloth`/`_particles`: `flag` (+`baked`/`outdated`/`simulationValid`/`baking`/`diskCache`/`framesSkipped`/`external`/`readInfo`/`ignoreLibpath`), `simframe`, `lastExact`, `lastValid`, `startframe`, `endframe`, `step`, `totpoint`, `index`, `compression`, `name`, `path`(+`pathBlendRelative`, only if non-empty), `cachedFramesLen`, `cachedFrames[]` when the DNA pointer resolves, `prevName`, `info`. `editframe` stays unread (runtime). DNA has no checksum member. In-blend `mem_cache` frames are emitted as `pointCache.memCache.frames[]` (+`timing{fps,fpsBase,frameStart,frameEnd}`); raw arrays are `aiPhysicsSidecar::mBuffers`, referenced by index (`buffers{location,velocity,rotation,...}`, `extra[].buffer`).
**Host usage:** never play a cache with `outdated`; `diskCache` true: `path` is empty in the file, Blender derives `blendcache_<name>/<name>_<frame>_<index>.bphys` from `name`+`index` at runtime, so the Host builds it relative to the blend; `diskCache` false and `cachedFramesLen > 0`: frames are inside the blend. Assimp never decodes (user order: Assimp does not bake/evaluate).

### ClothSimSettings (`ClothSimSettings` / Convert `ClothSimSettings`)

physics sidecar.

DNA members in `DNA_cloth_types.h`: **68**. Arris Convert `ClothSimSettings`: **yes**.

| DNA member | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `mingoal` | — |  |  |  |  |  |  |  |  |  |
| `Cdis` | — |  |  |  |  |  |  |  |  |  |
| `Cvi` | — |  |  |  |  |  |  |  |  |  |
| `gravity` | — |  |  |  |  |  |  |  |  |  |
| `dt` | — |  |  |  |  |  |  |  |  |  |
| `mass` | read |  |  |  |  |  |  |  |  |  |
| `structural` | — |  |  |  |  |  |  |  |  |  |
| `shear` | read |  |  |  |  |  |  |  |  |  |
| `bending` | read |  |  |  |  |  |  |  |  |  |
| `max_bend` | — |  |  |  |  |  |  |  |  |  |
| `max_struct` | — |  |  |  |  |  |  |  |  |  |
| `max_shear` | — |  |  |  |  |  |  |  |  |  |
| `max_sewing` | — |  |  |  |  |  |  |  |  |  |
| `avg_spring_len` | — |  |  |  |  |  |  |  |  |  |
| `timescale` | — |  |  |  |  |  |  |  |  |  |
| `time_scale` | — |  |  |  |  |  |  |  |  |  |
| `maxgoal` | — |  |  |  |  |  |  |  |  |  |
| `eff_force_scale` | — |  |  |  |  |  |  |  |  |  |
| `eff_wind_scale` | — |  |  |  |  |  |  |  |  |  |
| `sim_time_old` | — |  |  |  |  |  |  |  |  |  |
| `defgoal` | — |  |  |  |  |  |  |  |  |  |
| `goalspring` | read |  |  |  |  |  |  |  |  |  |
| `goalfrict` | read |  |  |  |  |  |  |  |  |  |
| `velocity_smooth` | — |  |  |  |  |  |  |  |  |  |
| `density_target` | — |  |  |  |  |  |  |  |  |  |
| `density_strength` | — |  |  |  |  |  |  |  |  |  |
| `collider_friction` | — |  |  |  |  |  |  |  |  |  |
| `vel_damping` | — |  |  |  |  |  |  |  |  |  |
| `shrink_min` | — |  |  |  |  |  |  |  |  |  |
| `shrink_max` | — |  |  |  |  |  |  |  |  |  |
| `uniform_pressure_force` | — |  |  |  |  |  |  |  |  |  |
| `target_volume` | — |  |  |  |  |  |  |  |  |  |
| `pressure_factor` | — |  |  |  |  |  |  |  |  |  |
| `fluid_density` | — |  |  |  |  |  |  |  |  |  |
| `vgroup_pressure` | — |  |  |  |  |  |  |  |  |  |
| `_pad7` | — |  |  |  |  |  |  |  |  |  |
| `bending_damping` | — |  |  |  |  |  |  |  |  |  |
| `voxel_cell_size` | — |  |  |  |  |  |  |  |  |  |
| `stepsPerFrame` | read |  |  |  |  |  |  |  |  |  |
| `flags` | — |  |  |  |  |  |  |  |  |  |
| `preroll` | — |  |  |  |  |  |  |  |  |  |
| `maxspringlen` | — |  |  |  |  |  |  |  |  |  |
| `solver_type` | — |  |  |  |  |  |  |  |  |  |
| `vgroup_bend` | — |  |  |  |  |  |  |  |  |  |
| `vgroup_mass` | — |  |  |  |  |  |  |  |  |  |
| `vgroup_struct` | — |  |  |  |  |  |  |  |  |  |
| `vgroup_shrink` | — |  |  |  |  |  |  |  |  |  |
| `shapekey_rest` | — |  |  |  |  |  |  |  |  |  |
| `presets` | — |  |  |  |  |  |  |  |  |  |
| `reset` | — |  |  |  |  |  |  |  |  |  |
| `bending_model` | — |  |  |  |  |  |  |  |  |  |
| `vgroup_shear` | — |  |  |  |  |  |  |  |  |  |
| `tension` | read |  |  |  |  |  |  |  |  |  |
| `compression` | — |  |  |  |  |  |  |  |  |  |
| `max_tension` | — |  |  |  |  |  |  |  |  |  |
| `max_compression` | — |  |  |  |  |  |  |  |  |  |
| `tension_damp` | — |  |  |  |  |  |  |  |  |  |
| `compression_damp` | — |  |  |  |  |  |  |  |  |  |
| `shear_damp` | — |  |  |  |  |  |  |  |  |  |
| `internal_spring_max_length` | — |  |  |  |  |  |  |  |  |  |
| `internal_spring_max_diversion` | — |  |  |  |  |  |  |  |  |  |
| `vgroup_intern` | — |  |  |  |  |  |  |  |  |  |
| `_pad1` | — |  |  |  |  |  |  |  |  |  |
| `internal_tension` | — |  |  |  |  |  |  |  |  |  |
| `internal_compression` | — |  |  |  |  |  |  |  |  |  |
| `max_internal_tension` | — |  |  |  |  |  |  |  |  |  |
| `max_internal_compression` | — |  |  |  |  |  |  |  |  |  |
| `_pad0` | — |  |  |  |  |  |  |  |  |  |

### RigidBodyOb (`RigidBodyOb` / Convert `RigidBodyOb`)

KHR rigid Presence.

DNA members in `DNA_rigidbody_types.h`: **17**. Arris Convert `RigidBodyOb`: **yes**.

| DNA member | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `type` | read |  |  |  |  |  |  |  |  |  |
| `shape` | read |  |  |  |  |  |  |  |  |  |
| `flag` | read |  |  |  |  |  |  |  |  |  |
| `col_groups` | read |  |  |  |  |  |  |  |  |  |
| `mesh_source` | — |  |  |  |  |  |  |  |  |  |
| `_pad` | — |  |  |  |  |  |  |  |  |  |
| `mass` | read |  |  |  |  |  |  |  |  |  |
| `friction` | read |  |  |  |  |  |  |  |  |  |
| `restitution` | read |  |  |  |  |  |  |  |  |  |
| `margin` | read |  |  |  |  |  |  |  |  |  |
| `lin_damping` | read |  |  |  |  |  |  |  |  |  |
| `ang_damping` | read |  |  |  |  |  |  |  |  |  |
| `lin_sleep_thresh` | — |  |  |  |  |  |  |  |  |  |
| `ang_sleep_thresh` | — |  |  |  |  |  |  |  |  |  |
| `orn` | — |  |  |  |  |  |  |  |  |  |
| `pos` | — |  |  |  |  |  |  |  |  |  |
| `_pad1` | — |  |  |  |  |  |  |  |  |  |

### PartDeflect (`PartDeflect` / Convert `PartDeflect`)

collision / force fields Object.pd.

DNA members in `DNA_object_force_types.h`: **43**. Arris Convert `PartDeflect`: **yes**.

| DNA member | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `flag` | read |  |  |  |  |  |  |  |  |  |
| `deflect` | read |  |  |  |  |  |  |  |  |  |
| `forcefield` | read |  |  |  |  |  |  |  |  |  |
| `falloff` | read |  |  |  |  |  |  |  |  |  |
| `shape` | read |  |  |  |  |  |  |  |  |  |
| `tex_mode` | — |  |  |  |  |  |  |  |  |  |
| `kink` | — |  |  |  |  |  |  |  |  |  |
| `zdir` | — |  |  |  |  |  |  |  |  |  |
| `f_strength` | read |  |  |  |  |  |  |  |  |  |
| `f_damp` | — |  |  |  |  |  |  |  |  |  |
| `f_flow` | — |  |  |  |  |  |  |  |  |  |
| `f_wind_factor` | — |  |  |  |  |  |  |  |  |  |
| `_pad0` | — |  |  |  |  |  |  |  |  |  |
| `f_size` | — |  |  |  |  |  |  |  |  |  |
| `f_power` | — |  |  |  |  |  |  |  |  |  |
| `maxdist` | — |  |  |  |  |  |  |  |  |  |
| `mindist` | — |  |  |  |  |  |  |  |  |  |
| `f_power_r` | — |  |  |  |  |  |  |  |  |  |
| `maxrad` | — |  |  |  |  |  |  |  |  |  |
| `minrad` | — |  |  |  |  |  |  |  |  |  |
| `pdef_damp` | read |  |  |  |  |  |  |  |  |  |
| `pdef_rdamp` | read |  |  |  |  |  |  |  |  |  |
| `pdef_perm` | read |  |  |  |  |  |  |  |  |  |
| `pdef_frict` | read |  |  |  |  |  |  |  |  |  |
| `pdef_rfrict` | read |  |  |  |  |  |  |  |  |  |
| `pdef_stickness` | read |  |  |  |  |  |  |  |  |  |
| `absorption` | — |  |  |  |  |  |  |  |  |  |
| `pdef_sbdamp` | read |  |  |  |  |  |  |  |  |  |
| `pdef_sbift` | read |  |  |  |  |  |  |  |  |  |
| `pdef_sboft` | read |  |  |  |  |  |  |  |  |  |
| `clump_fac` | — |  |  |  |  |  |  |  |  |  |
| `kink_freq` | — |  |  |  |  |  |  |  |  |  |
| `tex_nabla` | — |  |  |  |  |  |  |  |  |  |
| `f_noise` | — |  |  |  |  |  |  |  |  |  |
| `seed` | — |  |  |  |  |  |  |  |  |  |
| `drawvec1` | — |  |  |  |  |  |  |  |  |  |
| `drawvec2` | — |  |  |  |  |  |  |  |  |  |
| `drawvec_falloff_min` | — |  |  |  |  |  |  |  |  |  |
| `_pad1` | — |  |  |  |  |  |  |  |  |  |
| `drawvec_falloff_max` | — |  |  |  |  |  |  |  |  |  |
| `_pad2` | — |  |  |  |  |  |  |  |  |  |
| `pdef_cfrict` | read |  |  |  |  |  |  |  |  |  |
| `_pad` | — |  |  |  |  |  |  |  |  |  |

### SceneEEVEE (`SceneEEVEE` / Convert `SceneEEVEE`)

DNA not IDProp. BLEND_scene.eevee when SDNA Present.

DNA members in `DNA_scene_types.h`: **54**. Arris Convert `SceneEEVEE`: **yes**.

| DNA member | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `flag` | read |  |  |  |  |  |  |  |  |  |
| `gi_diffuse_bounces` | read |  |  |  |  |  |  |  |  |  |
| `gi_cubemap_resolution` | — |  |  |  |  |  |  |  |  |  |
| `gi_visibility_resolution` | — |  |  |  |  |  |  |  |  |  |
| `gi_glossy_clamp` | — |  |  |  |  |  |  |  |  |  |
| `gi_irradiance_pool_size` | — |  |  |  |  |  |  |  |  |  |
| `_pad0` | — |  |  |  |  |  |  |  |  |  |
| `taa_samples` | read |  |  |  |  |  |  |  |  |  |
| `taa_render_samples` | read |  |  |  |  |  |  |  |  |  |
| `volumetric_start` | read |  |  |  |  |  |  |  |  |  |
| `volumetric_end` | read |  |  |  |  |  |  |  |  |  |
| `volumetric_tile_size` | read |  |  |  |  |  |  |  |  |  |
| `volumetric_samples` | read |  |  |  |  |  |  |  |  |  |
| `volumetric_sample_distribution` | — |  |  |  |  |  |  |  |  |  |
| `volumetric_light_clamp` | — |  |  |  |  |  |  |  |  |  |
| `volumetric_shadow_samples` | — |  |  |  |  |  |  |  |  |  |
| `volumetric_ray_depth` | — |  |  |  |  |  |  |  |  |  |
| `gtao_distance` | — |  |  |  |  |  |  |  |  |  |
| `gtao_thickness` | — |  |  |  |  |  |  |  |  |  |
| `fast_gi_bias` | — |  |  |  |  |  |  |  |  |  |
| `fast_gi_resolution` | — |  |  |  |  |  |  |  |  |  |
| `fast_gi_step_count` | — |  |  |  |  |  |  |  |  |  |
| `fast_gi_ray_count` | — |  |  |  |  |  |  |  |  |  |
| `fast_gi_quality` | — |  |  |  |  |  |  |  |  |  |
| `fast_gi_distance` | — |  |  |  |  |  |  |  |  |  |
| `fast_gi_thickness_near` | — |  |  |  |  |  |  |  |  |  |
| `fast_gi_method` | — |  |  |  |  |  |  |  |  |  |
| `_pad1` | — |  |  |  |  |  |  |  |  |  |
| `bokeh_overblur` | — |  |  |  |  |  |  |  |  |  |
| `bokeh_max_size` | — |  |  |  |  |  |  |  |  |  |
| `bokeh_threshold` | — |  |  |  |  |  |  |  |  |  |
| `bokeh_neighbor_max` | — |  |  |  |  |  |  |  |  |  |
| `motion_blur_samples` | — |  |  |  |  |  |  |  |  |  |
| `motion_blur_max` | — |  |  |  |  |  |  |  |  |  |
| `motion_blur_steps` | — |  |  |  |  |  |  |  |  |  |
| `motion_blur_position_deprecated` | — |  |  |  |  |  |  |  |  |  |
| `motion_blur_shutter_deprecated` | — |  |  |  |  |  |  |  |  |  |
| `motion_blur_depth_scale` | — |  |  |  |  |  |  |  |  |  |
| `shadow_cube_size_deprecated` | — |  |  |  |  |  |  |  |  |  |
| `shadow_pool_size` | read |  |  |  |  |  |  |  |  |  |
| `shadow_ray_count` | — |  |  |  |  |  |  |  |  |  |
| `shadow_step_count` | — |  |  |  |  |  |  |  |  |  |
| `shadow_resolution_scale` | — |  |  |  |  |  |  |  |  |  |
| `clamp_surface_direct` | — |  |  |  |  |  |  |  |  |  |
| `clamp_surface_indirect` | — |  |  |  |  |  |  |  |  |  |
| `clamp_volume_direct` | — |  |  |  |  |  |  |  |  |  |
| `clamp_volume_indirect` | — |  |  |  |  |  |  |  |  |  |
| `direct_light_intensity` | — |  |  |  |  |  |  |  |  |  |
| `indirect_light_intensity` | — |  |  |  |  |  |  |  |  |  |
| `ray_tracing_method` | — |  |  |  |  |  |  |  |  |  |
| `overscan` | — |  |  |  |  |  |  |  |  |  |
| `light_threshold` | — |  |  |  |  |  |  |  |  |  |
| `time_limit` | — |  |  |  |  |  |  |  |  |  |
| `_pad2` | — |  |  |  |  |  |  |  |  |  |

### SceneHydra (`SceneHydra` / Convert `SceneHydra`)

BLEND_scene.hydra when SDNA Present.

DNA members in `DNA_scene_types.h`: **2**. Arris Convert `SceneHydra`: **yes**.

| DNA member | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `export_method` | read |  |  |  |  |  |  |  |  |  |
| `_pad0` | — |  |  |  |  |  |  |  |  |  |

### ColorManagedViewSettings (`ColorManagedViewSettings` / Convert `ColorManagedViewSettings`)

view_transform/look/exposure/gamma Presence.

DNA members in `DNA_color_types.h`: **9**. Arris Convert `ColorManagedViewSettings`: **yes**.

| DNA member | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `flag` | — |  |  |  |  |  |  |  |  |  |
| `_pad` | — |  |  |  |  |  |  |  |  |  |
| `look` | read |  |  |  |  |  |  |  |  |  |
| `view_transform` | read |  |  |  |  |  |  |  |  |  |
| `exposure` | read |  |  |  |  |  |  |  |  |  |
| `gamma` | read |  |  |  |  |  |  |  |  |  |
| `temperature` | — |  |  |  |  |  |  |  |  |  |
| `tint` | — |  |  |  |  |  |  |  |  |  |
| `_pad2` | — |  |  |  |  |  |  |  |  |  |

### CustomDataLayer (`CustomDataLayer` / Convert `CustomDataLayer`)

mesh sidecar layers inventory.

DNA members in `DNA_customdata_types.h`: **10**. Arris Convert `CustomDataLayer`: **yes**.

| DNA member | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `type` | read |  |  |  |  |  |  |  |  |  |
| `offset` | read |  |  |  |  |  |  |  |  |  |
| `flag` | read |  |  |  |  |  |  |  |  |  |
| `active` | read |  |  |  |  |  |  |  |  |  |
| `active_rnd` | read |  |  |  |  |  |  |  |  |  |
| `uid` | read |  |  |  |  |  |  |  |  |  |
| `name` | — |  |  |  |  |  |  |  |  |  |
| `_pad1` | — |  |  |  |  |  |  |  |  |  |
| `data` | read |  |  |  |  |  |  |  |  |  |
| `sharing_info` | — |  |  |  |  |  |  |  |  |  |

### IDProperty (`IDProperty` / Convert `IDProperty`)

engine whitelist dump only (cycles/eevee/hydra_storm/…). No addon junk.

DNA members in `DNA_ID.h`: **9**. Arris Convert `IDProperty`: **yes**.

| DNA member | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `type` | read |  |  |  |  |  |  |  |  |  |
| `subtype` | read |  |  |  |  |  |  |  |  |  |
| `flag` | — |  |  |  |  |  |  |  |  |  |
| `name` | — |  |  |  |  |  |  |  |  |  |
| `_pad0` | — |  |  |  |  |  |  |  |  |  |
| `data` | read |  |  |  |  |  |  |  |  |  |
| `len` | read |  |  |  |  |  |  |  |  |  |
| `totallen` | — |  |  |  |  |  |  |  |  |  |
| `ui_data` | — |  |  |  |  |  |  |  |  |  |

---

## 3. RNA aliases / versioning (not extra DNA members)

These RNA names are **not** extra SDNA fields. Arris emits RNA **after** Blender versioning when the DNA/IDProp key exists.

| RNA | DNA / IDProp | Arris | Notes | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|-----|--------------|-------|-------|---|---|---|---|---|---|---|---|---|
| `Light.use_shadow / cast_shadow` | Lamp.mode LA_SHADOW after versioning_280 + 402.39 cycles.cast_shadow overwrite | sidecar | 0al18; omit if mode unread |  |  |  |  |  |  |  |  |  |
| `Light.energy` | Lamp.energy; Cycles node Strength is NOT energy | typed+sidecar | DNA energy; Strength stays shader network |  |  |  |  |  |  |  |  |  |
| `Light.shadow_soft_size` | Lamp.radius (not legacy `soft`) | sidecar | 0al17; v269 omit if no radius SDNA |  |  |  |  |  |  |  |  |  |
| `Light.use_normalized` | mode LA_UNNORMALIZED inverted | sidecar | only with radius/exposure/unnormalized bit |  |  |  |  |  |  |  |  |  |
| `ParticleSettings.hair_length` | normfac * 4 | sidecar | only if hasNormfac |  |  |  |  |  |  |  |  |  |
| `ParticleSettings.kink_amplitude_clump` | kink_amp_clump | sidecar | SDNA name honesty |  |  |  |  |  |  |  |  |  |
| `ParticleSettings.kink_flat` | kink_flat | sidecar |  |  |  |  |  |  |  |  |  |  |
| `ParticleSettings.root_radius / tip_radius / radius_scale` | rad_root / rad_tip / rad_scale or cycles IDProp root_width/tip_width/radius_scale | sidecar | 0al13+0al20: omit if key absent (no 0.01 invent) |  |  |  |  |  |  |  |  |  |
| `ParticleSettings.use_close_tip` | shape_flag PART_SHAPE_CLOSE_TIP or cycles use_closetip | sidecar | true/false when key Present |  |  |  |  |  |  |  |  |  |
| `Scene.render.fps` | RenderData.frs_sec / frs_sec_base | sidecar+typed ticks | omit if unread; ABI ticks 0 is unspecified |  |  |  |  |  |  |  |  |  |
| `Scene.unit_settings.scale_length` | UnitSettings.scale_length | sidecar metersPerUnit | omit if unread (not invent 1) |  |  |  |  |  |  |  |  |  |
| `Object.hide_render` | restrictflag / visibility_flag OB_HIDE_RENDER | typed meta | 0al15 |  |  |  |  |  |  |  |  |  |
| `Object.visible_camera / …` | visibility_flag OB_HIDE_* | typed meta | 0al15 |  |  |  |  |  |  |  |  |  |
| `Collection.hide_render` | Collection flag | sidecar | 0al16 inventory; Host cull = object hideRender only |  |  |  |  |  |  |  |  |  |
| `cycles_curves.shape / subdivisions` | Scene.id.properties["cycles_curves"] keys | sidecar | 0al20 omit if key absent (not ribbons/2) |  |  |  |  |  |  |  |  |  |
| `ShaderNodeBsdfHair.component` | bNode.custom1 | sidecar | 0=Reflection 1=Transmission |  |  |  |  |  |  |  |  |  |
| `ShaderNodeBsdfGlossy.distribution` | bNode.custom1 | sidecar | BECKMANN/GGX/ASHIKHMIN_SHIRLEY/MULTI_GGX; SHARP=1 keeps custom1, omits name |  |  |  |  |  |  |  |  |  |
| `Shader RNA on custom1/custom2` | bNode.custom1 / custom2 | sidecar | emit DNA keys + RNA name when Present; omit name for unknown enum |  |  |  |  |  |  |  |  |  |
| `Glossy/Glass Roughness RNA` | DNA roughness then versioning_280 sqrt | sidecar | no Host sqrt invent |  |  |  |  |  |  |  |  |  |
| `Mix.blend_type` | bNode.custom1 / NodeShaderMix.blend_type | sidecar | omit if unread |  |  |  |  |  |  |  |  |  |

---

## 4. Modifiers (`ModifierData.type` / RNA `bpy.types.Modifier`)

All modifiers with a readable DNA name get an empty typed `Modifier:<name>` marker (inventory).
Specialized Convert fills extra sidecar/typed. Generic = marker + DNA type name only.

| # | eModifierType | Arris | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|---|---------------|-------|---|---|---|---|---|---|---|---|---|
| 0 | `None` | marker (generic hull) |  |  |  |  |  |  |  |  |  |
| 1 | `Subsurf` | marker; Assimp does not expand. armatureInput `kind:emitted_mesh` + `topologySource:aiMesh`; Host Subsurf reads `aiMesh` + `faceSmooth`/`cornerEdge`/`loopEdgeCrease`; `uv_smooth`/`quality`/`boundary_smooth` when in SDNA |  |  |  |  |  |  |  |  |  |
| 2 | `Lattice` | marker (generic hull) |  |  |  |  |  |  |  |  |  |
| 3 | `Curve` | sidecar curveObject + marker |  |  |  |  |  |  |  |  |  |
| 4 | `Build` | marker (generic hull) |  |  |  |  |  |  |  |  |  |
| 5 | `Mirror` | partial apply + marker |  |  |  |  |  |  |  |  |  |
| 6 | `Decimate` | marker (generic hull) |  |  |  |  |  |  |  |  |  |
| 7 | `Wave` | marker (generic hull) |  |  |  |  |  |  |  |  |  |
| 8 | `Armature` | typed skin + marker |  |  |  |  |  |  |  |  |  |
| 9 | `Hook` | marker (generic hull) |  |  |  |  |  |  |  |  |  |
| 10 | `Softbody` | SoftBody sidecar if Present |  |  |  |  |  |  |  |  |  |
| 11 | `Boolean` | marker (generic hull) |  |  |  |  |  |  |  |  |  |
| 12 | `Array` | marker (generic hull) |  |  |  |  |  |  |  |  |  |
| 13 | `EdgeSplit` | marker (generic hull) |  |  |  |  |  |  |  |  |  |
| 14 | `Displace` | marker (generic hull) |  |  |  |  |  |  |  |  |  |
| 15 | `UVProject` | marker (generic hull) |  |  |  |  |  |  |  |  |  |
| 16 | `Smooth` | marker (generic hull) |  |  |  |  |  |  |  |  |  |
| 17 | `Cast` | marker (generic hull) |  |  |  |  |  |  |  |  |  |
| 18 | `MeshDeform` | marker (generic hull) |  |  |  |  |  |  |  |  |  |
| 19 | `ParticleSystem` | ParticleSystem: marker (not a deformer apply) |  |  |  |  |  |  |  |  |  |
| 20 | `ParticleInstance` | marker (generic hull) |  |  |  |  |  |  |  |  |  |
| 21 | `Explode` | marker (generic hull) |  |  |  |  |  |  |  |  |  |
| 22 | `Cloth` | physics sidecar + marker |  |  |  |  |  |  |  |  |  |
| 23 | `Collision` | physics sidecar + marker |  |  |  |  |  |  |  |  |  |
| 24 | `Bevel` | marker (generic hull) |  |  |  |  |  |  |  |  |  |
| 25 | `Shrinkwrap` | marker (generic hull) |  |  |  |  |  |  |  |  |  |
| 26 | `Fluidsim` | Elbeem sidecar + marker |  |  |  |  |  |  |  |  |  |
| 27 | `Mask` | marker (generic hull) |  |  |  |  |  |  |  |  |  |
| 28 | `SimpleDeform` | marker (generic hull) |  |  |  |  |  |  |  |  |  |
| 29 | `Multires` | marker (generic hull) |  |  |  |  |  |  |  |  |  |
| 30 | `Surface` | marker (generic hull) |  |  |  |  |  |  |  |  |  |
| 31 | `Smoke` | legacy smoke sidecar + marker |  |  |  |  |  |  |  |  |  |
| 32 | `ShapeKey` | marker (generic hull) |  |  |  |  |  |  |  |  |  |
| 33 | `Solidify` | sidecar + marker |  |  |  |  |  |  |  |  |  |
| 34 | `Screw` | marker (generic hull) |  |  |  |  |  |  |  |  |  |
| 35 | `Warp` | marker (generic hull) |  |  |  |  |  |  |  |  |  |
| 36 | `WeightVGEdit` | marker (generic hull) |  |  |  |  |  |  |  |  |  |
| 37 | `WeightVGMix` | marker (generic hull) |  |  |  |  |  |  |  |  |  |
| 38 | `WeightVGProximity` | marker (generic hull) |  |  |  |  |  |  |  |  |  |
| 39 | `Ocean` | sidecar + marker |  |  |  |  |  |  |  |  |  |
| 40 | `DynamicPaint` | sidecar + marker |  |  |  |  |  |  |  |  |  |
| 41 | `Remesh` | marker (generic hull) |  |  |  |  |  |  |  |  |  |
| 42 | `Skin` | marker (generic hull) |  |  |  |  |  |  |  |  |  |
| 43 | `LaplacianSmooth` | marker (generic hull) |  |  |  |  |  |  |  |  |  |
| 44 | `Triangulate` | marker (generic hull) |  |  |  |  |  |  |  |  |  |
| 45 | `UVWarp` | marker (generic hull) |  |  |  |  |  |  |  |  |  |
| 46 | `MeshCache` | mesh_cache sidecar; no MDD decode |  |  |  |  |  |  |  |  |  |
| 47 | `LaplacianDeform` | marker (generic hull) |  |  |  |  |  |  |  |  |  |
| 48 | `Wireframe` | marker (generic hull) |  |  |  |  |  |  |  |  |  |
| 49 | `DataTransfer` | marker (generic hull) |  |  |  |  |  |  |  |  |  |
| 50 | `NormalEdit` | marker (generic hull) |  |  |  |  |  |  |  |  |  |
| 51 | `CorrectiveSmooth` | marker (generic hull) |  |  |  |  |  |  |  |  |  |
| 52 | `MeshSequenceCache` | mesh_cache Alembic path |  |  |  |  |  |  |  |  |  |
| 53 | `SurfaceDeform` | marker (generic hull) |  |  |  |  |  |  |  |  |  |
| 54 | `WeightedNormal` | marker (generic hull) |  |  |  |  |  |  |  |  |  |
| 55 | `Weld` | marker (generic hull) |  |  |  |  |  |  |  |  |  |
| 56 | `Fluid` | manta sidecar + marker |  |  |  |  |  |  |  |  |  |
| 57 | `Nodes` | GN IDProp sidecar + marker |  |  |  |  |  |  |  |  |  |
| 58 | `MeshToVolume` | marker (generic hull) |  |  |  |  |  |  |  |  |  |
| 59 | `VolumeDisplace` | marker (generic hull) |  |  |  |  |  |  |  |  |  |
| 60 | `VolumeToMesh` | marker (generic hull) |  |  |  |  |  |  |  |  |  |
| 61 | `GreasePencilOpacity` | marker (generic hull) |  |  |  |  |  |  |  |  |  |
| 62 | `GreasePencilSubdiv` | marker (generic hull) |  |  |  |  |  |  |  |  |  |
| 63 | `GreasePencilColor` | marker (generic hull) |  |  |  |  |  |  |  |  |  |
| 64 | `GreasePencilTint` | marker (generic hull) |  |  |  |  |  |  |  |  |  |
| 65 | `GreasePencilSmooth` | marker (generic hull) |  |  |  |  |  |  |  |  |  |
| 66 | `GreasePencilOffset` | marker (generic hull) |  |  |  |  |  |  |  |  |  |
| 67 | `GreasePencilNoise` | marker (generic hull) |  |  |  |  |  |  |  |  |  |
| 68 | `GreasePencilMirror` | marker (generic hull) |  |  |  |  |  |  |  |  |  |
| 69 | `GreasePencilThickness` | marker (generic hull) |  |  |  |  |  |  |  |  |  |
| 70 | `GreasePencilLattice` | marker (generic hull) |  |  |  |  |  |  |  |  |  |
| 71 | `GreasePencilDash` | marker (generic hull) |  |  |  |  |  |  |  |  |  |
| 72 | `GreasePencilMultiply` | marker (generic hull) |  |  |  |  |  |  |  |  |  |
| 73 | `GreasePencilLength` | marker (generic hull) |  |  |  |  |  |  |  |  |  |
| 74 | `GreasePencilWeightAngle` | marker (generic hull) |  |  |  |  |  |  |  |  |  |
| 75 | `GreasePencilArray` | marker (generic hull) |  |  |  |  |  |  |  |  |  |
| 76 | `GreasePencilWeightProximity` | marker (generic hull) |  |  |  |  |  |  |  |  |  |
| 77 | `GreasePencilHook` | marker (generic hull) |  |  |  |  |  |  |  |  |  |
| 78 | `GreasePencilLineart` | marker (generic hull) |  |  |  |  |  |  |  |  |  |
| 79 | `GreasePencilArmature` | marker (generic hull) |  |  |  |  |  |  |  |  |  |
| 80 | `GreasePencilTime` | marker (generic hull) |  |  |  |  |  |  |  |  |  |
| 81 | `GreasePencilEnvelope` | marker (generic hull) |  |  |  |  |  |  |  |  |  |
| 82 | `GreasePencilOutline` | marker (generic hull) |  |  |  |  |  |  |  |  |  |
| 83 | `GreasePencilShrinkwrap` | marker (generic hull) |  |  |  |  |  |  |  |  |  |
| 84 | `GreasePencilBuild` | marker (generic hull) |  |  |  |  |  |  |  |  |  |
| 85 | `GreasePencilSimplify` | marker (generic hull) |  |  |  |  |  |  |  |  |  |
| 86 | `GreasePencilTexture` | marker (generic hull) |  |  |  |  |  |  |  |  |  |

---

## 5. Engine IDProp groups (RNA `cycles` / add-ons)

Not DNA structs. Whitelist dump when the **group and child keys** are Present.

| Group | On | Arris | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|-------|----|-------|---|---|---|---|---|---|---|---|---|
| `cycles` | Scene, World, Light, Camera, Material, ParticleSettings, Object | sidecar dump keys only |  |  |  |  |  |  |  |  |  |
| `cycles_curves` | Scene | sidecar dump keys only |  |  |  |  |  |  |  |  |  |
| `cycles_visibility` | Object (legacy) | sidecar dump keys only |  |  |  |  |  |  |  |  |  |
| `cycles_custom` | whitelist | sidecar dump keys only |  |  |  |  |  |  |  |  |  |
| `eevee` | IDProp rare; **Scene.eevee is DNA** | sidecar dump keys only |  |  |  |  |  |  |  |  |  |
| `hydra_storm` | Storm addon IDProp | sidecar dump keys only |  |  |  |  |  |  |  |  |  |

Addon junk (blenderkit, SunPos, …) is not dumped.

---

## 6. All DNA structs by header (Convert yes/no)

1023 `struct` names parsed from `DNA_*_types.h` + `DNA_ID.h`. Nested/runtime types included.
Arris `Convert` = hull exists. Editor headers marked N/A.

### `DNA_action_types.h`

| DNA struct | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `bMotionPathVert` | no |  |  |  |  |  |  |  |  |  |
| `bMotionPath` | no |  |  |  |  |  |  |  |  |  |
| `bAnimVizSettings` | no |  |  |  |  |  |  |  |  |  |
| `bPoseChannelDrawData` | no |  |  |  |  |  |  |  |  |  |
| `bPoseChannel_BBoneSegmentBoundary` | no |  |  |  |  |  |  |  |  |  |
| `bPoseChannel_Runtime` | no |  |  |  |  |  |  |  |  |  |
| `bPoseChannel` | no |  |  |  |  |  |  |  |  |  |
| `bPose` | no |  |  |  |  |  |  |  |  |  |
| `bIKParam` | no |  |  |  |  |  |  |  |  |  |
| `bItasc` | no |  |  |  |  |  |  |  |  |  |
| `bActionGroup` | no |  |  |  |  |  |  |  |  |  |
| `bAction` | yes |  |  |  |  |  |  |  |  |  |
| `bDopeSheet` | no |  |  |  |  |  |  |  |  |  |
| `SpaceAction_Runtime` | no |  |  |  |  |  |  |  |  |  |
| `SpaceActionOverlays` | no |  |  |  |  |  |  |  |  |  |
| `SpaceAction` | no |  |  |  |  |  |  |  |  |  |
| `ActionLayer` | no |  |  |  |  |  |  |  |  |  |
| `ActionSlot` | no |  |  |  |  |  |  |  |  |  |
| `ActionStrip` | no |  |  |  |  |  |  |  |  |  |
| `ActionStripKeyframeData` | yes |  |  |  |  |  |  |  |  |  |
| `ActionChannelbag` | no |  |  |  |  |  |  |  |  |  |

### `DNA_anim_types.h`

| DNA struct | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `FModifier` | no |  |  |  |  |  |  |  |  |  |
| `FMod_Generator` | no |  |  |  |  |  |  |  |  |  |
| `FMod_FunctionGenerator` | no |  |  |  |  |  |  |  |  |  |
| `FCM_EnvelopeData` | no |  |  |  |  |  |  |  |  |  |
| `FMod_Envelope` | no |  |  |  |  |  |  |  |  |  |
| `FMod_Cycles` | no |  |  |  |  |  |  |  |  |  |
| `FMod_Limits` | no |  |  |  |  |  |  |  |  |  |
| `FMod_Noise` | no |  |  |  |  |  |  |  |  |  |
| `FMod_Stepped` | no |  |  |  |  |  |  |  |  |  |
| `FMod_Smooth` | no |  |  |  |  |  |  |  |  |  |
| `DriverTarget` | yes |  |  |  |  |  |  |  |  |  |
| `DriverVar` | yes |  |  |  |  |  |  |  |  |  |
| `ChannelDriver` | yes |  |  |  |  |  |  |  |  |  |
| `FPoint` | no |  |  |  |  |  |  |  |  |  |
| `FCurve` | yes |  |  |  |  |  |  |  |  |  |
| `NlaStrip` | yes |  |  |  |  |  |  |  |  |  |
| `NlaTrack` | yes |  |  |  |  |  |  |  |  |  |
| `KS_Path` | no |  |  |  |  |  |  |  |  |  |
| `KeyingSet` | no |  |  |  |  |  |  |  |  |  |
| `AnimOverride` | no |  |  |  |  |  |  |  |  |  |
| `AnimData` | yes |  |  |  |  |  |  |  |  |  |
| `IdAdtTemplate` | no |  |  |  |  |  |  |  |  |  |

### `DNA_armature_types.h`

| DNA struct | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `BoneColor` | no |  |  |  |  |  |  |  |  |  |
| `Bone_Runtime` | no |  |  |  |  |  |  |  |  |  |
| `Bone` | yes |  |  |  |  |  |  |  |  |  |
| `bArmature` | yes |  |  |  |  |  |  |  |  |  |
| `BoneCollection` | no |  |  |  |  |  |  |  |  |  |
| `BoneCollectionMember` | no |  |  |  |  |  |  |  |  |  |
| `BoneCollectionReference` | no |  |  |  |  |  |  |  |  |  |

### `DNA_asset_types.h`

| DNA struct | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `AssetTag` | no |  |  |  |  |  |  |  |  |  |
| `AssetMetaData` | yes |  |  |  |  |  |  |  |  |  |
| `AssetImportSettings` | no |  |  |  |  |  |  |  |  |  |
| `AssetLibraryReference` | no |  |  |  |  |  |  |  |  |  |
| `AssetWeakReference` | no |  |  |  |  |  |  |  |  |  |
| `AssetCatalogPathLink` | no |  |  |  |  |  |  |  |  |  |

### `DNA_attribute_types.h`

| DNA struct | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `AttributeArray` | no |  |  |  |  |  |  |  |  |  |
| `AttributeSingle` | no |  |  |  |  |  |  |  |  |  |
| `Attribute` | no |  |  |  |  |  |  |  |  |  |
| `AttributeStorage` | no |  |  |  |  |  |  |  |  |  |

### `DNA_boid_types.h`

| DNA struct | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `BoidRule` | no |  |  |  |  |  |  |  |  |  |
| `BoidRuleGoalAvoid` | no |  |  |  |  |  |  |  |  |  |
| `BoidRuleAvoidCollision` | no |  |  |  |  |  |  |  |  |  |
| `BoidRuleFollowLeader` | no |  |  |  |  |  |  |  |  |  |
| `BoidRuleAverageSpeed` | no |  |  |  |  |  |  |  |  |  |
| `BoidRuleFight` | no |  |  |  |  |  |  |  |  |  |
| `BoidData` | no |  |  |  |  |  |  |  |  |  |
| `BoidState` | no |  |  |  |  |  |  |  |  |  |
| `BoidSettings` | no |  |  |  |  |  |  |  |  |  |

### `DNA_brush_types.h`

| DNA struct | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `BrushGpencilSettings` | no |  |  |  |  |  |  |  |  |  |
| `BrushCurvesSculptSettings` | no |  |  |  |  |  |  |  |  |  |
| `Brush` | yes |  |  |  |  |  |  |  |  |  |
| `PaletteColor` | no |  |  |  |  |  |  |  |  |  |
| `Palette` | no |  |  |  |  |  |  |  |  |  |
| `PaintCurvePoint` | no |  |  |  |  |  |  |  |  |  |
| `PaintCurve` | no |  |  |  |  |  |  |  |  |  |

### `DNA_cachefile_types.h`

| DNA struct | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `CacheObjectPath` | no |  |  |  |  |  |  |  |  |  |
| `CacheFileLayer` | no |  |  |  |  |  |  |  |  |  |
| `CacheFile` | yes |  |  |  |  |  |  |  |  |  |

### `DNA_camera_types.h`

| DNA struct | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `CameraStereoSettings` | no |  |  |  |  |  |  |  |  |  |
| `CameraBGImage` | no |  |  |  |  |  |  |  |  |  |
| `CameraDOFSettings` | yes |  |  |  |  |  |  |  |  |  |
| `Camera_Runtime` | no |  |  |  |  |  |  |  |  |  |
| `Camera` | yes |  |  |  |  |  |  |  |  |  |

### `DNA_cloth_types.h`

| DNA struct | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `ClothSimSettings` | yes |  |  |  |  |  |  |  |  |  |
| `ClothCollSettings` | no |  |  |  |  |  |  |  |  |  |

### `DNA_collection_types.h`

| DNA struct | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `CollectionLightLinking` | no |  |  |  |  |  |  |  |  |  |
| `CollectionObject` | yes |  |  |  |  |  |  |  |  |  |
| `CollectionChild` | yes |  |  |  |  |  |  |  |  |  |
| `CollectionImport` | no |  |  |  |  |  |  |  |  |  |
| `CollectionExport` | no |  |  |  |  |  |  |  |  |  |
| `Collection` | yes |  |  |  |  |  |  |  |  |  |

### `DNA_color_types.h`

| DNA struct | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `CurveMapPoint` | no |  |  |  |  |  |  |  |  |  |
| `CurveMap` | no |  |  |  |  |  |  |  |  |  |
| `CurveMapping` | no |  |  |  |  |  |  |  |  |  |
| `Histogram` | no |  |  |  |  |  |  |  |  |  |
| `Scopes` | no |  |  |  |  |  |  |  |  |  |
| `ColorManagedViewSettings` | yes |  |  |  |  |  |  |  |  |  |
| `ColorManagedDisplaySettings` | no |  |  |  |  |  |  |  |  |  |
| `ColorManagedColorspaceSettings` | no |  |  |  |  |  |  |  |  |  |

### `DNA_colorband_types.h`

| DNA struct | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `CBData` | yes |  |  |  |  |  |  |  |  |  |
| `ColorBand` | yes |  |  |  |  |  |  |  |  |  |

### `DNA_constraint_types.h`

| DNA struct | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `bConstraint` | no |  |  |  |  |  |  |  |  |  |
| `bConstraintTarget` | no |  |  |  |  |  |  |  |  |  |
| `bKinematicConstraint` | no |  |  |  |  |  |  |  |  |  |
| `bSplineIKConstraint` | no |  |  |  |  |  |  |  |  |  |
| `bArmatureConstraint` | no |  |  |  |  |  |  |  |  |  |
| `bTrackToConstraint` | no |  |  |  |  |  |  |  |  |  |
| `bRotateLikeConstraint` | no |  |  |  |  |  |  |  |  |  |
| `bLocateLikeConstraint` | no |  |  |  |  |  |  |  |  |  |
| `bSizeLikeConstraint` | no |  |  |  |  |  |  |  |  |  |
| `bSameVolumeConstraint` | no |  |  |  |  |  |  |  |  |  |
| `bTransLikeConstraint` | no |  |  |  |  |  |  |  |  |  |
| `bMinMaxConstraint` | no |  |  |  |  |  |  |  |  |  |
| `bActionConstraint` | no |  |  |  |  |  |  |  |  |  |
| `bLockTrackConstraint` | no |  |  |  |  |  |  |  |  |  |
| `bDampTrackConstraint` | no |  |  |  |  |  |  |  |  |  |
| `bFollowPathConstraint` | no |  |  |  |  |  |  |  |  |  |
| `bStretchToConstraint` | no |  |  |  |  |  |  |  |  |  |
| `bRigidBodyJointConstraint` | no |  |  |  |  |  |  |  |  |  |
| `bClampToConstraint` | no |  |  |  |  |  |  |  |  |  |
| `bChildOfConstraint` | no |  |  |  |  |  |  |  |  |  |
| `bTransformConstraint` | no |  |  |  |  |  |  |  |  |  |
| `bPivotConstraint` | no |  |  |  |  |  |  |  |  |  |
| `bLocLimitConstraint` | no |  |  |  |  |  |  |  |  |  |
| `bRotLimitConstraint` | no |  |  |  |  |  |  |  |  |  |
| `bSizeLimitConstraint` | no |  |  |  |  |  |  |  |  |  |
| `bDistLimitConstraint` | no |  |  |  |  |  |  |  |  |  |
| `bShrinkwrapConstraint` | no |  |  |  |  |  |  |  |  |  |
| `bFollowTrackConstraint` | no |  |  |  |  |  |  |  |  |  |
| `bCameraSolverConstraint` | no |  |  |  |  |  |  |  |  |  |
| `bObjectSolverConstraint` | no |  |  |  |  |  |  |  |  |  |
| `bTransformCacheConstraint` | no |  |  |  |  |  |  |  |  |  |
| `bGeometryAttributeConstraint` | no |  |  |  |  |  |  |  |  |  |

### `DNA_curve_types.h`

| DNA struct | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `BevPoint` | no |  |  |  |  |  |  |  |  |  |
| `BevList` | no |  |  |  |  |  |  |  |  |  |
| `BezTriple` | yes |  |  |  |  |  |  |  |  |  |
| `BPoint` | no |  |  |  |  |  |  |  |  |  |
| `Nurb` | no |  |  |  |  |  |  |  |  |  |
| `CharInfo` | no |  |  |  |  |  |  |  |  |  |
| `TextBox` | no |  |  |  |  |  |  |  |  |  |
| `EditNurb` | no |  |  |  |  |  |  |  |  |  |
| `Curve` | no |  |  |  |  |  |  |  |  |  |

### `DNA_curveprofile_types.h`

| DNA struct | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `CurveProfilePoint` | no |  |  |  |  |  |  |  |  |  |
| `CurveProfile` | no |  |  |  |  |  |  |  |  |  |

### `DNA_curves_types.h`

| DNA struct | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `CurvesGeometry` | no |  |  |  |  |  |  |  |  |  |
| `Curves` | no |  |  |  |  |  |  |  |  |  |

### `DNA_customdata_types.h`

| DNA struct | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `CustomDataLayer` | yes |  |  |  |  |  |  |  |  |  |
| `CustomDataExternal` | no |  |  |  |  |  |  |  |  |  |
| `CustomData` | yes |  |  |  |  |  |  |  |  |  |
| `CustomData_MeshMasks` | no |  |  |  |  |  |  |  |  |  |

### `DNA_dynamicpaint_types.h`

| DNA struct | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `DynamicPaintSurface` | no |  |  |  |  |  |  |  |  |  |
| `DynamicPaintCanvasSettings` | no |  |  |  |  |  |  |  |  |  |
| `DynamicPaintBrushSettings` | no |  |  |  |  |  |  |  |  |  |

### `DNA_effect_types.h`

| DNA struct | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `Effect` | no |  |  |  |  |  |  |  |  |  |
| `BuildEff` | no |  |  |  |  |  |  |  |  |  |
| `Particle` | no |  |  |  |  |  |  |  |  |  |
| `PartEff` | no |  |  |  |  |  |  |  |  |  |
| `WaveEff` | no |  |  |  |  |  |  |  |  |  |

### `DNA_fileglobal_types.h`

| DNA struct | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `FileGlobal` | yes |  |  |  |  |  |  |  |  |  |

### `DNA_fluid_types.h`

| DNA struct | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `FluidDomainSettings` | yes |  |  |  |  |  |  |  |  |  |
| `FluidFlowSettings` | yes |  |  |  |  |  |  |  |  |  |
| `FluidEffectorSettings` | yes |  |  |  |  |  |  |  |  |  |

### `DNA_freestyle_types.h`

| DNA struct | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `FreestyleLineSet` | no |  |  |  |  |  |  |  |  |  |
| `FreestyleModuleConfig` | no |  |  |  |  |  |  |  |  |  |
| `FreestyleConfig` | no |  |  |  |  |  |  |  |  |  |

### `DNA_gpencil_legacy_types.h`

| DNA struct | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `bGPDspoint` | no |  |  |  |  |  |  |  |  |  |
| `bGPDtriangle` | no |  |  |  |  |  |  |  |  |  |
| `bGPDpalettecolor` | no |  |  |  |  |  |  |  |  |  |
| `bGPDpalette` | no |  |  |  |  |  |  |  |  |  |
| `bGPDcurve_point` | no |  |  |  |  |  |  |  |  |  |
| `bGPDcurve` | no |  |  |  |  |  |  |  |  |  |
| `bGPDstroke_Runtime` | no |  |  |  |  |  |  |  |  |  |
| `bGPDstroke` | no |  |  |  |  |  |  |  |  |  |
| `bGPDframe_Runtime` | no |  |  |  |  |  |  |  |  |  |
| `bGPDframe` | no |  |  |  |  |  |  |  |  |  |
| `bGPDlayer_Mask` | no |  |  |  |  |  |  |  |  |  |
| `bGPDlayer_Runtime` | no |  |  |  |  |  |  |  |  |  |
| `bGPDlayer` | no |  |  |  |  |  |  |  |  |  |
| `bGPdata_Runtime` | no |  |  |  |  |  |  |  |  |  |
| `bGPgrid` | no |  |  |  |  |  |  |  |  |  |
| `bGPdata` | no |  |  |  |  |  |  |  |  |  |

### `DNA_gpu_types.h`

| DNA struct | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `GPUDOFSettings` | N/A editor |  |  |  |  |  |  |  |  |  |

### `DNA_grease_pencil_modifier_types.h`

| DNA struct | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `GpencilModifierData` | no |  |  |  |  |  |  |  |  |  |
| `NoiseGpencilModifierData` | no |  |  |  |  |  |  |  |  |  |
| `SubdivGpencilModifierData` | no |  |  |  |  |  |  |  |  |  |
| `ThickGpencilModifierData` | no |  |  |  |  |  |  |  |  |  |
| `TimeGpencilModifierSegment` | no |  |  |  |  |  |  |  |  |  |
| `TimeGpencilModifierData` | no |  |  |  |  |  |  |  |  |  |
| `ColorGpencilModifierData` | no |  |  |  |  |  |  |  |  |  |
| `OpacityGpencilModifierData` | no |  |  |  |  |  |  |  |  |  |
| `OutlineGpencilModifierData` | no |  |  |  |  |  |  |  |  |  |
| `ArrayGpencilModifierData` | no |  |  |  |  |  |  |  |  |  |
| `BuildGpencilModifierData` | no |  |  |  |  |  |  |  |  |  |
| `LatticeGpencilModifierData` | no |  |  |  |  |  |  |  |  |  |
| `LengthGpencilModifierData` | no |  |  |  |  |  |  |  |  |  |
| `DashGpencilModifierSegment` | no |  |  |  |  |  |  |  |  |  |
| `DashGpencilModifierData` | no |  |  |  |  |  |  |  |  |  |
| `MirrorGpencilModifierData` | no |  |  |  |  |  |  |  |  |  |
| `HookGpencilModifierData` | no |  |  |  |  |  |  |  |  |  |
| `SimplifyGpencilModifierData` | no |  |  |  |  |  |  |  |  |  |
| `OffsetGpencilModifierData` | no |  |  |  |  |  |  |  |  |  |
| `SmoothGpencilModifierData` | no |  |  |  |  |  |  |  |  |  |
| `ArmatureGpencilModifierData` | no |  |  |  |  |  |  |  |  |  |
| `MultiplyGpencilModifierData` | no |  |  |  |  |  |  |  |  |  |
| `TintGpencilModifierData` | no |  |  |  |  |  |  |  |  |  |
| `TextureGpencilModifierData` | no |  |  |  |  |  |  |  |  |  |
| `WeightProxGpencilModifierData` | no |  |  |  |  |  |  |  |  |  |
| `WeightAngleGpencilModifierData` | no |  |  |  |  |  |  |  |  |  |
| `LineartGpencilModifierData` | no |  |  |  |  |  |  |  |  |  |
| `ShrinkwrapGpencilModifierData` | no |  |  |  |  |  |  |  |  |  |
| `EnvelopeGpencilModifierData` | no |  |  |  |  |  |  |  |  |  |

### `DNA_grease_pencil_types.h`

| DNA struct | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `GreasePencilDrawingBase` | no |  |  |  |  |  |  |  |  |  |
| `GreasePencilDrawing` | no |  |  |  |  |  |  |  |  |  |
| `GreasePencilDrawingReference` | no |  |  |  |  |  |  |  |  |  |
| `GreasePencilFrame` | no |  |  |  |  |  |  |  |  |  |
| `GreasePencilLayerFramesMapStorage` | no |  |  |  |  |  |  |  |  |  |
| `GreasePencilLayerMask` | no |  |  |  |  |  |  |  |  |  |
| `GreasePencilLayerTreeNode` | no |  |  |  |  |  |  |  |  |  |
| `GreasePencilLayer` | no |  |  |  |  |  |  |  |  |  |
| `GreasePencilLayerTreeGroup` | no |  |  |  |  |  |  |  |  |  |
| `GreasePencilOnionSkinningSettings` | no |  |  |  |  |  |  |  |  |  |
| `GreasePencil` | yes |  |  |  |  |  |  |  |  |  |

### `DNA_image_types.h`

| DNA struct | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `ImageUser` | no |  |  |  |  |  |  |  |  |  |
| `ImageAnim` | no |  |  |  |  |  |  |  |  |  |
| `ImageView` | no |  |  |  |  |  |  |  |  |  |
| `ImagePackedFile` | yes |  |  |  |  |  |  |  |  |  |
| `RenderSlot` | no |  |  |  |  |  |  |  |  |  |
| `ImageTile_Runtime` | no |  |  |  |  |  |  |  |  |  |
| `ImageTile` | no |  |  |  |  |  |  |  |  |  |
| `Image` | yes |  |  |  |  |  |  |  |  |  |

### `DNA_key_types.h`

| DNA struct | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `KeyBlock` | yes |  |  |  |  |  |  |  |  |  |
| `Key` | yes |  |  |  |  |  |  |  |  |  |

### `DNA_lattice_types.h`

| DNA struct | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `EditLatt` | no |  |  |  |  |  |  |  |  |  |
| `Lattice` | no |  |  |  |  |  |  |  |  |  |

### `DNA_layer_types.h`

| DNA struct | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `Base` | yes |  |  |  |  |  |  |  |  |  |
| `LayerCollection` | no |  |  |  |  |  |  |  |  |  |
| `ViewLayerEEVEE` | no |  |  |  |  |  |  |  |  |  |
| `ViewLayerAOV` | no |  |  |  |  |  |  |  |  |  |
| `ViewLayerLightgroup` | no |  |  |  |  |  |  |  |  |  |
| `LightgroupMembership` | no |  |  |  |  |  |  |  |  |  |
| `ViewLayer` | no |  |  |  |  |  |  |  |  |  |

### `DNA_light_types.h`

| DNA struct | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `Light` | yes (as Lamp) |  |  |  |  |  |  |  |  |  |

### `DNA_lightprobe_types.h`

| DNA struct | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `LightProbe` | no |  |  |  |  |  |  |  |  |  |
| `LightProbeCache` | no |  |  |  |  |  |  |  |  |  |
| `LightGridCache` | no |  |  |  |  |  |  |  |  |  |
| `LightCacheTexture` | no |  |  |  |  |  |  |  |  |  |
| `LightCache` | no |  |  |  |  |  |  |  |  |  |
| `LightProbeBakingData` | no |  |  |  |  |  |  |  |  |  |
| `LightProbeIrradianceData` | no |  |  |  |  |  |  |  |  |  |
| `LightProbeVisibilityData` | no |  |  |  |  |  |  |  |  |  |
| `LightProbeConnectivityData` | no |  |  |  |  |  |  |  |  |  |
| `LightProbeBlockData` | no |  |  |  |  |  |  |  |  |  |
| `LightProbeGridCacheFrame` | no |  |  |  |  |  |  |  |  |  |
| `LightProbeObjectCache` | no |  |  |  |  |  |  |  |  |  |

### `DNA_linestyle_types.h`

| DNA struct | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `LineStyleModifier` | no |  |  |  |  |  |  |  |  |  |
| `LineStyleColorModifier_AlongStroke` | no |  |  |  |  |  |  |  |  |  |
| `LineStyleAlphaModifier_AlongStroke` | no |  |  |  |  |  |  |  |  |  |
| `LineStyleThicknessModifier_AlongStroke` | no |  |  |  |  |  |  |  |  |  |
| `LineStyleColorModifier_DistanceFromCamera` | no |  |  |  |  |  |  |  |  |  |
| `LineStyleAlphaModifier_DistanceFromCamera` | no |  |  |  |  |  |  |  |  |  |
| `LineStyleThicknessModifier_DistanceFromCamera` | no |  |  |  |  |  |  |  |  |  |
| `LineStyleColorModifier_DistanceFromObject` | no |  |  |  |  |  |  |  |  |  |
| `LineStyleAlphaModifier_DistanceFromObject` | no |  |  |  |  |  |  |  |  |  |
| `LineStyleThicknessModifier_DistanceFromObject` | no |  |  |  |  |  |  |  |  |  |
| `LineStyleColorModifier_Curvature_3D` | no |  |  |  |  |  |  |  |  |  |
| `LineStyleAlphaModifier_Curvature_3D` | no |  |  |  |  |  |  |  |  |  |
| `LineStyleThicknessModifier_Curvature_3D` | no |  |  |  |  |  |  |  |  |  |
| `LineStyleColorModifier_Noise` | no |  |  |  |  |  |  |  |  |  |
| `LineStyleAlphaModifier_Noise` | no |  |  |  |  |  |  |  |  |  |
| `LineStyleThicknessModifier_Noise` | no |  |  |  |  |  |  |  |  |  |
| `LineStyleColorModifier_CreaseAngle` | no |  |  |  |  |  |  |  |  |  |
| `LineStyleAlphaModifier_CreaseAngle` | no |  |  |  |  |  |  |  |  |  |
| `LineStyleThicknessModifier_CreaseAngle` | no |  |  |  |  |  |  |  |  |  |
| `LineStyleColorModifier_Tangent` | no |  |  |  |  |  |  |  |  |  |
| `LineStyleAlphaModifier_Tangent` | no |  |  |  |  |  |  |  |  |  |
| `LineStyleThicknessModifier_Tangent` | no |  |  |  |  |  |  |  |  |  |
| `LineStyleColorModifier_Material` | no |  |  |  |  |  |  |  |  |  |
| `LineStyleAlphaModifier_Material` | no |  |  |  |  |  |  |  |  |  |
| `LineStyleThicknessModifier_Material` | no |  |  |  |  |  |  |  |  |  |
| `LineStyleGeometryModifier_Sampling` | no |  |  |  |  |  |  |  |  |  |
| `LineStyleGeometryModifier_BezierCurve` | no |  |  |  |  |  |  |  |  |  |
| `LineStyleGeometryModifier_SinusDisplacement` | no |  |  |  |  |  |  |  |  |  |
| `LineStyleGeometryModifier_SpatialNoise` | no |  |  |  |  |  |  |  |  |  |
| `LineStyleGeometryModifier_PerlinNoise1D` | no |  |  |  |  |  |  |  |  |  |
| `LineStyleGeometryModifier_PerlinNoise2D` | no |  |  |  |  |  |  |  |  |  |
| `LineStyleGeometryModifier_BackboneStretcher` | no |  |  |  |  |  |  |  |  |  |
| `LineStyleGeometryModifier_TipRemover` | no |  |  |  |  |  |  |  |  |  |
| `LineStyleGeometryModifier_Polygonalization` | no |  |  |  |  |  |  |  |  |  |
| `LineStyleGeometryModifier_GuidingLines` | no |  |  |  |  |  |  |  |  |  |
| `LineStyleGeometryModifier_Blueprint` | no |  |  |  |  |  |  |  |  |  |
| `LineStyleGeometryModifier_2DOffset` | no |  |  |  |  |  |  |  |  |  |
| `LineStyleGeometryModifier_2DTransform` | no |  |  |  |  |  |  |  |  |  |
| `LineStyleGeometryModifier_Simplification` | no |  |  |  |  |  |  |  |  |  |
| `LineStyleThicknessModifier_Calligraphy` | no |  |  |  |  |  |  |  |  |  |
| `FreestyleLineStyle` | yes |  |  |  |  |  |  |  |  |  |

### `DNA_mask_types.h`

| DNA struct | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `Mask_Runtime` | no |  |  |  |  |  |  |  |  |  |
| `Mask` | no |  |  |  |  |  |  |  |  |  |
| `MaskParent` | no |  |  |  |  |  |  |  |  |  |
| `MaskSplinePointUW` | no |  |  |  |  |  |  |  |  |  |
| `MaskSplinePoint` | no |  |  |  |  |  |  |  |  |  |
| `MaskSpline` | no |  |  |  |  |  |  |  |  |  |
| `MaskLayerShape` | no |  |  |  |  |  |  |  |  |  |
| `MaskLayer` | no |  |  |  |  |  |  |  |  |  |

### `DNA_material_types.h`

| DNA struct | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `TexPaintSlot` | no |  |  |  |  |  |  |  |  |  |
| `MaterialGPencilStyle` | yes |  |  |  |  |  |  |  |  |  |
| `MaterialLineArt` | no |  |  |  |  |  |  |  |  |  |
| `Material` | yes |  |  |  |  |  |  |  |  |  |

### `DNA_mesh_types.h`

| DNA struct | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `Mesh` | yes |  |  |  |  |  |  |  |  |  |
| `TFace` | yes |  |  |  |  |  |  |  |  |  |

### `DNA_meshdata_types.h`

| DNA struct | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `MSelect` | no |  |  |  |  |  |  |  |  |  |
| `MFloatProperty` | no |  |  |  |  |  |  |  |  |  |
| `MIntProperty` | no |  |  |  |  |  |  |  |  |  |
| `MStringProperty` | no |  |  |  |  |  |  |  |  |  |
| `MBoolProperty` | no |  |  |  |  |  |  |  |  |  |
| `MInt8Property` | no |  |  |  |  |  |  |  |  |  |
| `MDeformWeight` | yes |  |  |  |  |  |  |  |  |  |
| `MDeformVert` | yes |  |  |  |  |  |  |  |  |  |
| `MVertSkin` | no |  |  |  |  |  |  |  |  |  |
| `MLoopCol` | yes |  |  |  |  |  |  |  |  |  |
| `MPropCol` | no |  |  |  |  |  |  |  |  |  |
| `MDisps` | no |  |  |  |  |  |  |  |  |  |
| `GridPaintMask` | no |  |  |  |  |  |  |  |  |  |
| `OrigSpaceFace` | no |  |  |  |  |  |  |  |  |  |
| `OrigSpaceLoop` | no |  |  |  |  |  |  |  |  |  |
| `FreestyleEdge` | no |  |  |  |  |  |  |  |  |  |
| `FreestyleFace` | no |  |  |  |  |  |  |  |  |  |
| `MEdge` | yes |  |  |  |  |  |  |  |  |  |
| `MPoly` | yes |  |  |  |  |  |  |  |  |  |
| `MLoopUV` | yes |  |  |  |  |  |  |  |  |  |
| `MVert` | yes |  |  |  |  |  |  |  |  |  |
| `MLoop` | yes |  |  |  |  |  |  |  |  |  |
| `MFace` | yes |  |  |  |  |  |  |  |  |  |
| `MTFace` | yes |  |  |  |  |  |  |  |  |  |
| `MCol` | yes |  |  |  |  |  |  |  |  |  |
| `MRecast` | no |  |  |  |  |  |  |  |  |  |

### `DNA_meta_types.h`

| DNA struct | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `MetaElem` | no |  |  |  |  |  |  |  |  |  |
| `MetaBall` | no |  |  |  |  |  |  |  |  |  |

### `DNA_modifier_types.h`

| DNA struct | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `ModifierData` | yes |  |  |  |  |  |  |  |  |  |
| `MappingInfoModifierData` | no |  |  |  |  |  |  |  |  |  |
| `SubsurfModifierData` | yes |  |  |  |  |  |  |  |  |  |
| `LatticeModifierData` | no |  |  |  |  |  |  |  |  |  |
| `CurveModifierData` | yes |  |  |  |  |  |  |  |  |  |
| `BuildModifierData` | no |  |  |  |  |  |  |  |  |  |
| `MaskModifierData` | no |  |  |  |  |  |  |  |  |  |
| `ArrayModifierData` | no |  |  |  |  |  |  |  |  |  |
| `MirrorModifierData` | yes |  |  |  |  |  |  |  |  |  |
| `EdgeSplitModifierData` | no |  |  |  |  |  |  |  |  |  |
| `BevelModifierData` | no |  |  |  |  |  |  |  |  |  |
| `FluidModifierData` | yes |  |  |  |  |  |  |  |  |  |
| `DisplaceModifierData` | no |  |  |  |  |  |  |  |  |  |
| `UVProjectModifierData` | no |  |  |  |  |  |  |  |  |  |
| `DecimateModifierData` | no |  |  |  |  |  |  |  |  |  |
| `SmoothModifierData` | no |  |  |  |  |  |  |  |  |  |
| `CastModifierData` | no |  |  |  |  |  |  |  |  |  |
| `WaveModifierData` | no |  |  |  |  |  |  |  |  |  |
| `ArmatureModifierData` | yes |  |  |  |  |  |  |  |  |  |
| `HookModifierData` | no |  |  |  |  |  |  |  |  |  |
| `SoftbodyModifierData` | no |  |  |  |  |  |  |  |  |  |
| `ClothModifierData` | yes |  |  |  |  |  |  |  |  |  |
| `CollisionModifierData` | yes |  |  |  |  |  |  |  |  |  |
| `SurfaceModifierData_Runtime` | no |  |  |  |  |  |  |  |  |  |
| `SurfaceModifierData` | no |  |  |  |  |  |  |  |  |  |
| `BooleanModifierData` | no |  |  |  |  |  |  |  |  |  |
| `MDefInfluence` | no |  |  |  |  |  |  |  |  |  |
| `MDefCell` | no |  |  |  |  |  |  |  |  |  |
| `MeshDeformModifierData` | no |  |  |  |  |  |  |  |  |  |
| `ParticleSystemModifierData` | no |  |  |  |  |  |  |  |  |  |
| `ParticleInstanceModifierData` | no |  |  |  |  |  |  |  |  |  |
| `ExplodeModifierData` | no |  |  |  |  |  |  |  |  |  |
| `MultiresModifierData` | no |  |  |  |  |  |  |  |  |  |
| `FluidsimModifierData` | yes |  |  |  |  |  |  |  |  |  |
| `SmokeModifierData` | yes |  |  |  |  |  |  |  |  |  |
| `ShrinkwrapModifierData` | no |  |  |  |  |  |  |  |  |  |
| `SimpleDeformModifierData` | no |  |  |  |  |  |  |  |  |  |
| `ShapeKeyModifierData` | no |  |  |  |  |  |  |  |  |  |
| `SolidifyModifierData` | yes |  |  |  |  |  |  |  |  |  |
| `ScrewModifierData` | no |  |  |  |  |  |  |  |  |  |
| `OceanModifierData` | yes |  |  |  |  |  |  |  |  |  |
| `WarpModifierData` | no |  |  |  |  |  |  |  |  |  |
| `WeightVGEditModifierData` | no |  |  |  |  |  |  |  |  |  |
| `WeightVGMixModifierData` | no |  |  |  |  |  |  |  |  |  |
| `WeightVGProximityModifierData` | no |  |  |  |  |  |  |  |  |  |
| `DynamicPaintModifierData` | yes |  |  |  |  |  |  |  |  |  |
| `RemeshModifierData` | no |  |  |  |  |  |  |  |  |  |
| `SkinModifierData` | no |  |  |  |  |  |  |  |  |  |
| `TriangulateModifierData` | no |  |  |  |  |  |  |  |  |  |
| `LaplacianSmoothModifierData` | no |  |  |  |  |  |  |  |  |  |
| `CorrectiveSmoothDeltaCache` | no |  |  |  |  |  |  |  |  |  |
| `CorrectiveSmoothModifierData` | no |  |  |  |  |  |  |  |  |  |
| `UVWarpModifierData` | no |  |  |  |  |  |  |  |  |  |
| `MeshCacheModifierData` | yes |  |  |  |  |  |  |  |  |  |
| `LaplacianDeformModifierData` | no |  |  |  |  |  |  |  |  |  |
| `WireframeModifierData` | no |  |  |  |  |  |  |  |  |  |
| `WeldModifierData` | no |  |  |  |  |  |  |  |  |  |
| `DataTransferModifierData` | no |  |  |  |  |  |  |  |  |  |
| `NormalEditModifierData` | no |  |  |  |  |  |  |  |  |  |
| `MeshSeqCacheModifierData` | yes |  |  |  |  |  |  |  |  |  |
| `SDefBind` | no |  |  |  |  |  |  |  |  |  |
| `SDefVert` | no |  |  |  |  |  |  |  |  |  |
| `SurfaceDeformModifierData` | no |  |  |  |  |  |  |  |  |  |
| `WeightedNormalModifierData` | no |  |  |  |  |  |  |  |  |  |
| `NodesModifierSettings` | yes |  |  |  |  |  |  |  |  |  |
| `NodesModifierDataBlock` | no |  |  |  |  |  |  |  |  |  |
| `NodesModifierBakeFile` | no |  |  |  |  |  |  |  |  |  |
| `NodesModifierPackedBake` | no |  |  |  |  |  |  |  |  |  |
| `NodesModifierBake` | no |  |  |  |  |  |  |  |  |  |
| `NodesModifierData` | yes |  |  |  |  |  |  |  |  |  |
| `MeshToVolumeModifierData` | no |  |  |  |  |  |  |  |  |  |
| `VolumeDisplaceModifierData` | no |  |  |  |  |  |  |  |  |  |
| `VolumeToMeshModifierData` | no |  |  |  |  |  |  |  |  |  |
| `GreasePencilModifierInfluenceData` | no |  |  |  |  |  |  |  |  |  |
| `GreasePencilOpacityModifierData` | no |  |  |  |  |  |  |  |  |  |
| `GreasePencilSubdivModifierData` | no |  |  |  |  |  |  |  |  |  |
| `GreasePencilColorModifierData` | no |  |  |  |  |  |  |  |  |  |
| `GreasePencilTintModifierData` | no |  |  |  |  |  |  |  |  |  |
| `GreasePencilSmoothModifierData` | no |  |  |  |  |  |  |  |  |  |
| `GreasePencilOffsetModifierData` | no |  |  |  |  |  |  |  |  |  |
| `GreasePencilNoiseModifierData` | no |  |  |  |  |  |  |  |  |  |
| `GreasePencilMirrorModifierData` | no |  |  |  |  |  |  |  |  |  |
| `GreasePencilThickModifierData` | no |  |  |  |  |  |  |  |  |  |
| `GreasePencilLatticeModifierData` | no |  |  |  |  |  |  |  |  |  |
| `GreasePencilDashModifierSegment` | no |  |  |  |  |  |  |  |  |  |
| `GreasePencilDashModifierData` | no |  |  |  |  |  |  |  |  |  |
| `GreasePencilMultiModifierData` | no |  |  |  |  |  |  |  |  |  |
| `GreasePencilLengthModifierData` | no |  |  |  |  |  |  |  |  |  |
| `GreasePencilWeightAngleModifierData` | no |  |  |  |  |  |  |  |  |  |
| `GreasePencilArrayModifierData` | no |  |  |  |  |  |  |  |  |  |
| `GreasePencilWeightProximityModifierData` | no |  |  |  |  |  |  |  |  |  |
| `GreasePencilHookModifierData` | no |  |  |  |  |  |  |  |  |  |
| `GreasePencilLineartModifierData` | no |  |  |  |  |  |  |  |  |  |
| `GreasePencilArmatureModifierData` | no |  |  |  |  |  |  |  |  |  |
| `GreasePencilTimeModifierSegment` | no |  |  |  |  |  |  |  |  |  |
| `GreasePencilTimeModifierData` | no |  |  |  |  |  |  |  |  |  |
| `GreasePencilEnvelopeModifierData` | no |  |  |  |  |  |  |  |  |  |
| `GreasePencilOutlineModifierData` | no |  |  |  |  |  |  |  |  |  |
| `GreasePencilShrinkwrapModifierData` | no |  |  |  |  |  |  |  |  |  |
| `GreasePencilBuildModifierData` | no |  |  |  |  |  |  |  |  |  |
| `GreasePencilSimplifyModifierData` | no |  |  |  |  |  |  |  |  |  |
| `GreasePencilTextureModifierData` | no |  |  |  |  |  |  |  |  |  |

### `DNA_movieclip_types.h`

| DNA struct | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `MovieClipUser` | no |  |  |  |  |  |  |  |  |  |
| `MovieClipProxy` | no |  |  |  |  |  |  |  |  |  |
| `MovieClip_RuntimeGPUTexture` | no |  |  |  |  |  |  |  |  |  |
| `MovieClip_Runtime` | no |  |  |  |  |  |  |  |  |  |
| `MovieClip` | no |  |  |  |  |  |  |  |  |  |
| `MovieClipScopes` | no |  |  |  |  |  |  |  |  |  |

### `DNA_nla_types.h`

| DNA struct | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `bActionModifier` | no |  |  |  |  |  |  |  |  |  |
| `bActionStrip` | no |  |  |  |  |  |  |  |  |  |

### `DNA_node_tree_interface_types.h`

| DNA struct | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `bNodeTreeInterfaceItem` | no |  |  |  |  |  |  |  |  |  |
| `bNodeTreeInterfaceSocket` | no |  |  |  |  |  |  |  |  |  |
| `bNodeTreeInterfacePanel` | no |  |  |  |  |  |  |  |  |  |
| `bNodeTreeInterface` | no |  |  |  |  |  |  |  |  |  |

### `DNA_node_types.h`

| DNA struct | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `bNodeStack` | yes |  |  |  |  |  |  |  |  |  |
| `bNodeSocket` | yes |  |  |  |  |  |  |  |  |  |
| `bNodePanelState` | no |  |  |  |  |  |  |  |  |  |
| `bNode` | yes |  |  |  |  |  |  |  |  |  |
| `bNodeInstanceKey` | no |  |  |  |  |  |  |  |  |  |
| `bNodeLink` | yes |  |  |  |  |  |  |  |  |  |
| `bNestedNodePath` | no |  |  |  |  |  |  |  |  |  |
| `bNestedNodeRef` | no |  |  |  |  |  |  |  |  |  |
| `bNodeTree` | yes |  |  |  |  |  |  |  |  |  |
| `bNodeSocketValueInt` | no |  |  |  |  |  |  |  |  |  |
| `bNodeSocketValueFloat` | yes |  |  |  |  |  |  |  |  |  |
| `bNodeSocketValueBoolean` | no |  |  |  |  |  |  |  |  |  |
| `bNodeSocketValueVector` | yes |  |  |  |  |  |  |  |  |  |
| `bNodeSocketValueIntVector` | no |  |  |  |  |  |  |  |  |  |
| `bNodeSocketValueRotation` | no |  |  |  |  |  |  |  |  |  |
| `bNodeSocketValueRGBA` | yes |  |  |  |  |  |  |  |  |  |
| `bNodeSocketValueString` | yes |  |  |  |  |  |  |  |  |  |
| `bNodeSocketValueObject` | no |  |  |  |  |  |  |  |  |  |
| `bNodeSocketValueImage` | no |  |  |  |  |  |  |  |  |  |
| `bNodeSocketValueCollection` | no |  |  |  |  |  |  |  |  |  |
| `bNodeSocketValueTexture` | no |  |  |  |  |  |  |  |  |  |
| `bNodeSocketValueMaterial` | no |  |  |  |  |  |  |  |  |  |
| `bNodeSocketValueFont` | no |  |  |  |  |  |  |  |  |  |
| `bNodeSocketValueScene` | no |  |  |  |  |  |  |  |  |  |
| `bNodeSocketValueText` | no |  |  |  |  |  |  |  |  |  |
| `bNodeSocketValueMask` | no |  |  |  |  |  |  |  |  |  |
| `bNodeSocketValueSound` | no |  |  |  |  |  |  |  |  |  |
| `bNodeSocketValueMenu` | no |  |  |  |  |  |  |  |  |  |
| `GeometryNodeAssetTraits` | no |  |  |  |  |  |  |  |  |  |
| `CompositorNodeAssetTraits` | no |  |  |  |  |  |  |  |  |  |
| `NodeFrame` | no |  |  |  |  |  |  |  |  |  |
| `NodeReroute` | no |  |  |  |  |  |  |  |  |  |
| `NodeImplicitConversion` | no |  |  |  |  |  |  |  |  |  |
| `NodeImageAnim` | no |  |  |  |  |  |  |  |  |  |
| `ColorCorrectionData` | no |  |  |  |  |  |  |  |  |  |
| `NodeColorCorrection` | no |  |  |  |  |  |  |  |  |  |
| `NodeBokehImage` | no |  |  |  |  |  |  |  |  |  |
| `NodeBoxMask` | no |  |  |  |  |  |  |  |  |  |
| `NodeEllipseMask` | no |  |  |  |  |  |  |  |  |  |
| `NodeImageLayer` | no |  |  |  |  |  |  |  |  |  |
| `NodeBlurData` | no |  |  |  |  |  |  |  |  |  |
| `NodeDBlurData` | no |  |  |  |  |  |  |  |  |  |
| `NodeBilateralBlurData` | no |  |  |  |  |  |  |  |  |  |
| `NodeKuwaharaData` | no |  |  |  |  |  |  |  |  |  |
| `NodeAntiAliasingData` | no |  |  |  |  |  |  |  |  |  |
| `NodeHueSat` | no |  |  |  |  |  |  |  |  |  |
| `NodeImageFile` | no |  |  |  |  |  |  |  |  |  |
| `NodeCompositorFileOutputItem` | no |  |  |  |  |  |  |  |  |  |
| `NodeCompositorFileOutput` | no |  |  |  |  |  |  |  |  |  |
| `NodeImageMultiFileSocket` | no |  |  |  |  |  |  |  |  |  |
| `NodeChroma` | no |  |  |  |  |  |  |  |  |  |
| `NodeTwoXYs` | no |  |  |  |  |  |  |  |  |  |
| `NodeTwoFloats` | no |  |  |  |  |  |  |  |  |  |
| `NodeVertexCol` | no |  |  |  |  |  |  |  |  |  |
| `NodeCMPCombSepColor` | no |  |  |  |  |  |  |  |  |  |
| `NodeDefocus` | no |  |  |  |  |  |  |  |  |  |
| `NodeScriptDict` | no |  |  |  |  |  |  |  |  |  |
| `NodeGlare` | no |  |  |  |  |  |  |  |  |  |
| `NodeTonemap` | no |  |  |  |  |  |  |  |  |  |
| `NodeLensDist` | no |  |  |  |  |  |  |  |  |  |
| `NodeColorBalance` | no |  |  |  |  |  |  |  |  |  |
| `NodeColorspill` | no |  |  |  |  |  |  |  |  |  |
| `NodeConvertColorSpace` | no |  |  |  |  |  |  |  |  |  |
| `NodeConvertToDisplay` | no |  |  |  |  |  |  |  |  |  |
| `NodeDilateErode` | no |  |  |  |  |  |  |  |  |  |
| `NodeMask` | no |  |  |  |  |  |  |  |  |  |
| `NodeSetAlpha` | no |  |  |  |  |  |  |  |  |  |
| `NodeTexBase` | no |  |  |  |  |  |  |  |  |  |
| `NodeTexSky` | no |  |  |  |  |  |  |  |  |  |
| `NodeTexImage` | no |  |  |  |  |  |  |  |  |  |
| `NodeTexChecker` | no |  |  |  |  |  |  |  |  |  |
| `NodeTexBrick` | no |  |  |  |  |  |  |  |  |  |
| `NodeTexEnvironment` | no |  |  |  |  |  |  |  |  |  |
| `NodeTexGabor` | no |  |  |  |  |  |  |  |  |  |
| `NodeTexGradient` | no |  |  |  |  |  |  |  |  |  |
| `NodeTexNoise` | yes |  |  |  |  |  |  |  |  |  |
| `NodeTexVoronoi` | no |  |  |  |  |  |  |  |  |  |
| `NodeTexMusgrave` | yes |  |  |  |  |  |  |  |  |  |
| `NodeTexWave` | no |  |  |  |  |  |  |  |  |  |
| `NodeTexMagic` | no |  |  |  |  |  |  |  |  |  |
| `NodeShaderAttribute` | yes |  |  |  |  |  |  |  |  |  |
| `NodeShaderVectTransform` | no |  |  |  |  |  |  |  |  |  |
| `NodeShaderPrincipled` | no |  |  |  |  |  |  |  |  |  |
| `NodeShaderHairPrincipled` | no |  |  |  |  |  |  |  |  |  |
| `TexNodeOutput` | no |  |  |  |  |  |  |  |  |  |
| `NodeKeyingScreenData` | no |  |  |  |  |  |  |  |  |  |
| `NodeKeyingData` | no |  |  |  |  |  |  |  |  |  |
| `NodeTrackPosData` | no |  |  |  |  |  |  |  |  |  |
| `NodeTransformData` | no |  |  |  |  |  |  |  |  |  |
| `NodeTranslateData` | no |  |  |  |  |  |  |  |  |  |
| `NodeRotateData` | no |  |  |  |  |  |  |  |  |  |
| `NodeScaleData` | no |  |  |  |  |  |  |  |  |  |
| `NodeCornerPinData` | no |  |  |  |  |  |  |  |  |  |
| `NodeDisplaceData` | no |  |  |  |  |  |  |  |  |  |
| `NodeMapUVData` | no |  |  |  |  |  |  |  |  |  |
| `NodePlaneTrackDeformData` | no |  |  |  |  |  |  |  |  |  |
| `NodeShaderScript` | no |  |  |  |  |  |  |  |  |  |
| `NodeShaderTangent` | no |  |  |  |  |  |  |  |  |  |
| `NodeShaderNormalMap` | no |  |  |  |  |  |  |  |  |  |
| `NodeRadialTiling` | no |  |  |  |  |  |  |  |  |  |
| `NodeShaderUVMap` | yes |  |  |  |  |  |  |  |  |  |
| `NodeShaderVertexColor` | no |  |  |  |  |  |  |  |  |  |
| `NodeShaderTexIES` | no |  |  |  |  |  |  |  |  |  |
| `NodeShaderOutputAOV` | yes |  |  |  |  |  |  |  |  |  |
| `NodeSunBeams` | no |  |  |  |  |  |  |  |  |  |
| `CryptomatteEntry` | no |  |  |  |  |  |  |  |  |  |
| `CryptomatteLayer` | no |  |  |  |  |  |  |  |  |  |
| `NodeCryptomatte_Runtime` | no |  |  |  |  |  |  |  |  |  |
| `NodeCryptomatte` | no |  |  |  |  |  |  |  |  |  |
| `NodeDenoise` | no |  |  |  |  |  |  |  |  |  |
| `NodeMapRange` | yes |  |  |  |  |  |  |  |  |  |
| `NodeRandomValue` | no |  |  |  |  |  |  |  |  |  |
| `NodeAccumulateField` | no |  |  |  |  |  |  |  |  |  |
| `NodeInputBool` | no |  |  |  |  |  |  |  |  |  |
| `NodeInputInt` | no |  |  |  |  |  |  |  |  |  |
| `NodeInputMenu` | no |  |  |  |  |  |  |  |  |  |
| `NodeInputRotation` | no |  |  |  |  |  |  |  |  |  |
| `NodeInputVector` | no |  |  |  |  |  |  |  |  |  |
| `NodeInputIntVector` | no |  |  |  |  |  |  |  |  |  |
| `NodeInputColor` | no |  |  |  |  |  |  |  |  |  |
| `NodeInputString` | no |  |  |  |  |  |  |  |  |  |
| `NodeGeometryExtrudeMesh` | no |  |  |  |  |  |  |  |  |  |
| `NodeGeometryObjectInfo` | no |  |  |  |  |  |  |  |  |  |
| `NodeGeometryPointsToVolume` | no |  |  |  |  |  |  |  |  |  |
| `NodeGeometryCollectionInfo` | no |  |  |  |  |  |  |  |  |  |
| `NodeGeometryProximity` | no |  |  |  |  |  |  |  |  |  |
| `NodeGeometryVolumeToMesh` | no |  |  |  |  |  |  |  |  |  |
| `NodeGeometryMeshToVolume` | no |  |  |  |  |  |  |  |  |  |
| `NodeGeometrySubdivisionSurface` | no |  |  |  |  |  |  |  |  |  |
| `NodeGeometryMeshCircle` | no |  |  |  |  |  |  |  |  |  |
| `NodeGeometryMeshCylinder` | no |  |  |  |  |  |  |  |  |  |
| `NodeGeometryMeshCone` | no |  |  |  |  |  |  |  |  |  |
| `NodeGeometryMergeByDistance` | no |  |  |  |  |  |  |  |  |  |
| `NodeGeometryMeshLine` | no |  |  |  |  |  |  |  |  |  |
| `NodeSwitch` | no |  |  |  |  |  |  |  |  |  |
| `NodeEnumItem` | no |  |  |  |  |  |  |  |  |  |
| `NodeEnumDefinition` | no |  |  |  |  |  |  |  |  |  |
| `NodeMenuSwitch` | no |  |  |  |  |  |  |  |  |  |
| `NodeGeometryCurveSplineType` | no |  |  |  |  |  |  |  |  |  |
| `NodeGeometrySetCurveHandlePositions` | no |  |  |  |  |  |  |  |  |  |
| `NodeGeometryCurveSetHandles` | no |  |  |  |  |  |  |  |  |  |
| `NodeGeometryCurveSelectHandles` | no |  |  |  |  |  |  |  |  |  |
| `NodeGeometryCurvePrimitiveArc` | no |  |  |  |  |  |  |  |  |  |
| `NodeGeometryCurvePrimitiveLine` | no |  |  |  |  |  |  |  |  |  |
| `NodeGeometryCurvePrimitiveBezierSegment` | no |  |  |  |  |  |  |  |  |  |
| `NodeGeometryCurvePrimitiveCircle` | no |  |  |  |  |  |  |  |  |  |
| `NodeGeometryCurvePrimitiveQuad` | no |  |  |  |  |  |  |  |  |  |
| `NodeGeometryCurveResample` | no |  |  |  |  |  |  |  |  |  |
| `NodeGeometryCurveFillet` | no |  |  |  |  |  |  |  |  |  |
| `NodeGeometryCurveTrim` | no |  |  |  |  |  |  |  |  |  |
| `NodeGeometryCurveToPoints` | no |  |  |  |  |  |  |  |  |  |
| `NodeGeometryCurveSample` | no |  |  |  |  |  |  |  |  |  |
| `NodeGeometryTransferAttribute` | no |  |  |  |  |  |  |  |  |  |
| `NodeGeometrySampleIndex` | no |  |  |  |  |  |  |  |  |  |
| `NodeRaycastSampleAttributeItem` | no |  |  |  |  |  |  |  |  |  |
| `NodeGeometryRaycast` | no |  |  |  |  |  |  |  |  |  |
| `NodeShaderRaycast` | no |  |  |  |  |  |  |  |  |  |
| `NodeGeometryCurveFill` | no |  |  |  |  |  |  |  |  |  |
| `NodeGeometryMeshToPoints` | no |  |  |  |  |  |  |  |  |  |
| `NodeGeometryAttributeCaptureItem` | no |  |  |  |  |  |  |  |  |  |
| `NodeGeometryAttributeCapture` | no |  |  |  |  |  |  |  |  |  |
| `NodeGeometryStoreNamedAttribute` | no |  |  |  |  |  |  |  |  |  |
| `NodeGeometryInputNamedAttribute` | no |  |  |  |  |  |  |  |  |  |
| `NodeGeometryStringToCurves` | no |  |  |  |  |  |  |  |  |  |
| `NodeGeometryDeleteGeometry` | no |  |  |  |  |  |  |  |  |  |
| `NodeGeometryDuplicateElements` | no |  |  |  |  |  |  |  |  |  |
| `NodeGeometryMergeLayers` | no |  |  |  |  |  |  |  |  |  |
| `NodeGeometrySeparateGeometry` | no |  |  |  |  |  |  |  |  |  |
| `NodeGeometryImageTexture` | no |  |  |  |  |  |  |  |  |  |
| `NodeGeometryViewerItem` | no |  |  |  |  |  |  |  |  |  |
| `NodeGeometryViewer` | no |  |  |  |  |  |  |  |  |  |
| `NodeGeometryUVUnwrap` | no |  |  |  |  |  |  |  |  |  |
| `NodeSimulationItem` | no |  |  |  |  |  |  |  |  |  |
| `NodeGeometrySimulationInput` | no |  |  |  |  |  |  |  |  |  |
| `NodeGeometrySimulationOutput` | no |  |  |  |  |  |  |  |  |  |
| `NodeRepeatItem` | yes (via Repeat Output `storageDump.items[]`) |  |  |  |  |  |  |  |  |  |
| `NodeGeometryRepeatInput` | yes (`storageDump`) |  |  |  |  |  |  |  |  |  |
| `NodeGeometryRepeatOutput` | yes (`storageDump`) |  |  |  |  |  |  |  |  |  |
| `NodeGeometryForeachGeometryElementInput` | no |  |  |  |  |  |  |  |  |  |
| `NodeForeachGeometryElementInputItem` | no |  |  |  |  |  |  |  |  |  |
| `NodeForeachGeometryElementMainItem` | no |  |  |  |  |  |  |  |  |  |
| `NodeForeachGeometryElementGenerationItem` | no |  |  |  |  |  |  |  |  |  |
| `NodeForeachGeometryElementInputItems` | no |  |  |  |  |  |  |  |  |  |
| `NodeForeachGeometryElementMainItems` | no |  |  |  |  |  |  |  |  |  |
| `NodeForeachGeometryElementGenerationItems` | no |  |  |  |  |  |  |  |  |  |
| `NodeGeometryForeachGeometryElementOutput` | no |  |  |  |  |  |  |  |  |  |
| `NodeClosureInput` | no |  |  |  |  |  |  |  |  |  |
| `NodeClosureInputItem` | no |  |  |  |  |  |  |  |  |  |
| `NodeClosureOutputItem` | no |  |  |  |  |  |  |  |  |  |
| `NodeClosureInputItems` | no |  |  |  |  |  |  |  |  |  |
| `NodeClosureOutputItems` | no |  |  |  |  |  |  |  |  |  |
| `NodeClosureOutput` | no |  |  |  |  |  |  |  |  |  |
| `NodeEvaluateClosureInputItem` | no |  |  |  |  |  |  |  |  |  |
| `NodeEvaluateClosureOutputItem` | no |  |  |  |  |  |  |  |  |  |
| `NodeEvaluateClosureInputItems` | no |  |  |  |  |  |  |  |  |  |
| `NodeEvaluateClosureOutputItems` | no |  |  |  |  |  |  |  |  |  |
| `NodeEvaluateClosure` | no |  |  |  |  |  |  |  |  |  |
| `IndexSwitchItem` | no |  |  |  |  |  |  |  |  |  |
| `NodeIndexSwitch` | no |  |  |  |  |  |  |  |  |  |
| `CombineListItem` | no |  |  |  |  |  |  |  |  |  |
| `NodeCombineList` | no |  |  |  |  |  |  |  |  |  |
| `GeometryNodeFieldToGridItem` | no |  |  |  |  |  |  |  |  |  |
| `GeometryNodeFieldToGrid` | no |  |  |  |  |  |  |  |  |  |
| `GeometryNodeFieldToListItem` | no |  |  |  |  |  |  |  |  |  |
| `GeometryNodeFieldToList` | no |  |  |  |  |  |  |  |  |  |
| `GeometryNodeClosureToListItem` | no |  |  |  |  |  |  |  |  |  |
| `GeometryNodeClosureToList` | no |  |  |  |  |  |  |  |  |  |
| `NodeGeometryDistributePointsInVolume` | no |  |  |  |  |  |  |  |  |  |
| `NodeGeometryRasterizePointsItem` | no |  |  |  |  |  |  |  |  |  |
| `NodeGeometryRasterizePoints` | no |  |  |  |  |  |  |  |  |  |
| `NodeFunctionCompare` | no |  |  |  |  |  |  |  |  |  |
| `NodeCombSepColor` | no |  |  |  |  |  |  |  |  |  |
| `NodeShaderMix` | yes |  |  |  |  |  |  |  |  |  |
| `NodeGeometryLinearGizmo` | no |  |  |  |  |  |  |  |  |  |
| `NodeGeometryDialGizmo` | no |  |  |  |  |  |  |  |  |  |
| `NodeGeometryTransformGizmo` | no |  |  |  |  |  |  |  |  |  |
| `NodeGeometryBakeItem` | no |  |  |  |  |  |  |  |  |  |
| `NodeGeometryBake` | no |  |  |  |  |  |  |  |  |  |
| `NodeCombineBundleItem` | no |  |  |  |  |  |  |  |  |  |
| `NodeCombineBundle` | no |  |  |  |  |  |  |  |  |  |
| `NodeSeparateBundleItem` | no |  |  |  |  |  |  |  |  |  |
| `NodeSeparateBundle` | no |  |  |  |  |  |  |  |  |  |
| `NodeFunctionFormatStringItem` | no |  |  |  |  |  |  |  |  |  |
| `NodeFunctionFormatString` | no |  |  |  |  |  |  |  |  |  |
| `NodeGeometryListGetItem` | no |  |  |  |  |  |  |  |  |  |
| `NodeGetBundleItem` | no |  |  |  |  |  |  |  |  |  |
| `NodeStoreBundleItem` | no |  |  |  |  |  |  |  |  |  |
| `NodeComment` | no |  |  |  |  |  |  |  |  |  |

### `DNA_object_fluidsim_types.h`

| DNA struct | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `FluidVertexVelocity` | no |  |  |  |  |  |  |  |  |  |
| `FluidsimSettings` | yes |  |  |  |  |  |  |  |  |  |

### `DNA_object_force_types.h`

| DNA struct | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `PartDeflect` | yes |  |  |  |  |  |  |  |  |  |
| `EffectorWeights` | no |  |  |  |  |  |  |  |  |  |
| `SBVertex` | no |  |  |  |  |  |  |  |  |  |
| `SoftBody_Shared` | no |  |  |  |  |  |  |  |  |  |
| `SoftBody` | yes |  |  |  |  |  |  |  |  |  |

### `DNA_object_types.h`

| DNA struct | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `bDeformGroup` | yes |  |  |  |  |  |  |  |  |  |
| `bFaceMap` | no |  |  |  |  |  |  |  |  |  |
| `BoundBox` | no |  |  |  |  |  |  |  |  |  |
| `ObjectLineArt` | no |  |  |  |  |  |  |  |  |  |
| `LightLinkingRuntime` | no |  |  |  |  |  |  |  |  |  |
| `LightLinking` | no |  |  |  |  |  |  |  |  |  |
| `Object` | yes |  |  |  |  |  |  |  |  |  |
| `ObHook` | no |  |  |  |  |  |  |  |  |  |

### `DNA_outliner_types.h`

| DNA struct | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `TreeStoreElem` | N/A editor |  |  |  |  |  |  |  |  |  |
| `TreeStore` | N/A editor |  |  |  |  |  |  |  |  |  |

### `DNA_packedFile_types.h`

| DNA struct | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `PackedFile` | yes |  |  |  |  |  |  |  |  |  |

### `DNA_particle_types.h`

| DNA struct | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `HairKey` | yes |  |  |  |  |  |  |  |  |  |
| `ParticleKey` | yes |  |  |  |  |  |  |  |  |  |
| `BoidParticle` | no |  |  |  |  |  |  |  |  |  |
| `ParticleSpring` | no |  |  |  |  |  |  |  |  |  |
| `ChildParticle` | yes |  |  |  |  |  |  |  |  |  |
| `ParticleTarget` | no |  |  |  |  |  |  |  |  |  |
| `ParticleDupliWeight` | yes |  |  |  |  |  |  |  |  |  |
| `ParticleData` | yes |  |  |  |  |  |  |  |  |  |
| `SPHFluidSettings` | no |  |  |  |  |  |  |  |  |  |
| `ParticleSettings` | yes |  |  |  |  |  |  |  |  |  |
| `ParticleSystem` | yes |  |  |  |  |  |  |  |  |  |

### `DNA_pointcache_types.h`

| DNA struct | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `PTCacheExtra` | no |  |  |  |  |  |  |  |  |  |
| `PTCacheMem` | no |  |  |  |  |  |  |  |  |  |
| `PointCache` | yes |  |  |  |  |  |  |  |  |  |

### `DNA_pointcloud_types.h`

| DNA struct | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `PointCloud` | no |  |  |  |  |  |  |  |  |  |

### `DNA_rigidbody_types.h`

| DNA struct | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `RigidBodyWorld_Shared` | no |  |  |  |  |  |  |  |  |  |
| `RigidBodyWorld` | no |  |  |  |  |  |  |  |  |  |
| `RigidBodyOb_Shared` | no |  |  |  |  |  |  |  |  |  |
| `RigidBodyOb` | yes |  |  |  |  |  |  |  |  |  |
| `RigidBodyCon` | yes |  |  |  |  |  |  |  |  |  |

### `DNA_scene_types.h`

| DNA struct | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `FFMpegCodecData` | no |  |  |  |  |  |  |  |  |  |
| `AudioData` | no |  |  |  |  |  |  |  |  |  |
| `SceneRenderLayer` | no |  |  |  |  |  |  |  |  |  |
| `SceneRenderView` | no |  |  |  |  |  |  |  |  |  |
| `Stereo3dFormat` | no |  |  |  |  |  |  |  |  |  |
| `ImageFormatData` | no |  |  |  |  |  |  |  |  |  |
| `BakeData` | no |  |  |  |  |  |  |  |  |  |
| `RenderData` | yes |  |  |  |  |  |  |  |  |  |
| `TimeMarker` | no |  |  |  |  |  |  |  |  |  |
| `UnifiedPaintSettings` | no |  |  |  |  |  |  |  |  |  |
| `NamedBrushAssetReference` | no |  |  |  |  |  |  |  |  |  |
| `ToolSystemBrushBindings` | no |  |  |  |  |  |  |  |  |  |
| `MeshAutomaskingSettings` | no |  |  |  |  |  |  |  |  |  |
| `Paint` | no |  |  |  |  |  |  |  |  |  |
| `ImagePaintSettings` | no |  |  |  |  |  |  |  |  |  |
| `PaintModeSettings` | no |  |  |  |  |  |  |  |  |  |
| `ParticleBrushData` | no |  |  |  |  |  |  |  |  |  |
| `ParticleEditSettings` | no |  |  |  |  |  |  |  |  |  |
| `Sculpt` | yes |  |  |  |  |  |  |  |  |  |
| `CurvesSculpt` | no |  |  |  |  |  |  |  |  |  |
| `UvSculpt` | no |  |  |  |  |  |  |  |  |  |
| `GpPaint` | no |  |  |  |  |  |  |  |  |  |
| `GpVertexPaint` | no |  |  |  |  |  |  |  |  |  |
| `GpSculptPaint` | no |  |  |  |  |  |  |  |  |  |
| `GpWeightPaint` | no |  |  |  |  |  |  |  |  |  |
| `VPaint` | no |  |  |  |  |  |  |  |  |  |
| `GP_Sculpt_Guide` | no |  |  |  |  |  |  |  |  |  |
| `GP_Sculpt_Settings` | no |  |  |  |  |  |  |  |  |  |
| `GP_Interpolate_Settings` | no |  |  |  |  |  |  |  |  |  |
| `CurvePaintSettings` | no |  |  |  |  |  |  |  |  |  |
| `MeshStatVis` | no |  |  |  |  |  |  |  |  |  |
| `SequencerToolSettings` | no |  |  |  |  |  |  |  |  |  |
| `ToolSettings` | yes |  |  |  |  |  |  |  |  |  |
| `UnitSettings` | yes |  |  |  |  |  |  |  |  |  |
| `PhysicsSettings` | no |  |  |  |  |  |  |  |  |  |
| `DisplaySafeAreas` | no |  |  |  |  |  |  |  |  |  |
| `SceneDisplay` | no |  |  |  |  |  |  |  |  |  |
| `RaytraceEEVEE` | no |  |  |  |  |  |  |  |  |  |
| `SceneEEVEE` | yes |  |  |  |  |  |  |  |  |  |
| `SceneGpencil` | no |  |  |  |  |  |  |  |  |  |
| `SceneHydra` | yes |  |  |  |  |  |  |  |  |  |
| `TransformOrientationSlot` | no |  |  |  |  |  |  |  |  |  |
| `SceneCompositorEffect` | no |  |  |  |  |  |  |  |  |  |
| `Scene` | yes |  |  |  |  |  |  |  |  |  |

### `DNA_screen_types.h`

| DNA struct | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `bScreen` | N/A editor |  |  |  |  |  |  |  |  |  |
| `ScrVert` | N/A editor |  |  |  |  |  |  |  |  |  |
| `ScrEdge` | N/A editor |  |  |  |  |  |  |  |  |  |
| `ScrAreaMap` | N/A editor |  |  |  |  |  |  |  |  |  |
| `LayoutPanelState` | N/A editor |  |  |  |  |  |  |  |  |  |
| `Panel` | N/A editor |  |  |  |  |  |  |  |  |  |
| `PanelCategoryDyn` | N/A editor |  |  |  |  |  |  |  |  |  |
| `PanelCategoryStack` | N/A editor |  |  |  |  |  |  |  |  |  |
| `uiListDyn` | N/A editor |  |  |  |  |  |  |  |  |  |
| `uiList` | N/A editor |  |  |  |  |  |  |  |  |  |
| `uiViewState` | N/A editor |  |  |  |  |  |  |  |  |  |
| `uiViewStateLink` | N/A editor |  |  |  |  |  |  |  |  |  |
| `TransformOrientation` | N/A editor |  |  |  |  |  |  |  |  |  |
| `uiPreview` | N/A editor |  |  |  |  |  |  |  |  |  |
| `TextboxState` | N/A editor |  |  |  |  |  |  |  |  |  |
| `uiTextboxStateLink` | N/A editor |  |  |  |  |  |  |  |  |  |
| `ScrGlobalAreaData` | N/A editor |  |  |  |  |  |  |  |  |  |
| `ScrArea_Runtime` | N/A editor |  |  |  |  |  |  |  |  |  |
| `ScrArea` | N/A editor |  |  |  |  |  |  |  |  |  |
| `ARegion` | N/A editor |  |  |  |  |  |  |  |  |  |
| `AssetShelfSettings` | N/A editor |  |  |  |  |  |  |  |  |  |
| `AssetShelf` | N/A editor |  |  |  |  |  |  |  |  |  |
| `RegionAssetShelf` | N/A editor |  |  |  |  |  |  |  |  |  |
| `FileHandler` | N/A editor |  |  |  |  |  |  |  |  |  |

### `DNA_sdna_types.h`

| DNA struct | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `SDNA_StructMember` | no |  |  |  |  |  |  |  |  |  |
| `SDNA_Struct` | no |  |  |  |  |  |  |  |  |  |
| `SDNA` | no |  |  |  |  |  |  |  |  |  |

### `DNA_sequence_types.h`

| DNA struct | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `StripElem` | no |  |  |  |  |  |  |  |  |  |
| `StripCrop` | no |  |  |  |  |  |  |  |  |  |
| `StripTransform` | no |  |  |  |  |  |  |  |  |  |
| `StripColorBalance` | no |  |  |  |  |  |  |  |  |  |
| `StripProxy` | no |  |  |  |  |  |  |  |  |  |
| `StripData` | no |  |  |  |  |  |  |  |  |  |
| `SeqRetimingKey` | no |  |  |  |  |  |  |  |  |  |
| `Strip` | no |  |  |  |  |  |  |  |  |  |
| `MetaStack` | no |  |  |  |  |  |  |  |  |  |
| `SeqTimelineChannel` | no |  |  |  |  |  |  |  |  |  |
| `StripConnection` | no |  |  |  |  |  |  |  |  |  |
| `Editing` | no |  |  |  |  |  |  |  |  |  |
| `WipeVars` | no |  |  |  |  |  |  |  |  |  |
| `GlowVars` | no |  |  |  |  |  |  |  |  |  |
| `TransformVarsLegacy` | no |  |  |  |  |  |  |  |  |  |
| `SolidColorVars` | no |  |  |  |  |  |  |  |  |  |
| `SpeedControlVars` | no |  |  |  |  |  |  |  |  |  |
| `GaussianBlurVars` | no |  |  |  |  |  |  |  |  |  |
| `TextVars` | no |  |  |  |  |  |  |  |  |  |
| `ColorMixVars` | no |  |  |  |  |  |  |  |  |  |
| `CompositorEffectVars` | no |  |  |  |  |  |  |  |  |  |
| `StripModifierData` | no |  |  |  |  |  |  |  |  |  |
| `ColorBalanceModifierData` | no |  |  |  |  |  |  |  |  |  |
| `CurvesModifierData` | no |  |  |  |  |  |  |  |  |  |
| `HueCorrectModifierData` | no |  |  |  |  |  |  |  |  |  |
| `BrightContrastModifierData` | no |  |  |  |  |  |  |  |  |  |
| `SequencerMaskModifierData` | no |  |  |  |  |  |  |  |  |  |
| `WhiteBalanceModifierData` | no |  |  |  |  |  |  |  |  |  |
| `SequencerTonemapModifierData` | no |  |  |  |  |  |  |  |  |  |
| `SequencerCompositorModifierData` | no |  |  |  |  |  |  |  |  |  |
| `EQCurveMappingData` | no |  |  |  |  |  |  |  |  |  |
| `SoundEqualizerModifierData` | no |  |  |  |  |  |  |  |  |  |
| `PitchModifierData` | no |  |  |  |  |  |  |  |  |  |
| `EchoModifierData` | no |  |  |  |  |  |  |  |  |  |

### `DNA_session_uid_types.h`

| DNA struct | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `SessionUID` | no |  |  |  |  |  |  |  |  |  |

### `DNA_shader_fx_types.h`

| DNA struct | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `ShaderFxData` | no |  |  |  |  |  |  |  |  |  |
| `ShaderFxData_Runtime` | no |  |  |  |  |  |  |  |  |  |
| `BlurShaderFxData` | no |  |  |  |  |  |  |  |  |  |
| `ColorizeShaderFxData` | no |  |  |  |  |  |  |  |  |  |
| `FlipShaderFxData` | no |  |  |  |  |  |  |  |  |  |
| `GlowShaderFxData` | no |  |  |  |  |  |  |  |  |  |
| `PixelShaderFxData` | no |  |  |  |  |  |  |  |  |  |
| `RimShaderFxData` | no |  |  |  |  |  |  |  |  |  |
| `ShadowShaderFxData` | no |  |  |  |  |  |  |  |  |  |
| `SwirlShaderFxData` | no |  |  |  |  |  |  |  |  |  |
| `WaveShaderFxData` | no |  |  |  |  |  |  |  |  |  |

### `DNA_sound_types.h`

| DNA struct | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `bSound` | no |  |  |  |  |  |  |  |  |  |

### `DNA_space_types.h`

| DNA struct | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `SpaceLink` | N/A editor |  |  |  |  |  |  |  |  |  |
| `SpaceInfo` | N/A editor |  |  |  |  |  |  |  |  |  |
| `SpaceProperties` | N/A editor |  |  |  |  |  |  |  |  |  |
| `SpaceOutliner` | N/A editor |  |  |  |  |  |  |  |  |  |
| `SpaceGraph_Runtime` | N/A editor |  |  |  |  |  |  |  |  |  |
| `SpaceGraph` | N/A editor |  |  |  |  |  |  |  |  |  |
| `SpaceNla` | N/A editor |  |  |  |  |  |  |  |  |  |
| `SequencerPreviewOverlay` | N/A editor |  |  |  |  |  |  |  |  |  |
| `SequencerTimelineOverlay` | N/A editor |  |  |  |  |  |  |  |  |  |
| `SequencerCacheOverlay` | N/A editor |  |  |  |  |  |  |  |  |  |
| `SpaceSeq` | N/A editor |  |  |  |  |  |  |  |  |  |
| `MaskSpaceInfo` | N/A editor |  |  |  |  |  |  |  |  |  |
| `FileSelectParams` | N/A editor |  |  |  |  |  |  |  |  |  |
| `FileAssetSelectParams` | N/A editor |  |  |  |  |  |  |  |  |  |
| `FileFolderHistory` | N/A editor |  |  |  |  |  |  |  |  |  |
| `SpaceFile` | N/A editor |  |  |  |  |  |  |  |  |  |
| `FileDirEntry` | N/A editor |  |  |  |  |  |  |  |  |  |
| `FileDirEntryArr` | N/A editor |  |  |  |  |  |  |  |  |  |
| `SpaceImageOverlay` | N/A editor |  |  |  |  |  |  |  |  |  |
| `SpaceImage` | N/A editor |  |  |  |  |  |  |  |  |  |
| `SpaceText` | N/A editor |  |  |  |  |  |  |  |  |  |
| `Script` | N/A editor |  |  |  |  |  |  |  |  |  |
| `SpaceScript` | N/A editor |  |  |  |  |  |  |  |  |  |
| `bNodeTreePath` | N/A editor |  |  |  |  |  |  |  |  |  |
| `SpaceNodeOverlay` | N/A editor |  |  |  |  |  |  |  |  |  |
| `SpaceNode` | N/A editor |  |  |  |  |  |  |  |  |  |
| `ConsoleLine` | N/A editor |  |  |  |  |  |  |  |  |  |
| `SpaceConsole` | N/A editor |  |  |  |  |  |  |  |  |  |
| `SpaceUserPref` | N/A editor |  |  |  |  |  |  |  |  |  |
| `SpaceClipOverlay` | N/A editor |  |  |  |  |  |  |  |  |  |
| `SpaceClip` | N/A editor |  |  |  |  |  |  |  |  |  |
| `SpaceTopBar` | N/A editor |  |  |  |  |  |  |  |  |  |
| `SpaceStatusBar` | N/A editor |  |  |  |  |  |  |  |  |  |
| `SpreadsheetColumnID` | N/A editor |  |  |  |  |  |  |  |  |  |
| `SpreadsheetColumn` | N/A editor |  |  |  |  |  |  |  |  |  |
| `SpreadsheetInstanceID` | N/A editor |  |  |  |  |  |  |  |  |  |
| `SpreadsheetTableID` | N/A editor |  |  |  |  |  |  |  |  |  |
| `SpreadsheetBundlePathElem` | N/A editor |  |  |  |  |  |  |  |  |  |
| `SpreadsheetBundleTreeViewPath` | N/A editor |  |  |  |  |  |  |  |  |  |
| `SpreadsheetTableIDGeometry` | N/A editor |  |  |  |  |  |  |  |  |  |
| `SpreadsheetTable` | N/A editor |  |  |  |  |  |  |  |  |  |
| `SpaceSpreadsheet` | N/A editor |  |  |  |  |  |  |  |  |  |
| `SpreadsheetRowFilter` | N/A editor |  |  |  |  |  |  |  |  |  |
| `SpaceProject` | N/A editor |  |  |  |  |  |  |  |  |  |

### `DNA_speaker_types.h`

| DNA struct | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `Speaker` | no |  |  |  |  |  |  |  |  |  |

### `DNA_text_types.h`

| DNA struct | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `TextLine` | no |  |  |  |  |  |  |  |  |  |
| `Text` | no |  |  |  |  |  |  |  |  |  |

### `DNA_texture_types.h`

| DNA struct | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `MTex` | yes |  |  |  |  |  |  |  |  |  |
| `Tex_Runtime` | no |  |  |  |  |  |  |  |  |  |
| `Tex` | yes |  |  |  |  |  |  |  |  |  |
| `TexMapping` | yes |  |  |  |  |  |  |  |  |  |
| `ColorMapping` | no |  |  |  |  |  |  |  |  |  |

### `DNA_theme_types.h`

| DNA struct | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `uiFont` | N/A editor |  |  |  |  |  |  |  |  |  |
| `uiFontStyle` | N/A editor |  |  |  |  |  |  |  |  |  |
| `uiStyle` | N/A editor |  |  |  |  |  |  |  |  |  |
| `ThemeRegionsAssetShelf` | N/A editor |  |  |  |  |  |  |  |  |  |
| `ThemeRegionsChannels` | N/A editor |  |  |  |  |  |  |  |  |  |
| `ThemeRegionsScrubbing` | N/A editor |  |  |  |  |  |  |  |  |  |
| `ThemeRegionsSidebars` | N/A editor |  |  |  |  |  |  |  |  |  |
| `ThemeRegions` | N/A editor |  |  |  |  |  |  |  |  |  |
| `ThemeCommonAnim` | N/A editor |  |  |  |  |  |  |  |  |  |
| `ThemeCommonCurves` | N/A editor |  |  |  |  |  |  |  |  |  |
| `ThemeCommon` | N/A editor |  |  |  |  |  |  |  |  |  |
| `uiWidgetColors` | N/A editor |  |  |  |  |  |  |  |  |  |
| `uiWidgetStateColors` | N/A editor |  |  |  |  |  |  |  |  |  |
| `ThemeUI` | N/A editor |  |  |  |  |  |  |  |  |  |
| `ThemeSpace` | N/A editor |  |  |  |  |  |  |  |  |  |
| `ThemeWireColor` | N/A editor |  |  |  |  |  |  |  |  |  |
| `ThemeCollectionColor` | N/A editor |  |  |  |  |  |  |  |  |  |
| `ThemeStripColor` | N/A editor |  |  |  |  |  |  |  |  |  |
| `bTheme` | N/A editor |  |  |  |  |  |  |  |  |  |

### `DNA_tracking_types.h`

| DNA struct | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `MovieReconstructedCamera` | no |  |  |  |  |  |  |  |  |  |
| `MovieTrackingCamera` | no |  |  |  |  |  |  |  |  |  |
| `MovieTrackingMarker` | no |  |  |  |  |  |  |  |  |  |
| `MovieTrackingTrack` | no |  |  |  |  |  |  |  |  |  |
| `MovieTrackingPlaneMarker` | no |  |  |  |  |  |  |  |  |  |
| `MovieTrackingPlaneTrack` | no |  |  |  |  |  |  |  |  |  |
| `MovieTrackingSettings` | no |  |  |  |  |  |  |  |  |  |
| `MovieTrackingStabilization` | no |  |  |  |  |  |  |  |  |  |
| `MovieTrackingReconstruction` | no |  |  |  |  |  |  |  |  |  |
| `MovieTrackingObject` | no |  |  |  |  |  |  |  |  |  |
| `MovieTrackingStats` | no |  |  |  |  |  |  |  |  |  |
| `MovieTrackingDopesheetChannel` | no |  |  |  |  |  |  |  |  |  |
| `MovieTrackingDopesheetCoverageSegment` | no |  |  |  |  |  |  |  |  |  |
| `MovieTrackingDopesheet` | no |  |  |  |  |  |  |  |  |  |
| `MovieTracking` | no |  |  |  |  |  |  |  |  |  |

### `DNA_userdef_types.h`

| DNA struct | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `bAddon` | N/A editor |  |  |  |  |  |  |  |  |  |
| `bPathCompare` | N/A editor |  |  |  |  |  |  |  |  |  |
| `bUserMenu` | N/A editor |  |  |  |  |  |  |  |  |  |
| `bUserMenuItem` | N/A editor |  |  |  |  |  |  |  |  |  |
| `bUserMenuItem_Op` | N/A editor |  |  |  |  |  |  |  |  |  |
| `bUserMenuItem_Menu` | N/A editor |  |  |  |  |  |  |  |  |  |
| `bUserMenuItem_Prop` | N/A editor |  |  |  |  |  |  |  |  |  |
| `bUserAssetLibrary` | N/A editor |  |  |  |  |  |  |  |  |  |
| `bUserExtensionRepo` | N/A editor |  |  |  |  |  |  |  |  |  |
| `SolidLight` | N/A editor |  |  |  |  |  |  |  |  |  |
| `WalkNavigation` | N/A editor |  |  |  |  |  |  |  |  |  |
| `XrNavigation` | N/A editor |  |  |  |  |  |  |  |  |  |
| `UserDef_Runtime` | N/A editor |  |  |  |  |  |  |  |  |  |
| `UserDef_SpaceData` | N/A editor |  |  |  |  |  |  |  |  |  |
| `UserDef_FileSpaceData` | N/A editor |  |  |  |  |  |  |  |  |  |
| `UserDef_TempWinBounds` | N/A editor |  |  |  |  |  |  |  |  |  |
| `UserDef_Experimental` | N/A editor |  |  |  |  |  |  |  |  |  |
| `bUserScriptDirectory` | N/A editor |  |  |  |  |  |  |  |  |  |
| `bUserAssetShelfSettings` | N/A editor |  |  |  |  |  |  |  |  |  |
| `UserDef` | N/A editor |  |  |  |  |  |  |  |  |  |

### `DNA_uuid_types.h`

| DNA struct | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `bUUID` | no |  |  |  |  |  |  |  |  |  |

### `DNA_vec_types.h`

| DNA struct | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `vec2s` | no |  |  |  |  |  |  |  |  |  |
| `vec2f` | no |  |  |  |  |  |  |  |  |  |
| `vec2i` | no |  |  |  |  |  |  |  |  |  |
| `vec2d` | no |  |  |  |  |  |  |  |  |  |
| `vec3i` | no |  |  |  |  |  |  |  |  |  |
| `vec3f` | no |  |  |  |  |  |  |  |  |  |
| `vec3d` | no |  |  |  |  |  |  |  |  |  |
| `vec4i` | no |  |  |  |  |  |  |  |  |  |
| `vec4f` | no |  |  |  |  |  |  |  |  |  |
| `mat4x4f` | no |  |  |  |  |  |  |  |  |  |
| `vec4d` | no |  |  |  |  |  |  |  |  |  |
| `rcti` | no |  |  |  |  |  |  |  |  |  |
| `rctf` | no |  |  |  |  |  |  |  |  |  |
| `DualQuat` | no |  |  |  |  |  |  |  |  |  |

### `DNA_vfont_types.h`

| DNA struct | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `VFont` | no |  |  |  |  |  |  |  |  |  |

### `DNA_view2d_types.h`

| DNA struct | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `View2D` | N/A editor |  |  |  |  |  |  |  |  |  |

### `DNA_view3d_types.h`

| DNA struct | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `RegionView3D` | N/A editor |  |  |  |  |  |  |  |  |  |
| `View3DCursor` | N/A editor |  |  |  |  |  |  |  |  |  |
| `View3DShading` | N/A editor |  |  |  |  |  |  |  |  |  |
| `View3DOverlay` | N/A editor |  |  |  |  |  |  |  |  |  |
| `View3D_Runtime` | N/A editor |  |  |  |  |  |  |  |  |  |
| `View3D` | N/A editor |  |  |  |  |  |  |  |  |  |

### `DNA_viewer_path_types.h`

| DNA struct | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `ViewerPathElem` | no |  |  |  |  |  |  |  |  |  |
| `IDViewerPathElem` | no |  |  |  |  |  |  |  |  |  |
| `ModifierViewerPathElem` | no |  |  |  |  |  |  |  |  |  |
| `GroupNodeViewerPathElem` | no |  |  |  |  |  |  |  |  |  |
| `SimulationZoneViewerPathElem` | no |  |  |  |  |  |  |  |  |  |
| `RepeatZoneViewerPathElem` | no |  |  |  |  |  |  |  |  |  |
| `ForeachGeometryElementZoneViewerPathElem` | no |  |  |  |  |  |  |  |  |  |
| `ViewerNodeViewerPathElem` | no |  |  |  |  |  |  |  |  |  |
| `EvaluateClosureNodeViewerPathElem` | no |  |  |  |  |  |  |  |  |  |
| `ViewerPath` | no |  |  |  |  |  |  |  |  |  |

### `DNA_volume_types.h`

| DNA struct | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `VolumeDisplay` | no |  |  |  |  |  |  |  |  |  |
| `VolumeRender` | no |  |  |  |  |  |  |  |  |  |
| `Volume` | no |  |  |  |  |  |  |  |  |  |

### `DNA_windowmanager_types.h`

| DNA struct | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `ReportTimerInfo` | N/A editor |  |  |  |  |  |  |  |  |  |
| `wmXrData` | N/A editor |  |  |  |  |  |  |  |  |  |
| `wmWindowManager` | N/A editor |  |  |  |  |  |  |  |  |  |
| `wmWindow` | N/A editor |  |  |  |  |  |  |  |  |  |
| `wmOperatorTypeMacro` | N/A editor |  |  |  |  |  |  |  |  |  |
| `wmKeyMapItem` | N/A editor |  |  |  |  |  |  |  |  |  |
| `wmKeyMapDiffItem` | N/A editor |  |  |  |  |  |  |  |  |  |
| `wmKeyMap` | N/A editor |  |  |  |  |  |  |  |  |  |
| `wmKeyConfigPref` | N/A editor |  |  |  |  |  |  |  |  |  |
| `wmKeyConfig` | N/A editor |  |  |  |  |  |  |  |  |  |
| `wmOperator` | N/A editor |  |  |  |  |  |  |  |  |  |

### `DNA_workspace_types.h`

| DNA struct | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `bToolRef_Runtime` | N/A editor |  |  |  |  |  |  |  |  |  |
| `bToolRef` | N/A editor |  |  |  |  |  |  |  |  |  |
| `WorkSpaceLayout` | N/A editor |  |  |  |  |  |  |  |  |  |
| `wmOwnerID` | N/A editor |  |  |  |  |  |  |  |  |  |
| `WorkSpace` | N/A editor |  |  |  |  |  |  |  |  |  |
| `WorkSpaceDataRelation` | N/A editor |  |  |  |  |  |  |  |  |  |
| `WorkSpaceInstanceHook` | N/A editor |  |  |  |  |  |  |  |  |  |

### `DNA_world_types.h`

| DNA struct | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `World` | yes |  |  |  |  |  |  |  |  |  |

### `DNA_xr_types.h`

| DNA struct | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `XrSessionSettings` | N/A editor |  |  |  |  |  |  |  |  |  |
| `XrComponentPath` | N/A editor |  |  |  |  |  |  |  |  |  |
| `XrActionMapBinding` | N/A editor |  |  |  |  |  |  |  |  |  |
| `XrUserPath` | N/A editor |  |  |  |  |  |  |  |  |  |
| `XrActionMapItem` | N/A editor |  |  |  |  |  |  |  |  |  |
| `XrActionMap` | N/A editor |  |  |  |  |  |  |  |  |  |

### `DNA_ID.h`

| DNA struct | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `IDPropertyUIData` | no |  |  |  |  |  |  |  |  |  |
| `IDPropertyUIDataEnumItem` | no |  |  |  |  |  |  |  |  |  |
| `IDPropertyUIDataInt` | no |  |  |  |  |  |  |  |  |  |
| `IDPropertyUIDataBool` | no |  |  |  |  |  |  |  |  |  |
| `IDPropertyUIDataFloat` | no |  |  |  |  |  |  |  |  |  |
| `IDPropertyUIDataString` | no |  |  |  |  |  |  |  |  |  |
| `IDPropertyUIDataID` | no |  |  |  |  |  |  |  |  |  |
| `IDPropertyData` | yes |  |  |  |  |  |  |  |  |  |
| `IDProperty` | yes |  |  |  |  |  |  |  |  |  |
| `IDOverrideLibraryPropertyOperation` | no |  |  |  |  |  |  |  |  |  |
| `IDOverrideLibraryProperty` | no |  |  |  |  |  |  |  |  |  |
| `IDOverrideLibrary` | no |  |  |  |  |  |  |  |  |  |
| `IDHash` | no |  |  |  |  |  |  |  |  |  |
| `ID` | yes |  |  |  |  |  |  |  |  |  |
| `Library` | yes |  |  |  |  |  |  |  |  |  |
| `LibraryWeakReference` | no |  |  |  |  |  |  |  |  |  |
| `PreviewImage` | no |  |  |  |  |  |  |  |  |  |

### `DNA_listBase.h`

| DNA struct | Arris Convert | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|------------|---------------|---|---|---|---|---|---|---|---|---|
| `Link` | no |  |  |  |  |  |  |  |  |  |
| `LinkData` | no |  |  |  |  |  |  |  |  |  |
| `ListBase` | yes |  |  |  |  |  |  |  |  |  |

---

## 7. Counts

- DNA structs parsed: **1023**
- Arris `Convert<*>` specializations: **125** (plus Light via Lamp rename)
- ID datablocks listed: **39**
- Modifier enum entries: **87**

Not listed field-by-field: compositor/sequencer/tracking/nla-fmodifiers/UI. Those structs appear in §6 as Convert `no` / N/A.
Depsgraph RNA/intern and RNA/DNA defaults: §8 and §9 (not omitted).
Omit / Host consume: §0; documented Host invent exceptions: §9.5.

## 8. Depsgraph (RNA + intern + eval products)

Depsgraph is **runtime**. It is not an SDNA datablock in the `.blend` (only a `struct Depsgraph *` pointer on Scene / modifiers). RNA `bpy.types.Depsgraph*` and intern `blender::deg::*` still exist in Blender and are listed here with Arris status. Evaluated arrays (`object_instances`, `DupliObject`, `pathcache`) are Host/`hostEval` or DNA `particles[]` / `HairKey` / PointCache path when those keys are Present.

### 8.1 RNA `bpy.types` (makesrna `rna_depsgraph.cc`)

#### `Depsgraph`

| Kind | Name | RNA type / extra | Arris | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| `prop` | `mode` | PROP_ENUM | unread (runtime graph); DNA Scene/ViewLayer separate |  |  |  |  |  |  |  |  |  |
| `func` | `debug_relations_graphviz` | FunctionRNA | unread |  |  |  |  |  |  |  |  |  |
| `arg` | `debug_relations_graphviz.dot_graph` | string | unread (function argument; RNA default only for `id_type_updated.updated=false`) |  |  |  |  |  |  |  |  |  |
| `func` | `debug_stats_gnuplot` | FunctionRNA | unread |  |  |  |  |  |  |  |  |  |
| `func` | `debug_tag_update` | FunctionRNA | unread |  |  |  |  |  |  |  |  |  |
| `func` | `debug_stats` | FunctionRNA | unread |  |  |  |  |  |  |  |  |  |
| `arg` | `debug_stats.result` | string | unread (function argument; RNA default only for `id_type_updated.updated=false`) |  |  |  |  |  |  |  |  |  |
| `func` | `update` | FunctionRNA | unread |  |  |  |  |  |  |  |  |  |
| `prop` | `scene` | PROP_POINTER PROP_NONE | unread (runtime graph); DNA Scene/ViewLayer separate |  |  |  |  |  |  |  |  |  |
| `prop` | `view_layer` | PROP_POINTER PROP_NONE | unread (runtime graph); DNA Scene/ViewLayer separate |  |  |  |  |  |  |  |  |  |
| `func` | `id_eval_get` | FunctionRNA | unread |  |  |  |  |  |  |  |  |  |
| `arg` | `id_eval_get.id_eval` | pointer | unread (function argument; RNA default only for `id_type_updated.updated=false`) |  |  |  |  |  |  |  |  |  |
| `func` | `id_type_updated` | FunctionRNA | unread |  |  |  |  |  |  |  |  |  |
| `arg` | `id_type_updated.id_type` | enum | unread (function argument; RNA default only for `id_type_updated.updated=false`) |  |  |  |  |  |  |  |  |  |
| `prop` | `scene_eval` | PROP_POINTER PROP_NONE | unread (eval copies) |  |  |  |  |  |  |  |  |  |
| `prop` | `view_layer_eval` | PROP_POINTER PROP_NONE | unread (eval copies) |  |  |  |  |  |  |  |  |  |
| `prop` | `ids` | PROP_COLLECTION PROP_NONE | unread (eval copies) |  |  |  |  |  |  |  |  |  |
| `prop` | `objects` | PROP_COLLECTION PROP_NONE | unread (eval copies) |  |  |  |  |  |  |  |  |  |
| `prop` | `object_instances` | PROP_COLLECTION PROP_NONE | unread arrays; sidecar hostEval when particles[] NULL |  |  |  |  |  |  |  |  |  |
| `prop` | `updates` | PROP_COLLECTION PROP_NONE | unread |  |  |  |  |  |  |  |  |  |


#### `DepsgraphObjectInstance`

| Kind | Name | RNA type / extra | Arris | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| `prop` | `object` | PROP_POINTER PROP_NONE | unread; Host hostEval / DNA particles[] / HairKeys / PointCache |  |  |  |  |  |  |  |  |  |
| `prop` | `show_self` | PROP_BOOLEAN PROP_NONE | unread; Host hostEval / DNA particles[] / HairKeys / PointCache |  |  |  |  |  |  |  |  |  |
| `prop` | `show_particles` | PROP_BOOLEAN PROP_NONE | unread; Host hostEval / DNA particles[] / HairKeys / PointCache |  |  |  |  |  |  |  |  |  |
| `prop` | `is_instance` | PROP_BOOLEAN PROP_NONE | unread; Host hostEval / DNA particles[] / HairKeys / PointCache |  |  |  |  |  |  |  |  |  |
| `prop` | `instance_object` | PROP_POINTER PROP_NONE | unread; Host hostEval / DNA particles[] / HairKeys / PointCache |  |  |  |  |  |  |  |  |  |
| `prop` | `parent` | PROP_POINTER PROP_NONE | unread; Host hostEval / DNA particles[] / HairKeys / PointCache |  |  |  |  |  |  |  |  |  |
| `prop` | `particle_system` | PROP_POINTER PROP_NONE | unread; Host hostEval / DNA particles[] / HairKeys / PointCache |  |  |  |  |  |  |  |  |  |
| `prop` | `persistent_id` | PROP_INT PROP_NONE | unread; Host hostEval / DNA particles[] / HairKeys / PointCache |  |  |  |  |  |  |  |  |  |
| `prop` | `random_id` | PROP_INT PROP_UNSIGNED | unread; Host hostEval / DNA particles[] / HairKeys / PointCache |  |  |  |  |  |  |  |  |  |
| `prop` | `matrix_world` | PROP_FLOAT PROP_MATRIX | unread; Host hostEval / DNA particles[] / HairKeys / PointCache |  |  |  |  |  |  |  |  |  |
| `prop` | `orco` | PROP_FLOAT PROP_TRANSLATION | unread; Host hostEval / DNA particles[] / HairKeys / PointCache |  |  |  |  |  |  |  |  |  |
| `prop` | `uv` | PROP_FLOAT PROP_NONE | unread; Host hostEval / DNA particles[] / HairKeys / PointCache |  |  |  |  |  |  |  |  |  |


#### `DepsgraphUpdate`

| Kind | Name | RNA type / extra | Arris | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| `prop` | `id` | PROP_POINTER PROP_NONE | unread |  |  |  |  |  |  |  |  |  |
| `prop` | `is_updated_transform` | PROP_BOOLEAN PROP_NONE | unread |  |  |  |  |  |  |  |  |  |
| `prop` | `is_updated_geometry` | PROP_BOOLEAN PROP_NONE | unread |  |  |  |  |  |  |  |  |  |
| `prop` | `is_updated_shading` | PROP_BOOLEAN PROP_NONE | unread |  |  |  |  |  |  |  |  |  |


### 8.2 Intern `blender::deg::Depsgraph` members (`depsgraph/intern/depsgraph.hh`)

| Member | Type / default | Arris | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|---|---|---|---|---|---|---|---|---|---|---|---|
| `build_allocator` | LinearAllocator<> | unread (not in .blend SDNA as evaluated graph) |  |  |  |  |  |  |  |  |  |
| `id_nodes` | IDDepsNodes | unread (not in .blend SDNA as evaluated graph) |  |  |  |  |  |  |  |  |  |
| `time_source` | TimeSourceNode * | unread (not in .blend SDNA as evaluated graph) |  |  |  |  |  |  |  |  |  |
| `has_animated_visibility` | bool | unread (not in .blend SDNA as evaluated graph) |  |  |  |  |  |  |  |  |  |
| `need_update_relations` | bool | unread (not in .blend SDNA as evaluated graph) |  |  |  |  |  |  |  |  |  |
| `need_update_nodes_visibility` | bool | unread (not in .blend SDNA as evaluated graph) |  |  |  |  |  |  |  |  |  |
| `need_tag_id_on_graph_visibility_update` | bool | unread (not in .blend SDNA as evaluated graph) |  |  |  |  |  |  |  |  |  |
| `need_tag_id_on_graph_visibility_time_update` | bool | unread (not in .blend SDNA as evaluated graph) |  |  |  |  |  |  |  |  |  |
| `id_type_updated[INDEX_ID_MAX]` | char | unread (not in .blend SDNA as evaluated graph) |  |  |  |  |  |  |  |  |  |
| `id_type_updated_backup[INDEX_ID_MAX]` | char | unread (not in .blend SDNA as evaluated graph) |  |  |  |  |  |  |  |  |  |
| `id_type_exist[INDEX_ID_MAX]` | char | unread (not in .blend SDNA as evaluated graph) |  |  |  |  |  |  |  |  |  |
| `entry_tags` | Set<OperationNode *> | unread (not in .blend SDNA as evaluated graph) |  |  |  |  |  |  |  |  |  |
| `operations` | OperationNodes | unread (not in .blend SDNA as evaluated graph) |  |  |  |  |  |  |  |  |  |
| `lock` | SpinLock | unread (not in .blend SDNA as evaluated graph) |  |  |  |  |  |  |  |  |  |
| `bmain` | Main * | unread graph; DNA Scene/ViewLayer imported separately |  |  |  |  |  |  |  |  |  |
| `scene` | Scene * | unread graph; DNA Scene/ViewLayer imported separately |  |  |  |  |  |  |  |  |  |
| `view_layer` | ViewLayer * | unread graph; DNA Scene/ViewLayer imported separately |  |  |  |  |  |  |  |  |  |
| `mode` | eEvaluationMode | unread graph; DNA Scene/ViewLayer imported separately |  |  |  |  |  |  |  |  |  |
| `frame` | float | unread eval time; DNA RenderData fps is separate Presence |  |  |  |  |  |  |  |  |  |
| `ctime` | float | unread eval time; DNA RenderData fps is separate Presence |  |  |  |  |  |  |  |  |  |
| `scene_cow` | Scene * | unread (not in .blend SDNA as evaluated graph) |  |  |  |  |  |  |  |  |  |
| `is_active` | bool | unread (not in .blend SDNA as evaluated graph) |  |  |  |  |  |  |  |  |  |
| `use_visibility_optimization` | bool | unread (not in .blend SDNA as evaluated graph) |  |  |  |  |  |  |  |  |  |
| `debug` | DepsgraphDebug | unread (not in .blend SDNA as evaluated graph) |  |  |  |  |  |  |  |  |  |
| `is_evaluating` | bool | unread (not in .blend SDNA as evaluated graph) |  |  |  |  |  |  |  |  |  |
| `is_render_pipeline_depsgraph` | bool | unread (not in .blend SDNA as evaluated graph) |  |  |  |  |  |  |  |  |  |
| `use_editors_update` | bool | unread (not in .blend SDNA as evaluated graph) |  |  |  |  |  |  |  |  |  |
| `light_linking_cache` | light_linking::Cache | unread (not in .blend SDNA as evaluated graph) |  |  |  |  |  |  |  |  |  |
| `update_count` | uint64_t | unread (not in .blend SDNA as evaluated graph) |  |  |  |  |  |  |  |  |  |
| `sync_writeback` | DepsgraphEvaluateSyncWriteback | unread (not in .blend SDNA as evaluated graph) |  |  |  |  |  |  |  |  |  |
| `sync_writeback_callbacks_mutex` | Mutex | unread (not in .blend SDNA as evaluated graph) |  |  |  |  |  |  |  |  |  |


### 8.3 `eEvaluationMode` (`DEG_depsgraph.hh`)

| Enumerator | Value | Arris | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|---|---|---|---|---|---|---|---|---|---|---|---|
| `DAG_EVAL_VIEWPORT` | 0 | unread |  |  |  |  |  |  |  |  |  |
| `DAG_EVAL_RENDER` | 1 | unread |  |  |  |  |  |  |  |  |  |


### 8.4 `deg::NodeType` (`deg_node.hh`)

| NodeType | Arris | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|---|---|---|---|---|---|---|---|---|---|---|
| `UNDEFINED` | unread intern |  |  |  |  |  |  |  |  |  |
| `OPERATION` | unread intern |  |  |  |  |  |  |  |  |  |
| `TIMESOURCE` | unread intern |  |  |  |  |  |  |  |  |  |
| `ID_REF` | unread intern |  |  |  |  |  |  |  |  |  |
| `PARAMETERS` | unread intern |  |  |  |  |  |  |  |  |  |
| `ANIMATION` | unread intern |  |  |  |  |  |  |  |  |  |
| `TRANSFORM` | unread intern; DNA Object TRS typed |  |  |  |  |  |  |  |  |  |
| `GEOMETRY` | unread intern; DNA Mesh typed |  |  |  |  |  |  |  |  |  |
| `SEQUENCER` | unread intern |  |  |  |  |  |  |  |  |  |
| `COMPOSITOR` | unread intern |  |  |  |  |  |  |  |  |  |
| `LAYER_COLLECTIONS` | unread intern |  |  |  |  |  |  |  |  |  |
| `COPY_ON_EVAL` | unread intern |  |  |  |  |  |  |  |  |  |
| `OBJECT_FROM_LAYER` | unread intern |  |  |  |  |  |  |  |  |  |
| `HIERARCHY` | unread intern |  |  |  |  |  |  |  |  |  |
| `AUDIO` | unread intern |  |  |  |  |  |  |  |  |  |
| `ARMATURE` | unread intern |  |  |  |  |  |  |  |  |  |
| `GENERIC_DATABLOCK` | unread intern |  |  |  |  |  |  |  |  |  |
| `SCENE` | unread intern |  |  |  |  |  |  |  |  |  |
| `VISIBILITY` | unread intern |  |  |  |  |  |  |  |  |  |
| `EVAL_POSE` | unread intern |  |  |  |  |  |  |  |  |  |
| `BONE` | unread intern |  |  |  |  |  |  |  |  |  |
| `PARTICLE_SYSTEM` | unread intern; DNA ParticleSystem/Settings sidecar when Present |  |  |  |  |  |  |  |  |  |
| `PARTICLE_SETTINGS` | unread intern; DNA ParticleSystem/Settings sidecar when Present |  |  |  |  |  |  |  |  |  |
| `SHADING` | unread intern; DNA Material/nodetree sidecar |  |  |  |  |  |  |  |  |  |
| `POINT_CACHE` | unread intern; DNA PointCache path sidecar when Present |  |  |  |  |  |  |  |  |  |
| `IMAGE_ANIMATION` | unread intern |  |  |  |  |  |  |  |  |  |
| `CACHE` | unread intern |  |  |  |  |  |  |  |  |  |
| `BATCH_CACHE` | unread intern |  |  |  |  |  |  |  |  |  |
| `INSTANCING` | unread intern; Host hostEval / Dupli |  |  |  |  |  |  |  |  |  |
| `SYNCHRONIZATION` | unread intern |  |  |  |  |  |  |  |  |  |
| `NTREE_OUTPUT` | unread intern |  |  |  |  |  |  |  |  |  |
| `NTREE_GEOMETRY_PREPROCESS` | unread intern |  |  |  |  |  |  |  |  |  |
| `NUM_TYPES` | unread intern |  |  |  |  |  |  |  |  |  |


### 8.5 `deg::Node` / `IDNode` / `Relation` members

#### `Node`

| Member | Type / default | Arris | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|---|---|---|---|---|---|---|---|---|---|---|---|
| `type` | NodeType | unread intern |  |  |  |  |  |  |  |  |  |
| `type_name` | const char * | unread intern |  |  |  |  |  |  |  |  |  |
| `id_recalc_tag` | int | unread intern |  |  |  |  |  |  |  |  |  |
| `current_time` | double | unread intern |  |  |  |  |  |  |  |  |  |
| `type` | NodeType | unread intern |  |  |  |  |  |  |  |  |  |
| `inlinks` | Relations | unread intern |  |  |  |  |  |  |  |  |  |
| `outlinks` | Relations | unread intern |  |  |  |  |  |  |  |  |  |
| `stats` | Stats | unread intern |  |  |  |  |  |  |  |  |  |
| `custom_flags` | int | unread intern |  |  |  |  |  |  |  |  |  |


#### `IDNode`

| Member | Type / default | Arris | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|---|---|---|---|---|---|---|---|---|---|---|---|
| `type` | NodeType | unread intern (id_cow = eval copy) |  |  |  |  |  |  |  |  |  |
| `name` | StringRef | unread intern (id_cow = eval copy) |  |  |  |  |  |  |  |  |  |
| `id_type` | ID_Type | unread intern (id_cow = eval copy) |  |  |  |  |  |  |  |  |  |
| `id_orig` | ID * | unread intern (id_cow = eval copy) |  |  |  |  |  |  |  |  |  |
| `id_orig_session_uid` | uint | unread intern (id_cow = eval copy) |  |  |  |  |  |  |  |  |  |
| `id_cow` | ID * | unread intern (id_cow = eval copy) |  |  |  |  |  |  |  |  |  |
| `components` | Map< ComponentNode *> | unread intern (id_cow = eval copy) |  |  |  |  |  |  |  |  |  |
| `eval_flags` | uint32_t | unread intern (id_cow = eval copy) |  |  |  |  |  |  |  |  |  |
| `previous_eval_flags` | uint32_t | unread intern (id_cow = eval copy) |  |  |  |  |  |  |  |  |  |
| `customdata_masks` | DEGCustomDataMeshMasks | unread intern (id_cow = eval copy) |  |  |  |  |  |  |  |  |  |
| `previous_customdata_masks` | DEGCustomDataMeshMasks | unread intern (id_cow = eval copy) |  |  |  |  |  |  |  |  |  |
| `linked_state` | eDepsNode_LinkedState_Type | unread intern (id_cow = eval copy) |  |  |  |  |  |  |  |  |  |
| `is_visible_on_build` | bool | unread intern (id_cow = eval copy) |  |  |  |  |  |  |  |  |  |
| `is_enabled_on_eval` | bool | unread intern (id_cow = eval copy) |  |  |  |  |  |  |  |  |  |
| `is_collection_fully_expanded` | bool | unread intern (id_cow = eval copy) |  |  |  |  |  |  |  |  |  |
| `has_base` | bool | unread intern (id_cow = eval copy) |  |  |  |  |  |  |  |  |  |
| `is_user_modified` | bool | unread intern (id_cow = eval copy) |  |  |  |  |  |  |  |  |  |
| `is_cow_explicitly_tagged` | bool | unread intern (id_cow = eval copy) |  |  |  |  |  |  |  |  |  |
| `id_cow_recalc_backup` | int | unread intern (id_cow = eval copy) |  |  |  |  |  |  |  |  |  |
| `visible_components_mask` | IDComponentsMask | unread intern (id_cow = eval copy) |  |  |  |  |  |  |  |  |  |
| `previously_visible_components_mask` | IDComponentsMask | unread intern (id_cow = eval copy) |  |  |  |  |  |  |  |  |  |


#### `Relation`

| Member | Type / default | Arris | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|---|---|---|---|---|---|---|---|---|---|---|---|
| `from` | Node * | unread intern |  |  |  |  |  |  |  |  |  |
| `to` | Node * | unread intern |  |  |  |  |  |  |  |  |  |
| `name` | const char * | unread intern |  |  |  |  |  |  |  |  |  |
| `flag` | 0 | unread intern |  |  |  |  |  |  |  |  |  |


#### `RelationFlag`

| Flag | Arris | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|---|---|---|---|---|---|---|---|---|---|---|
| `RELATION_FLAG_CYCLIC` | unread intern |  |  |  |  |  |  |  |  |  |
| `RELATION_FLAG_NO_FLUSH` | unread intern |  |  |  |  |  |  |  |  |  |
| `RELATION_FLAG_FLUSH_USER_EDIT_ONLY` | unread intern |  |  |  |  |  |  |  |  |  |
| `RELATION_FLAG_GODMODE` | unread intern |  |  |  |  |  |  |  |  |  |
| `RELATION_CHECK_BEFORE_ADD` | unread intern |  |  |  |  |  |  |  |  |  |
| `RELATION_NO_VISIBILITY_CHANGE` | unread intern |  |  |  |  |  |  |  |  |  |


### 8.6 `deg::OperationCode` (`deg_node_operation.hh`)

| OperationCode | Arris | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|---|---|---|---|---|---|---|---|---|---|---|
| `OPERATION` | unread intern |  |  |  |  |  |  |  |  |  |
| `ID_PROPERTY` | unread intern |  |  |  |  |  |  |  |  |  |
| `PARAMETERS_ENTRY` | unread intern |  |  |  |  |  |  |  |  |  |
| `PARAMETERS_EVAL` | unread intern |  |  |  |  |  |  |  |  |  |
| `PARAMETERS_EXIT` | unread intern |  |  |  |  |  |  |  |  |  |
| `VISIBILITY` | unread intern |  |  |  |  |  |  |  |  |  |
| `HIERARCHY` | unread intern |  |  |  |  |  |  |  |  |  |
| `ANIMATION_ENTRY` | unread intern |  |  |  |  |  |  |  |  |  |
| `ANIMATION_EVAL` | unread intern |  |  |  |  |  |  |  |  |  |
| `ANIMATION_EXIT` | unread intern |  |  |  |  |  |  |  |  |  |
| `DRIVER` | unread intern |  |  |  |  |  |  |  |  |  |
| `DRIVER_UNSHARE` | unread intern |  |  |  |  |  |  |  |  |  |
| `SCENE_EVAL` | unread intern |  |  |  |  |  |  |  |  |  |
| `AUDIO_ENTRY` | unread intern |  |  |  |  |  |  |  |  |  |
| `AUDIO_VOLUME` | unread intern |  |  |  |  |  |  |  |  |  |
| `OBJECT_FROM_LAYER_ENTRY` | unread intern |  |  |  |  |  |  |  |  |  |
| `OBJECT_BASE_FLAGS` | unread intern |  |  |  |  |  |  |  |  |  |
| `OBJECT_FROM_LAYER_EXIT` | unread intern |  |  |  |  |  |  |  |  |  |
| `DIMENSIONS` | unread intern |  |  |  |  |  |  |  |  |  |
| `TRANSFORM_INIT` | unread intern; DNA Object TRS typed |  |  |  |  |  |  |  |  |  |
| `TRANSFORM_LOCAL` | unread intern; DNA Object TRS typed |  |  |  |  |  |  |  |  |  |
| `TRANSFORM_PARENT` | unread intern; DNA Object TRS typed |  |  |  |  |  |  |  |  |  |
| `TRANSFORM_CONSTRAINTS` | unread intern; DNA Object TRS typed |  |  |  |  |  |  |  |  |  |
| `TRANSFORM_EVAL` | unread intern; DNA Object TRS typed |  |  |  |  |  |  |  |  |  |
| `TRANSFORM_SIMULATION_INIT` | unread intern; DNA Object TRS typed |  |  |  |  |  |  |  |  |  |
| `TRANSFORM_FINAL` | unread intern; DNA Object TRS typed |  |  |  |  |  |  |  |  |  |
| `RIGIDBODY_REBUILD` | unread intern |  |  |  |  |  |  |  |  |  |
| `RIGIDBODY_SIM` | unread intern |  |  |  |  |  |  |  |  |  |
| `RIGIDBODY_TRANSFORM_COPY` | unread intern |  |  |  |  |  |  |  |  |  |
| `GEOMETRY_EVAL_INIT` | unread intern |  |  |  |  |  |  |  |  |  |
| `MODIFIER` | unread intern; DNA modifiers as markers (no eval apply except listed) |  |  |  |  |  |  |  |  |  |
| `GEOMETRY_EVAL` | unread intern; DNA modifiers as markers (no eval apply except listed) |  |  |  |  |  |  |  |  |  |
| `GEOMETRY_EVAL_DONE` | unread intern |  |  |  |  |  |  |  |  |  |
| `GEOMETRY_SHAPEKEY` | unread intern |  |  |  |  |  |  |  |  |  |
| `LIGHT_PROBE_EVAL` | unread intern |  |  |  |  |  |  |  |  |  |
| `SPEAKER_EVAL` | unread intern |  |  |  |  |  |  |  |  |  |
| `SOUND_EVAL` | unread intern |  |  |  |  |  |  |  |  |  |
| `ARMATURE_EVAL` | unread intern |  |  |  |  |  |  |  |  |  |
| `POSE_INIT` | unread intern |  |  |  |  |  |  |  |  |  |
| `POSE_INIT_IK` | unread intern |  |  |  |  |  |  |  |  |  |
| `POSE_CLEANUP` | unread intern |  |  |  |  |  |  |  |  |  |
| `POSE_DONE` | unread intern |  |  |  |  |  |  |  |  |  |
| `POSE_IK_SOLVER` | unread intern |  |  |  |  |  |  |  |  |  |
| `POSE_SPLINE_IK_SOLVER` | unread intern |  |  |  |  |  |  |  |  |  |
| `BONE_LOCAL` | unread intern |  |  |  |  |  |  |  |  |  |
| `BONE_POSE_PARENT` | unread intern |  |  |  |  |  |  |  |  |  |
| `BONE_CONSTRAINTS` | unread intern |  |  |  |  |  |  |  |  |  |
| `BONE_READY` | unread intern |  |  |  |  |  |  |  |  |  |
| `BONE_DONE` | unread intern |  |  |  |  |  |  |  |  |  |
| `BONE_SEGMENTS` | unread intern |  |  |  |  |  |  |  |  |  |
| `BONE_VISIBILITY` | unread intern |  |  |  |  |  |  |  |  |  |
| `PARTICLE_SYSTEM_INIT` | unread intern; DNA Particle* sidecar when Present |  |  |  |  |  |  |  |  |  |
| `PARTICLE_SYSTEM_EVAL` | unread intern; DNA Particle* sidecar when Present |  |  |  |  |  |  |  |  |  |
| `PARTICLE_SYSTEM_DONE` | unread intern; DNA Particle* sidecar when Present |  |  |  |  |  |  |  |  |  |
| `PARTICLE_SETTINGS_INIT` | unread intern; DNA Particle* sidecar when Present |  |  |  |  |  |  |  |  |  |
| `PARTICLE_SETTINGS_EVAL` | unread intern; DNA Particle* sidecar when Present |  |  |  |  |  |  |  |  |  |
| `PARTICLE_SETTINGS_RESET` | unread intern; DNA Particle* sidecar when Present |  |  |  |  |  |  |  |  |  |
| `POINT_CACHE_RESET` | unread intern; DNA PointCache/CacheFile path sidecar |  |  |  |  |  |  |  |  |  |
| `FILE_CACHE_UPDATE` | unread intern; DNA PointCache/CacheFile path sidecar |  |  |  |  |  |  |  |  |  |
| `VIEW_LAYER_EVAL` | unread intern |  |  |  |  |  |  |  |  |  |
| `COPY_ON_EVAL` | unread intern |  |  |  |  |  |  |  |  |  |
| `SHADING` | unread intern; DNA Light/World/Material emit separate |  |  |  |  |  |  |  |  |  |
| `SHADING_DONE` | unread intern |  |  |  |  |  |  |  |  |  |
| `MATERIAL_UPDATE` | unread intern; DNA Light/World/Material emit separate |  |  |  |  |  |  |  |  |  |
| `LIGHT_UPDATE` | unread intern; DNA Light/World/Material emit separate |  |  |  |  |  |  |  |  |  |
| `WORLD_UPDATE` | unread intern; DNA Light/World/Material emit separate |  |  |  |  |  |  |  |  |  |
| `LIGHT_LINKING_UPDATE` | unread intern |  |  |  |  |  |  |  |  |  |
| `NTREE_OUTPUT` | unread intern |  |  |  |  |  |  |  |  |  |
| `NTREE_GEOMETRY_PREPROCESS` | unread intern |  |  |  |  |  |  |  |  |  |
| `GEOMETRY_SELECT_UPDATE` | unread intern |  |  |  |  |  |  |  |  |  |
| `MASK_ANIMATION` | unread intern |  |  |  |  |  |  |  |  |  |
| `MASK_EVAL` | unread intern |  |  |  |  |  |  |  |  |  |
| `MOVIECLIP_EVAL` | unread intern |  |  |  |  |  |  |  |  |  |
| `IMAGE_ANIMATION` | unread intern |  |  |  |  |  |  |  |  |  |
| `SYNCHRONIZE_TO_ORIGINAL` | unread intern |  |  |  |  |  |  |  |  |  |
| `GENERIC_DATABLOCK_UPDATE` | unread intern |  |  |  |  |  |  |  |  |  |
| `SEQUENCES_EVAL` | unread intern |  |  |  |  |  |  |  |  |  |
| `COMPOSITOR_EVAL` | unread intern |  |  |  |  |  |  |  |  |  |
| `INSTANCER` | unread intern; Host Dupli / hostEval |  |  |  |  |  |  |  |  |  |
| `INSTANCE` | unread intern; Host Dupli / hostEval |  |  |  |  |  |  |  |  |  |
| `INSTANCE_GEOMETRY` | unread intern; Host Dupli / hostEval |  |  |  |  |  |  |  |  |  |


### 8.7 `DupliObject` (`BKE_duplilist.hh`) — eval instance record

This is the per-instance TRS Blender fills from FACE/hair/collection Dupli. Not stored as SDNA in the `.blend`. Arris does not invent this array.

| Member | Type / default | Arris | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|---|---|---|---|---|---|---|---|---|---|---|---|
| `ob` | Object * | unread eval pointers; DNA Object/ParticleSystem ids typed/sidecar |  |  |  |  |  |  |  |  |  |
| `ob_data` | ID * | unread eval pointers; DNA Object/ParticleSystem ids typed/sidecar |  |  |  |  |  |  |  |  |  |
| `mat[4][4]` | float | unread eval; Host hostEval.orientsBlender=pathcache_pamat / DNA particles[] |  |  |  |  |  |  |  |  |  |
| `orco[3]` | float | unread eval; RNA DepsgraphObjectInstance.orco/uv |  |  |  |  |  |  |  |  |  |
| `uv[2]` | float | unread eval; RNA DepsgraphObjectInstance.orco/uv |  |  |  |  |  |  |  |  |  |
| `type` | short | unread eval |  |  |  |  |  |  |  |  |  |
| `no_draw` | char | unread eval |  |  |  |  |  |  |  |  |  |
| `level` | int8_t | unread eval |  |  |  |  |  |  |  |  |  |
| `preview_base_geometry` | const bke::GeometrySet * | unread eval |  |  |  |  |  |  |  |  |  |
| `preview_instance_index` | int | unread eval |  |  |  |  |  |  |  |  |  |
| `persistent_id[MAX_DUPLI_RECUR]` | int | unread eval |  |  |  |  |  |  |  |  |  |
| `random_id` | unsigned int | unread eval; Host may seed from DNA psys seed |  |  |  |  |  |  |  |  |  |
| `particle_system` | ParticleSystem * | unread eval pointers; DNA Object/ParticleSystem ids typed/sidecar |  |  |  |  |  |  |  |  |  |
| `instance_idx[4]` | int | unread eval |  |  |  |  |  |  |  |  |  |
| `instance_data[4]` | const bke::GeometrySet * | unread eval |  |  |  |  |  |  |  |  |  |


### 8.8 Particle eval products (`ParticleCacheKey`, runtime `pathcache`)

`ParticleCacheKey` lives in `BKE_particle.h` (not makesdna). `ParticleSystem.pathcache` / `childcache` are DNA-declared pointers that stay NULL on disk.

| Member | Type / default | Arris | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|---|---|---|---|---|---|---|---|---|---|---|---|
| `ParticleCacheKey.co[3]` | float | unread runtime pathcache |  |  |  |  |  |  |  |  |  |
| `ParticleCacheKey.vel[3]` | float | unread runtime pathcache |  |  |  |  |  |  |  |  |  |
| `ParticleCacheKey.rot[4]` | float | unread runtime pathcache |  |  |  |  |  |  |  |  |  |
| `ParticleCacheKey.col[3]` | float | unread runtime pathcache |  |  |  |  |  |  |  |  |  |
| `ParticleCacheKey.time` | float | unread runtime pathcache |  |  |  |  |  |  |  |  |  |
| `ParticleCacheKey.segments` | int | unread runtime pathcache |  |  |  |  |  |  |  |  |  |
| `ParticleSystem.pathcache` | runtime | unread; Host size*pathcache_len when arraysResolved=false |  |  |  |  |  |  |  |  |  |
| `ParticleSystem.childcache` | runtime | unread; Host size*pathcache_len when arraysResolved=false |  |  |  |  |  |  |  |  |  |
| `ParticleSystem.pathcachebufs` | runtime | unread; Host size*pathcache_len when arraysResolved=false |  |  |  |  |  |  |  |  |  |
| `ParticleSystem.childcachebufs` | runtime | unread; Host size*pathcache_len when arraysResolved=false |  |  |  |  |  |  |  |  |  |
| `HairKey.co[3]` | float | sidecar hairPaths when ParticleData.hair DATA Present (C14) |  |  |  |  |  |  |  |  |  |
| `HairKey.time` | float | sidecar hairPaths when ParticleData.hair DATA Present (C14) |  |  |  |  |  |  |  |  |  |
| `HairKey.weight` | float | sidecar hairPaths when ParticleData.hair DATA Present (C14) |  |  |  |  |  |  |  |  |  |
| `HairKey.editflag` | short | sidecar hairPaths when ParticleData.hair DATA Present (C14) |  |  |  |  |  |  |  |  |  |
| `HairKey.world_co[3]` | float | omit unless DNA Present (often eval-only) |  |  |  |  |  |  |  |  |  |
| `ParticleData.state` | ParticleKey | sidecar when particles[] DATA Present; omit if NULL (C13 hostEval) |  |  |  |  |  |  |  |  |  |
| `ParticleData.prev_state` | ParticleKey | sidecar when particles[] DATA Present; omit if NULL (C13 hostEval) |  |  |  |  |  |  |  |  |  |
| `ParticleData.hair` | nullptr | sidecar hairPaths[] when DATA Present |  |  |  |  |  |  |  |  |  |
| `ParticleData.keys` | nullptr | sidecar when particles[] DATA Present; omit if NULL (C13 hostEval) |  |  |  |  |  |  |  |  |  |
| `ParticleData.boid` | nullptr | sidecar when particles[] DATA Present; omit if NULL (C13 hostEval) |  |  |  |  |  |  |  |  |  |
| `ParticleData.totkey` | 0 | sidecar when particles[] DATA Present; omit if NULL (C13 hostEval) |  |  |  |  |  |  |  |  |  |
| `ParticleData.time` | 0 | sidecar when particles[] DATA Present; omit if NULL (C13 hostEval) |  |  |  |  |  |  |  |  |  |
| `ParticleData.lifetime` | 0 | sidecar when particles[] DATA Present; omit if NULL (C13 hostEval) |  |  |  |  |  |  |  |  |  |
| `ParticleData.dietime` | 0 | sidecar when particles[] DATA Present; omit if NULL (C13 hostEval) |  |  |  |  |  |  |  |  |  |
| `ParticleData.num` | 0 | sidecar when particles[] DATA Present; omit if NULL (C13 hostEval) |  |  |  |  |  |  |  |  |  |
| `ParticleData.num_dmcache` | 0 | sidecar when particles[] DATA Present; omit if NULL (C13 hostEval) |  |  |  |  |  |  |  |  |  |
| `ParticleData.fuv[4]` | {} | sidecar when particles[] DATA Present; omit if NULL (C13 hostEval) |  |  |  |  |  |  |  |  |  |
| `ParticleData.foffset` | 0 | sidecar when particles[] DATA Present; omit if NULL (C13 hostEval) |  |  |  |  |  |  |  |  |  |
| `ParticleData.size` | 0 | sidecar when particles[] DATA Present; omit if NULL (C13 hostEval) |  |  |  |  |  |  |  |  |  |
| `ParticleData.sphdensity` | 0 | sidecar when particles[] DATA Present; omit if NULL (C13 hostEval) |  |  |  |  |  |  |  |  |  |
| `ParticleData.hair_index` | 0 | sidecar when particles[] DATA Present; omit if NULL (C13 hostEval) |  |  |  |  |  |  |  |  |  |
| `ParticleData.flag` | {} | sidecar when particles[] DATA Present; omit if NULL (C13 hostEval) |  |  |  |  |  |  |  |  |  |
| `ParticleData.alive` | {} | sidecar hairPaths.alive[] when Present |  |  |  |  |  |  |  |  |  |


### 8.9 Public DEG API (`DEG_depsgraph.hh`) — functions / arguments

| API | Arguments | Arris | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|---|---|---|---|---|---|---|---|---|---|---|---|
| `DEG_graph_new` | Main *bmain, Scene *scene, ViewLayer *view_layer, eEvaluationMode mode | unread (Blender runtime API) |  |  |  |  |  |  |  |  |  |
| `DEG_graph_replace_owners` | Depsgraph *depsgraph, Main *bmain, Scene *scene, ViewLayer *view_layer | unread (Blender runtime API) |  |  |  |  |  |  |  |  |  |
| `DEG_graph_free` | Depsgraph *graph | unread (Blender runtime API) |  |  |  |  |  |  |  |  |  |
| `DEG_register_node_types` | (none) | unread (Blender runtime API) |  |  |  |  |  |  |  |  |  |
| `DEG_free_node_types` | (none) | unread (Blender runtime API) |  |  |  |  |  |  |  |  |  |
| `DEG_graph_tag_on_visible_update` | Depsgraph *depsgraph, bool do_time | unread (Blender runtime API) |  |  |  |  |  |  |  |  |  |
| `DEG_tag_on_visible_update` | Main *bmain, bool do_time | unread (Blender runtime API) |  |  |  |  |  |  |  |  |  |
| `DEG_update_tag_as_string` | IDRecalcFlag flag | unread (Blender runtime API) |  |  |  |  |  |  |  |  |  |
| `DEG_id_tag_update` | ID *id, unsigned int flags | unread (Blender runtime API) |  |  |  |  |  |  |  |  |  |
| `DEG_id_tag_update_ex` | Main *bmain, ID *id, unsigned int flags | unread (Blender runtime API) |  |  |  |  |  |  |  |  |  |
| `DEG_graph_id_tag_update` | Main *bmain, Depsgraph *depsgraph, ID *id, unsigned int flags | unread (Blender runtime API) |  |  |  |  |  |  |  |  |  |
| `DEG_id_tag_update_for_side_effect_request` | Depsgraph *depsgraph, ID *id, unsigned int flags | unread (Blender runtime API) |  |  |  |  |  |  |  |  |  |
| `DEG_time_tag_update` | Main *bmain | unread (Blender runtime API) |  |  |  |  |  |  |  |  |  |
| `DEG_graph_time_tag_update` | Depsgraph *depsgraph | unread (Blender runtime API) |  |  |  |  |  |  |  |  |  |
| `DEG_graph_id_type_tag` | Depsgraph *depsgraph, short id_type | unread (Blender runtime API) |  |  |  |  |  |  |  |  |  |
| `DEG_id_type_tag` | Main *bmain, short id_type | unread (Blender runtime API) |  |  |  |  |  |  |  |  |  |
| `DEG_enable_editors_update` | Depsgraph *depsgraph | unread (Blender runtime API) |  |  |  |  |  |  |  |  |  |
| `DEG_editors_update` | Depsgraph *depsgraph, bool time | unread (Blender runtime API) |  |  |  |  |  |  |  |  |  |
| `DEG_ids_clear_recalc` | Depsgraph *depsgraph, bool backup | unread (Blender runtime API) |  |  |  |  |  |  |  |  |  |
| `DEG_ids_restore_recalc` | Depsgraph *depsgraph | unread (Blender runtime API) |  |  |  |  |  |  |  |  |  |
| `DEG_evaluate_on_framechange` | Depsgraph *graph, float frame, DepsgraphEvaluateSyncWriteback sync_writeback = DEG_EVALUAT | unread (Blender runtime API) |  |  |  |  |  |  |  |  |  |
| `DEG_evaluate_on_refresh` | Depsgraph *graph, DepsgraphEvaluateSyncWriteback sync_writeback = DEG_EVALUATE_SYNC_WRITEB | unread (Blender runtime API) |  |  |  |  |  |  |  |  |  |
| `DEG_editors_set_update_cb` | DEG_EditorUpdateIDCb id_func, DEG_EditorUpdateSceneCb scene_func | unread (Blender runtime API) |  |  |  |  |  |  |  |  |  |
| `DEG_is_evaluating` | const Depsgraph *depsgraph | unread (Blender runtime API) |  |  |  |  |  |  |  |  |  |
| `DEG_is_active` | const Depsgraph *depsgraph | unread (Blender runtime API) |  |  |  |  |  |  |  |  |  |
| `DEG_make_active` | Depsgraph *depsgraph | unread (Blender runtime API) |  |  |  |  |  |  |  |  |  |
| `DEG_make_inactive` | Depsgraph *depsgraph | unread (Blender runtime API) |  |  |  |  |  |  |  |  |  |
| `DEG_get_update_count` | const Depsgraph *depsgraph | unread (Blender runtime API) |  |  |  |  |  |  |  |  |  |
| `DEG_disable_visibility_optimization` | Depsgraph *depsgraph | unread (Blender runtime API) |  |  |  |  |  |  |  |  |  |
| `DEG_debug_print_begin` | Depsgraph *depsgraph | unread (Blender runtime API) |  |  |  |  |  |  |  |  |  |
| `DEG_debug_print_eval` | Depsgraph *depsgraph, const char *function_name, const char *object_name, const void *obje | unread (Blender runtime API) |  |  |  |  |  |  |  |  |  |
| `DEG_debug_print_eval_subdata` | Depsgraph *depsgraph, const char *function_name, const char *object_name, const void *obje | unread (Blender runtime API) |  |  |  |  |  |  |  |  |  |
| `DEG_debug_print_eval_subdata_index` | Depsgraph *depsgraph, const char *function_name, const char *object_name, const void *obje | unread (Blender runtime API) |  |  |  |  |  |  |  |  |  |
| `DEG_debug_print_eval_parent_typed` | Depsgraph *depsgraph, const char *function_name, const char *object_name, const void *obje | unread (Blender runtime API) |  |  |  |  |  |  |  |  |  |
| `DEG_debug_print_eval_time` | Depsgraph *depsgraph, const char *function_name, const char *object_name, const void *obje | unread (Blender runtime API) |  |  |  |  |  |  |  |  |  |


## 9. RNA defaults / DNA C++ defaults

Blender fills missing properties from **DNA C++ default member initializers** (`DNA_*_types.h`) and from **RNA `defaultvalue`** on `BoolPropertyRNA` / `IntPropertyRNA` / `FloatPropertyRNA` / `EnumPropertyRNA` / `StringPropertyRNA`. Those tables below are **Blender's** defaults for reference only.

Arris does **not** emit those substitutes when the SDNA/IDProp key is unread (0al20). Host must **not** copy them into Presence either (see §0). Authored `0`/`false` is emitted only when the key is Present.

Tables in §9.1–§9.4 document DNA/RNA defaults so agents do not confuse "Blender default exists" with "Arris may omit → Host may invent that default".

### 9.1 RNA type-system default carriers (`rna_internal_types.hh`)

| RNA / DNA default slot | Type | Arris | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|---|---|---|---|---|---|---|---|---|---|---|---|
| `PropertyRNA` | (base; no numeric default) | unread as emit source |  |  |  |  |  |  |  |  |  |
| `BoolPropertyRNA.defaultvalue` | `bool` | omit if key unread |  |  |  |  |  |  |  |  |  |
| `BoolPropertyRNA.defaultarray` | `const bool *` | omit if key unread |  |  |  |  |  |  |  |  |  |
| `BoolPropertyRNA.get_default` | callback | unread |  |  |  |  |  |  |  |  |  |
| `IntPropertyRNA.defaultvalue` | `int` | omit if key unread |  |  |  |  |  |  |  |  |  |
| `IntPropertyRNA.defaultarray` | `const int *` | omit if key unread |  |  |  |  |  |  |  |  |  |
| `IntPropertyRNA.get_default` | callback | unread |  |  |  |  |  |  |  |  |  |
| `FloatPropertyRNA.defaultvalue` | `float` | omit if key unread |  |  |  |  |  |  |  |  |  |
| `FloatPropertyRNA.defaultarray` | `const float *` | omit if key unread |  |  |  |  |  |  |  |  |  |
| `FloatPropertyRNA.get_default` | callback | unread |  |  |  |  |  |  |  |  |  |
| `StringPropertyRNA.defaultvalue` | `const char *` | omit if key unread |  |  |  |  |  |  |  |  |  |
| `StringPropertyRNA.get_default` | callback | unread |  |  |  |  |  |  |  |  |  |
| `EnumPropertyRNA.defaultvalue` | `int` | omit if key unread |  |  |  |  |  |  |  |  |  |
| `EnumPropertyRNA.get_default` | callback | unread |  |  |  |  |  |  |  |  |  |
| `PointerPropertyRNA.id_default_session_uid` | `uint32_t` | unread |  |  |  |  |  |  |  |  |  |
| `CollectionPropertyRNA` | (no scalar default) | unread |  |  |  |  |  |  |  |  |  |
| `DNA_member_default_table[]` | `rna_defaults.hh` / generated `dna_defaults.cc` | unread as emit source |  |  |  |  |  |  |  |  |  |


### 9.2 DNA C++ default member initializers (render-critical structs)

Parsed from blender.git `makesdna`. Arris column: `omit if unread` means the DNA default must not be copied into sidecar/typed when the SDNA member was not Present.

#### `Light` (`DNA_light_types.h`)

| DNA member | C++ default / type | Arris | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|---|---|---|---|---|---|---|---|---|---|---|---|
| `id` | ID | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `adt` | nullptr | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `type` | LA_LOCAL | read when SDNA Present |  |  |  |  |  |  |  |  |  |
| `flag` | {} | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `mode` | LA_SHADOW / LA_USE_SOFT_FALLOFF | omit if unread (DNA default LA_SHADOW|SOFT_FALLOFF is NOT emit) |  |  |  |  |  |  |  |  |  |
| `r` | 1.0f | omit if unread; emit authored 0 only when key Present |  |  |  |  |  |  |  |  |  |
| `g` | 1.0f | omit if unread |  |  |  |  |  |  |  |  |  |
| `b` | 1.0f | omit if unread |  |  |  |  |  |  |  |  |  |
| `temperature` | 6500.0f | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `energy` | 10.0f | omit if unread (0al20; DNA default 10, not invent 1) |  |  |  |  |  |  |  |  |  |
| `exposure` | 0 | omit if unread |  |  |  |  |  |  |  |  |  |
| `radius` | 0 | omit if unread (0al17+0al20) |  |  |  |  |  |  |  |  |  |
| `spotsize` | DEG2RADF(45.0f) | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `spotblend` | 0.15f | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `area_shape` | LA_AREA_SQUARE | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `area_size` | 0.25f | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `area_sizey` | 0.25f | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `area_sizez` | 0.25f | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `area_spread` | DEG2RADF(180.0f) | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `sun_angle` | DEG2RADF(0.526f) | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `pr_texture` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `use_nodes` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `clipsta` | 0.05f | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `clipend_deprecated` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `cascade_max_dist` | 200.0f | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `cascade_exponent` | 0.8f | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `cascade_fade` | 0.1f | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `cascade_count` | 4 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `diff_fac` | 1.0f | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `spec_fac` | 1.0f | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `transmission_fac` | 1.0f | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `volume_fac` | 1.0f | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `att_dist` | 40.0f | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `shadow_filter_radius` | 1.0f | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `shadow_maximum_resolution` | 0.001f | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `shadow_jitter_overblur` | 10.0f | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `preview` | nullptr | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `nodetree` | nullptr | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `energy_deprecated` | 10.0f | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |


#### `ParticleSettings` (`DNA_particle_types.h`)

| DNA member | C++ default / type | Arris | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|---|---|---|---|---|---|---|---|---|---|---|---|
| `id` | ID | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `adt` | nullptr | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `boids` | nullptr | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `fluid` | nullptr | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `effector_weights` | nullptr | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `collision_group` | nullptr | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `flag` | PART_EDISTR / PART_TRAND / PART_HIDE_ADVANCED_HAIR | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `type` | PART_EMITTER | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `from` | PART_FROM_FACE | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `distr` | PART_DISTR_JIT | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `texact` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `phystype` | PART_PHYS_NEWTON | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `rotmode` | PART_ROT_VEL | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `avemode` | PART_AVE_VELOCITY | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `reactevent` | PART_EVENT_DEATH | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `draw` | {} | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `draw_size` | 0.1f | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `draw_as` | PART_DRAW_REND | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `childtype` | {} | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `ren_as` | PART_DRAW_HALO | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `subframes` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `draw_col` | PART_DRAW_COL_MAT | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `draw_step` | 2 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `ren_step` | 3 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `hair_step` | 5 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `keys_step` | 5 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `adapt_angle` | 5 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `adapt_pix` | 3 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `disp` | 100 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `omat` | 1 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `interpolation` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `integrator` | PART_INT_MIDPOINT | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `rotfrom` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `kink` | PART_KINK_NO | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `kink_axis` | 2 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `bb_align` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `bb_uv_split` | 1 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `bb_anim` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `bb_split_offset` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `bb_tilt` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `bb_rand_tilt` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `bb_offset[2]` | {} | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `bb_size[2]` | {1.0f, 1.0f} | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `bb_vel_head` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `bb_vel_tail` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `color_vec_max` | 1.0f | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `sta` | 1.0f | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `end` | 200.0f | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `lifetime` | 50.0f | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `randlife` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `timetweak` | 1.0f | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `courant_target` | 0.2f | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `jitfac` | 1.0f | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `eff_hair` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `grid_rand` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `ps_offset[1]` | {} | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `totpart` | 1000 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `userjit` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `grid_res` | 10 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `effector_amount` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `time_flag` | {} | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `normfac` | 1.0f | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `obfac` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `randfac` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `partfac` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `tanfac` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `tanphase` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `ob_vel[3]` | {} | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `avefac` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `phasefac` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `randrotfac` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `randphasefac` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `mass` | 1.0f | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `size` | 0.05f | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `randsize` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `acc[3]` | {} | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `dragfac` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `brownfac` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `dampfac` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `randlength` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `child_flag` | {} | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `child_percent` | 10 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `child_render_percent` | 100 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `parents` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `childsize` | 1.0f | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `childrandsize` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `childrad` | 0.2f | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `childflat` | 0.0f | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `clumpfac` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `clumppow` | 0.0f | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `kink_amp` | 0.2f | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `kink_freq` | 2.0f | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `kink_shape` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `kink_flat` | 0 | omit if unread (DNA default 0) |  |  |  |  |  |  |  |  |  |
| `kink_amp_clump` | 1.0f | omit if unread (DNA default 1) |  |  |  |  |  |  |  |  |  |
| `kink_extra_steps` | 4 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `kink_axis_random` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `kink_amp_random` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `rough1` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `rough1_size` | 1.0f | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `rough2` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `rough2_size` | 1.0f | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `rough2_thres` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `rough_end` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `rough_end_shape` | 1.0f | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `clength` | 1.0f | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `clength_thres` | 0.0f | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `parting_fac` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `parting_min` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `parting_max` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `branch_thres` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `draw_line[2]` | { | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `path_start` | 0.0f | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `path_end` | 1.0f | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `trail_count` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `keyed_loops` | 1 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `clumpcurve` | nullptr | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `roughcurve` | nullptr | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `clump_noise_size` | 1.0f | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `bending_random` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `mtex[ 18]` | {} | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `instance_collection` | nullptr | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `instance_weights` | {nullptr, nullptr} | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `force_group` | nullptr | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `instance_object` | nullptr | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `bb_ob` | nullptr | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `pd` | nullptr | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `pd2` | nullptr | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `use_modifier_stack` | false | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `shape_flag` | PART_SHAPE_CLOSE_TIP | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `twist` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `shape` | 0.0f | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `rad_root` | 1.0f | omit if unread (DNA default 1) |  |  |  |  |  |  |  |  |  |
| `rad_tip` | 0.0f | omit if unread (DNA default 0) |  |  |  |  |  |  |  |  |  |
| `rad_scale` | 0.01f | omit if unread (DNA default 0.01 is NOT emit) |  |  |  |  |  |  |  |  |  |
| `twistcurve` | nullptr | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |


#### `ParticleSystem` (`DNA_particle_types.h`)

| DNA member | C++ default / type | Arris | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|---|---|---|---|---|---|---|---|---|---|---|---|
| `next` | nullptr | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `prev` | nullptr | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `part` | nullptr | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `particles` | nullptr | sidecar when DATA Present (C13/C14) |  |  |  |  |  |  |  |  |  |
| `child` | nullptr | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `edit` | nullptr | unread runtime |  |  |  |  |  |  |  |  |  |
| `pathcache` | nullptr | unread runtime NULL; not DNA eval array |  |  |  |  |  |  |  |  |  |
| `childcache` | nullptr | unread runtime NULL |  |  |  |  |  |  |  |  |  |
| `pathcachebufs` | ListBaseT<LinkData> | unread runtime |  |  |  |  |  |  |  |  |  |
| `childcachebufs` | ListBaseT< | unread runtime |  |  |  |  |  |  |  |  |  |
| `clmd` | nullptr | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `hair_in_mesh` | nullptr | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `hair_out_mesh` | nullptr | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `target_ob` | nullptr | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `lattice_deform_data` | nullptr | unread runtime |  |  |  |  |  |  |  |  |  |
| `parent` | nullptr | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `targets` | {nullptr, nullptr} | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `name[ 64]` | "" | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `imat[4][4]` | {} | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `cfra` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `tree_frame` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `bvhtree_frame` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `seed` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `child_seed` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `flag` | {} | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `totpart` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `totunexist` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `totchild` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `totcached` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `totchildcache` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `recalc` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `target_psys` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `totkeyed` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `bakespace` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `bb_uvname[3][ 68]` | DNA_DEPRECATED char | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `vgroup[ 13]` | {} | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `vg_neg` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `rt3` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `pointcache` | nullptr | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `ptcaches` | {nullptr, nullptr} | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `effectors` | nullptr | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `fluid_springs` | nullptr | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `tot_fluidsprings` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `alloc_fluidsprings` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `tree` | nullptr | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `bvhtree` | nullptr | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `pdd` | nullptr | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `dt_frac` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `lattice_strength` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `batch_cache` | nullptr | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `orig_psys` | nullptr | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |


#### `HairKey` (`DNA_particle_types.h`)

| DNA member | C++ default / type | Arris | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|---|---|---|---|---|---|---|---|---|---|---|---|
| `co[3]` | float | sidecar when ParticleData.hair Present |  |  |  |  |  |  |  |  |  |
| `time` | float | sidecar when DNA DATA Present; omit if unread |  |  |  |  |  |  |  |  |  |
| `weight` | float | sidecar when DNA DATA Present; omit if unread |  |  |  |  |  |  |  |  |  |
| `editflag` | short | sidecar when DNA DATA Present; omit if unread |  |  |  |  |  |  |  |  |  |
| `world_co[3]` | float | sidecar when DNA DATA Present; omit if unread |  |  |  |  |  |  |  |  |  |


#### `ParticleData` (`DNA_particle_types.h`)

| DNA member | C++ default / type | Arris | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|---|---|---|---|---|---|---|---|---|---|---|---|
| `state` | ParticleKey | sidecar when DNA DATA Present; omit if unread |  |  |  |  |  |  |  |  |  |
| `prev_state` | ParticleKey | sidecar when DNA DATA Present; omit if unread |  |  |  |  |  |  |  |  |  |
| `hair` | nullptr | sidecar hairPaths when DATA Present |  |  |  |  |  |  |  |  |  |
| `keys` | nullptr | sidecar when DNA DATA Present; omit if unread |  |  |  |  |  |  |  |  |  |
| `boid` | nullptr | sidecar when DNA DATA Present; omit if unread |  |  |  |  |  |  |  |  |  |
| `totkey` | 0 | sidecar when DNA DATA Present; omit if unread |  |  |  |  |  |  |  |  |  |
| `time` | 0 | sidecar when DNA DATA Present; omit if unread |  |  |  |  |  |  |  |  |  |
| `lifetime` | 0 | sidecar when DNA DATA Present; omit if unread |  |  |  |  |  |  |  |  |  |
| `dietime` | 0 | sidecar when DNA DATA Present; omit if unread |  |  |  |  |  |  |  |  |  |
| `num` | 0 | sidecar when DNA DATA Present; omit if unread |  |  |  |  |  |  |  |  |  |
| `num_dmcache` | 0 | sidecar when DNA DATA Present; omit if unread |  |  |  |  |  |  |  |  |  |
| `fuv[4]` | {} | sidecar when DNA DATA Present; omit if unread |  |  |  |  |  |  |  |  |  |
| `foffset` | 0 | sidecar when DNA DATA Present; omit if unread |  |  |  |  |  |  |  |  |  |
| `size` | 0 | sidecar when DNA DATA Present; omit if unread |  |  |  |  |  |  |  |  |  |
| `sphdensity` | 0 | sidecar when DNA DATA Present; omit if unread |  |  |  |  |  |  |  |  |  |
| `hair_index` | 0 | sidecar when DNA DATA Present; omit if unread |  |  |  |  |  |  |  |  |  |
| `flag` | {} | sidecar when DNA DATA Present; omit if unread |  |  |  |  |  |  |  |  |  |
| `alive` | {} | sidecar when DNA DATA Present; omit if unread |  |  |  |  |  |  |  |  |  |


#### `ParticleKey` (`DNA_particle_types.h`)

| DNA member | C++ default / type | Arris | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|---|---|---|---|---|---|---|---|---|---|---|---|
| `co[3]` | float | sidecar when DNA DATA Present; omit if unread |  |  |  |  |  |  |  |  |  |
| `vel[3]` | float | sidecar when DNA DATA Present; omit if unread |  |  |  |  |  |  |  |  |  |
| `rot[4]` | float | sidecar when DNA DATA Present; omit if unread |  |  |  |  |  |  |  |  |  |
| `ave[3]` | float | sidecar when DNA DATA Present; omit if unread |  |  |  |  |  |  |  |  |  |
| `time` | float | sidecar when DNA DATA Present; omit if unread |  |  |  |  |  |  |  |  |  |


#### `RenderData` (`DNA_scene_types.h`)

| DNA member | C++ default / type | Arris | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|---|---|---|---|---|---|---|---|---|---|---|---|
| `im_format` | ImageFormatData | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `ffcodecdata` | struct FFMpegCodecData | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `cfra` | 1 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `sfra` | 1 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `efra` | 250 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `subframe` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `psfra` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `pefra` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `images` | 100 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `framapto` | 100 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `flag` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `threads` | 1 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `framelen` | 1.0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `frame_step` | 1 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `dimensionspreset` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `size` | 100 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `xsch` | 1920 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `ysch` | 1080 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `tilex` | 256 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `tiley` | 256 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `color_mode` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `imtype` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `subimtype` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `quality` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `use_lock_interface` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `scemode` | R_DOCOMP / R_DOSEQ / R_EXTENSION / R_USE_TEXTURE_CACHE | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `mode` | R_SAVE_OUTPUT | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `frs_sec` | 24 | omit if unread (DNA default 24 is NOT emit) |  |  |  |  |  |  |  |  |  |
| `alphamode` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `border` | {0.0f, 1.0f, 0.0f, 1.0f} | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `layers` | {nullptr, nullptr} | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `actlay` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `xasp` | 1 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `yasp` | 1 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `ppm_factor` | 72.0f | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `ppm_base` | 0.0254f | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `frs_sec_base` | 1 | omit if unread (DNA default 1 is NOT emit) |  |  |  |  |  |  |  |  |  |
| `gauss` | 1.5 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `color_mgt_flag` | R_COLOR_MANAGEMENT | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `dither_intensity` | 1.0f | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `bake_mode` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `bake_flag` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `bake_margin` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `bake_margin_type` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `pic[ 1024]` | " | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `stamp` | R_STAMP_TIME / R_STAMP_FRAME / R_STAMP_DATE / R_STAMP_CAMERA / R_STAMP_SCENE / | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `R_STAMP_MEMORY` | R_STAMP_FILENAME / R_STAMP_RENDERTIME / | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `stamp_font_id` | 12 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `stamp_udata[768]` | "" | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `fg_stamp[4]` | {0.8f, 0.8f, 0.8f, 1.0f} | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `bg_stamp[4]` | {0.0f, 0.0f, 0.0f, 0.25f} | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `seq_prev_type` | OB_SOLID | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `seq_flag` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `simplify_subsurf` | 6 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `simplify_subsurf_render` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `simplify_gpencil` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `simplify_particles` | 1.0f | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `simplify_particles_render` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `simplify_volumes` | 1.0f | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `line_thickness_mode` | R_LINE_THICKNESS_ABSOLUTE | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `unit_line_thickness` | 1.0f | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `engine[32]` | "" | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `perf_flag` | {} | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `anisotropic_filter` | 2 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `bake` | struct BakeData | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `preview_pixel_size` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `views` | {nullptr, nullptr} | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `actview` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `views_format` | {} | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `hair_type` | SCE_HAIR_SHAPE_STRAND | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `hair_subdiv` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `motion_blur_shutter` | 0.5f | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `motion_blur_position` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `mblur_shutter_curve` | struct CurveMapping | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `compositor_device` | SCE_COMPOSITOR_DEVICE_GPU | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `compositor_cache_flags` | SCE_COMPOSITOR_CACHE_FRAMES | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `compositor_precision` | SCE_COMPOSITOR_PRECISION_AUTO | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `compositor_denoise_device` | SCE_COMPOSITOR_DENOISE_DEVICE_AUTO | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `compositor_denoise_preview_quality` | SCE_COMPOSITOR_DENOISE_BALANCED | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `compositor_denoise_final_quality` | SCE_COMPOSITOR_DENOISE_HIGH | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `time_jump_delta` | 1.0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `time_jump_unit` | 1 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |


#### `UnitSettings` (`DNA_scene_types.h`)

| DNA member | C++ default / type | Arris | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|---|---|---|---|---|---|---|---|---|---|---|---|
| `scale_length` | 0 | omit if unread (DNA default 0 is NOT metersPerUnit=1) |  |  |  |  |  |  |  |  |  |
| `system` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `system_rotation` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `flag` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `length_unit` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `mass_unit` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `time_unit` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `temperature_unit` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |


#### `Object` (`DNA_object_types.h`)

_no C++ `= default` members parsed_


#### `Camera` (`DNA_camera_types.h`)

| DNA member | C++ default / type | Arris | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|---|---|---|---|---|---|---|---|---|---|---|---|
| `id` | ID | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `adt` | nullptr | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `type` | {} | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `composition_guide_flags` | {} | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `flag` | CAM_SHOWPASSEPARTOUT | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `passepartalpha` | 0.5f | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `clip_start` | 0.1f | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `clip_end` | 1000.0f | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `lens` | 50.0f | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `ortho_scale` | 6.0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `drawsize` | 1.0f | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `sensor_x` | DEFAULT_SENSOR_WIDTH | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `sensor_y` | DEFAULT_SENSOR_HEIGHT | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `shiftx` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `shifty` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `dof_distance` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `sensor_fit` | {} | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `panorama_type` | CAM_PANORAMA_FISHEYE_EQUISOLID | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `fisheye_fov` | M_PI | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `fisheye_lens` | 10.5f | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `latitude_min` | -0.5f * float(M_PI) | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `latitude_max` | 0.5f * float(M_PI) | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `longitude_min` | -M_PI | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `longitude_max` | M_PI | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `fisheye_polynomial_k0` | -1.1735143712967577e-05f | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `fisheye_polynomial_k1` | -0.019988736953434998f | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `fisheye_polynomial_k2` | -3.3525322965709175e-06f | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `fisheye_polynomial_k3` | 3.099275275886036e-06f | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `fisheye_polynomial_k4` | -2.6064646454854524e-08f | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `central_cylindrical_range_u_min` | DEG2RADF(-180.0f) | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `central_cylindrical_range_u_max` | DEG2RADF(180.0f) | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `central_cylindrical_range_v_min` | -1.0f | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `central_cylindrical_range_v_max` | 1.0f | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `central_cylindrical_radius` | 1.0f | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `custom_shader` | nullptr | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `custom_filepath[ 1024]` | "" | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `custom_bytecode_hash[64]` | "" | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `custom_bytecode` | nullptr | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `custom_mode` | {} | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `dof_ob` | nullptr | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `gpu_dof` | DNA_DEPRECATED struct GPUDOFSettings | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `dof` | struct CameraDOFSettings | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `bg_images` | {nullptr, nullptr} | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `stereo` | struct CameraStereoSettings | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `composition_guide_color[4]` | {0.5f, 0.5f, 0.5f, 1.0f} | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `runtime` | Camera_Runtime | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |


#### `World` (`DNA_world_types.h`)

| DNA member | C++ default / type | Arris | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|---|---|---|---|---|---|---|---|---|---|---|---|
| `id` | ID | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `adt` | nullptr | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `texact` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `mistype` | WO_MIST_QUADRATIC | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `horr` | 0.05f | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `horg` | 0.05f | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `horb` | 0.05f | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `exposure` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `exp` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `range` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `mode` | {} | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `flag` | WO_USE_SUN_SHADOW | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `misi` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `miststa` | 5.0f | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `mistdist` | 25.0f | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `misthi` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `aodist` | 10.0f | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `aoenergy` | 1.0f | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `probe_resolution` | LIGHT_PROBE_RESOLUTION_1024 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `sun_threshold` | 10.0f | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `sun_angle` | DEG2RADF(0.526f) | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `sun_shadow_maximum_resolution` | 0.001f | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `sun_shadow_jitter_overblur` | 10.0f | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `sun_shadow_filter_radius` | 1.0f | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `pr_texture` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `use_nodes` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `preview` | nullptr | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `nodetree` | nullptr | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `lightgroup` | nullptr | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `gpumaterial` | {nullptr, nullptr} | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `last_update` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |


#### `Material` (`DNA_material_types.h`)

| DNA member | C++ default / type | Arris | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|---|---|---|---|---|---|---|---|---|---|---|---|
| `id` | ID | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `adt` | nullptr | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `flag` | {} | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `surface_render_method` | MA_SURFACE_METHOD_DEFERRED | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `r` | 0.8 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `g` | 0.8 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `b` | 0.8 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `a` | 1.0f | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `specr` | 1.0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `specg` | 1.0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `specb` | 1.0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `alpha` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `ray_mirror` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `spec` | 0.5 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `gloss_mir` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `roughness` | 0.4f | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `metallic` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `use_nodes` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `pr_type` | MA_SPHERE | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `pr_texture` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `pr_flag` | {} | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `index` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `nodetree` | nullptr | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `preview` | nullptr | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `line_col[4]` | {} | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `line_priority` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `vcol_alpha` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `paint_active_slot` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `paint_clone_slot` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `tot_slots` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `displacement_method` | MA_DISPLACEMENT_BUMP | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `thickness_mode` | MA_THICKNESS_SPHERE | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `alpha_threshold` | 0.5f | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `refract_depth` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `blend_flag` | MA_BL_TRANSPARENT_SHADOW | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `volume_intersection_method` | MA_VOLUME_ISECT_FAST | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `inflate_bounds` | 0 | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `texpaintslot` | nullptr | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `gpumaterial` | {nullptr, nullptr} | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `gp_style` | nullptr | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `lineart` | struct MaterialLineArt | omit if unread (DNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |


### 9.3 Explicit `RNA_def_property_*_default` (Light / Particle / Object / Camera / World / Scene)

| RNA struct | Property | Kind | RNA default | Arris | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| `Light` | `exposure` | float | 0.0f | omit if key unread (RNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `Object` | `use_grease_pencil_lights (sdna dtx)` | boolean | true | omit if key unread (RNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `CameraBackgroundImage` | `frame_method (sdna flag)` | enum | CAM_BGIMG_FLAG_CAMERA_ASPECT | omit if key unread (RNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `Camera` | `angle` | float | 0.6911504f | omit if key unread (RNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `ToolSettings` | `vertex_group_user (sdna weightuser)` | enum | OB_DRAW_GROUPUSER_ACTIVE | omit if key unread (RNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `ToolSettings` | `use_snap_playhead (sdna snap_flag_playhead)` | boolean | false | omit if key unread (RNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `ToolSettings` | `use_snap_rotate` | boolean | false | omit if key unread (RNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `ToolSettings` | `use_snap_scale` | boolean | false | omit if key unread (RNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `ToolSettings` | `plane_axis (sdna plane_axis)` | enum | 2 | omit if key unread (RNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `ToolSettings` | `plane_axis_auto (sdna use_plane_axis_auto)` | boolean | true | omit if key unread (RNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `ToolSettings` | `plane_depth (sdna plane_depth)` | enum | V3D_PLACE_DEPTH_SURFACE | omit if key unread (RNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `ToolSettings` | `plane_orientation (sdna plane_orient)` | enum | V3D_PLACE_ORIENT_SURFACE | omit if key unread (RNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `ToolSettings` | `snap_elements_tool (sdna snap_mode_tools)` | enum | SCE_SNAP_TO_GEOM | omit if key unread (RNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `ToolSettings` | `use_gpencil_automerge_strokes (sdna gpencil_flags)` | boolean | false | omit if key unread (RNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `ToolSettings` | `gpencil_surface_offset (sdna gpencil_surface_offset)` | float | 0.150f | omit if key unread (RNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `ToolSettings` | `annotation_stroke_placement_view3d (sdna annotate_v3d_align)` | enum | GP_PROJECT_VIEWSPACE / GP_PROJECT_CURSOR | omit if key unread (RNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `SequencerToolSettings` | `snap_distance (sdna snap_distance)` | int | 15 | omit if key unread (RNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `AOV` | `type (sdna type)` | enum | AOV_TYPE_COLOR | omit if key unread (RNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `FreestyleSettings` | `sphere_radius (sdna sphere_radius)` | float | 1.0 | omit if key unread (RNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `FreestyleSettings` | `kr_derivative_epsilon` | float | 0.0 | omit if key unread (RNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `FFmpegSettings` | `format (sdna type)` | enum | FFMPEG_MKV | omit if key unread (RNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `FFmpegSettings` | `codec (sdna codec)` | enum | FFMPEG_CODEC_ID_H264 | omit if key unread (RNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `FFmpegSettings` | `gopsize (sdna gop_size)` | int | 25 | omit if key unread (RNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `FFmpegSettings` | `constant_rate_factor (sdna constant_rate_factor)` | enum | FFM_CRF_MEDIUM | omit if key unread (RNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `FFmpegSettings` | `ffmpeg_preset (sdna ffmpeg_preset)` | enum | FFM_PRESET_GOOD | omit if key unread (RNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `FFmpegSettings` | `ffmpeg_prores_profile (sdna ffmpeg_prores_profile)` | enum | FFM_PRORES_PROFILE_422_STD | omit if key unread (RNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `RenderSettings` | `compositor_denoise_device (sdna compositor_denoise_device)` | enum | SCE_COMPOSITOR_DENOISE_DEVICE_AUTO | omit if key unread (RNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `RenderSettings` | `compositor_denoise_preview_quality (sdna compositor_denoise_preview_quality)` | enum | SCE_COMPOSITOR_DENOISE_BALANCED | omit if key unread (RNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `RenderSettings` | `compositor_denoise_final_quality (sdna compositor_denoise_final_quality)` | enum | SCE_COMPOSITOR_DENOISE_HIGH | omit if key unread (RNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `SceneDisplay` | `shadow_focus` | float | 0.0 | omit if key unread (RNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `Scene` | `sync_mode` | enum | AUDIO_SYNC | omit if key unread (RNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `Scene` | `playback_loop_mode` | enum | SCE_LOOP_MODE_INFINITE | omit if key unread (RNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `MaterialGPencilStyle` | `alignment_rotation (sdna alignment_rotation)` | float | 0.0f | omit if key unread (RNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `MaterialGPencilStyle` | `placement_mode (sdna placement_mode)` | enum | GP_MATERIAL_PLACEMENT_RADIUS | omit if key unread (RNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `MaterialGPencilStyle` | `placement_radius_spacing (sdna placement_radius_spacing)` | float | 100.0f | omit if key unread (RNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `MaterialGPencilStyle` | `placement_density (sdna placement_density)` | float | 10.0f | omit if key unread (RNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `MaterialGPencilStyle` | `random_size_factor (sdna random_size_factor)` | float | 0.0f | omit if key unread (RNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `MaterialGPencilStyle` | `random_strength_factor (sdna random_strength_factor)` | float | 0.0f | omit if key unread (RNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `MaterialGPencilStyle` | `random_rotation_factor (sdna random_rotation_factor)` | float | 0.0f | omit if key unread (RNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `MaterialGPencilStyle` | `random_hue_factor (sdna random_hue_factor)` | float | 0.0f | omit if key unread (RNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `MaterialGPencilStyle` | `random_saturation_factor (sdna random_saturation_factor)` | float | 0.0f | omit if key unread (RNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `MaterialGPencilStyle` | `random_value_factor (sdna random_value_factor)` | float | 0.0f | omit if key unread (RNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `MaterialGPencilStyle` | `random_noise_scale (sdna random_noise_scale)` | float | 1.0f | omit if key unread (RNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `MaterialLineArt` | `use_material_mask` | boolean | false | omit if key unread (RNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `MaterialLineArt` | `use_material_mask_bits` | boolean | false | omit if key unread (RNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |
| `MaterialLineArt` | `use_intersection_priority_override` | boolean | false | omit if key unread (RNA default is not an emit substitute) |  |  |  |  |  |  |  |  |  |


### 9.4 RNA defaults Arris previously invented (now omit)

| RNA / emit key | Blender/old invent | Source | Arris | U | SC | BN | Fil | Slim | WB | EEVEE | Cyc | UCyc |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| `Scene.render.fps` | 24 | RenderData.frs_sec DNA default | omit if unread |  |  |  |  |  |  |  |  |  |
| `Scene.unit_settings.scale_length` -> metersPerUnit | 1 | not DNA 0; was invent | omit if unread |  |  |  |  |  |  |  |  |  |
| `Light.energy` | 1 | was invent; DNA default is 10 | omit if unread |  |  |  |  |  |  |  |  |  |
| `ParticleSettings.radius_scale` | 0.01 | DNA rad_scale default | omit if unread |  |  |  |  |  |  |  |  |  |
| `ParticleSettings.use_close_tip` | true | RNA/bit default | omit if unread |  |  |  |  |  |  |  |  |  |
| `cycles_curves.shape` | ribbons | IDProp absent | omit if unread |  |  |  |  |  |  |  |  |  |
| `cycles_curves.subdivisions` | 2 | IDProp absent | omit if unread |  |  |  |  |  |  |  |  |  |
| `aiLight` ctor atten 0/1/0, cones 2pi, position 0 | ABI zero | not authored DNA | omit from sidecar lights[] |  |  |  |  |  |  |  |  |  |
| `aiAnimation.mTicksPerSecond` | 0 ABI | unspecified if fps unread | set only when frs_sec Present |  |  |  |  |  |  |  |  |  |

### 9.5 Host invent / overwrite exceptions (explicit user order only)

Default policy: **no** Host invent when Arris omits (§0). Entries below are the **only** allowed Host overrides of Presence semantics; each requires an explicit user order that turn. Add a row when ordered; do not invent silently.

| Date | Order (user) | Host behavior | Where | Notes |
|------|--------------|---------------|-------|-------|
| 2026-12-05 | Bakery / desk samples overwrite | When `BLEND_scene.cycles.samples` **Present**, Host sets `blendCyclesScene.samples = 2` (logs authored `v` if ≠ 2) | `blend_sidecar_host.cpp` `applyCyclesCurvesFromSceneJson` / cycles samples branch | Host-only policy for fast desk/bakery; **not** Assimp emit. Unread samples still leave `haveSamples` false (Cycles ctor default). |
| — | — | — | — | Further invents only after user order + new row here. |

**Not exceptions (still forbidden without a row):** inventing `rad_scale`/`0.01`, `rad_root=1`/`rad_tip=0` when those keys omit, `cycles_curves_shape=ribbons`, subdiv `2`, IOR `1.5` as Presence, FPS `24`, light `energy=1`, treating omit as RNA default.

## 10. 0al34 / 0al35 Arris delivery: Host usage (2026-12-07)

Rule: Assimp emits Presence only (no bake, no evaluation, no derived data); referenced cache files are emitted as references, never decoded. Details: Assimp `doc/Sidecar.md` and the reply at the end of `ASSIMP_REQUEST_sidecars_blend_usd.md`.

| Topic | Emit key | Host hint |
|-------|----------|-----------|
| Armature input (A1) | `BLEND_skinningBinding.armatureInput` (`kind` `emitted_mesh`, `emittedMeshIsDnaBase`, `topologySource:aiMesh`, `baseVertexCount`/`baseFaceCount`) | Skin the DNA `aiMesh`, then Host Subsurf from `faceSmooth`/`cornerEdge`/`loopEdgeCrease`; refuse on `status: unresolved`. |
| Post-Armature stack (A2) | `postArmature.subdivision`, `postArmature.modifiers[]` | Apply authored `levels`/`renderLevels` on the Host; refuse `unsupported` modifiers. |
| Bind matrices (A3) | `bindMatrices` report; unsnapped `mOffsetMatrix` | Use as is; log `nonAffineBones[]`, do not repair. |
| Action identity (A5) | `BLEND_actionIdentity.occurrences[]` (raw flags) | Dedupe stash copies and derive muted from flag bits on the Host. |
| Baked poses (A4) | not emitted | Host evaluates clips. |
| Physics node health | `status` + `unread[]` on every physics node | Log `unread[]`; `partial` = reference only; `unresolved` = do not bind. |
| In-blend cache frames | `pointCache.memCache.frames[]`, `timing`, sidecar `mBuffers` | Feed authored frames to the solver/playback; array space is the Blender solver's own, no conversion by Assimp. |
| Cache refs | `settings.pointCache`, fluid `cache.*`, `BLEND_mesh_cache.cachePath` | See PointCache section. |
| Solver parameters | typed `settings` + `BLEND_scene.dna` (Fluid/Smoke/RigidBody/SoftBody/PartDeflect/Particle/Cloth/Explode/MeshCache dumps) | Start solvers from authored values only; absent = §0. |

Known unverified (no sample in `../3D-Objekte`): `ClothSimSettings`, `ClothCollSettings`, `RigidBodyCon`, `ExplodeModifierData`, set `fluid_group`/`collision_group`.
