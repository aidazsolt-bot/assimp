# Maya ASCII (`.ma`) — Assimp coverage

Experimental importer for Autodesk Maya ASCII scenes (`MAImporter`). Binary
`.mb` is **out of scope** (proprietary; construction history / deformer stack
needs Maya — see upstream [#3076](https://github.com/assimp/assimp/issues/3076)
and epic [#6097](https://github.com/assimp/assimp/issues/6097)).

## Version / channel matrix (what Assimp imports)

Legend:

| Symbol | Meaning |
|--------|---------|
| **yes** | Read into `aiScene` when present and valid (never invented) |
| **partial** | Subset of the channel (e.g. diffuse only) |
| **no** | Not imported |

| Maya ASCII | Identify `//Maya` | `requires` / `fileInfo` / units | Transform hierarchy | Mesh `.vt`/`.ed`/`.fc` | UVs `uvsp`+`mu` | Materials / colors (via SG) | File textures / lights / cams / `.mb` |
|------------|-------------------|----------------------------------|---------------------|------------------------|-----------------|-----------------------------|----------------------------------------|
| **2009** (Hydralisk fixture) | **yes** | **yes** | **yes** | **yes** | **yes** | **partial** (see below) | **no** |
| Other ASCII years (201x/202x) | identify if `//Maya` | best-effort | best-effort | expected same poly attrs | best-effort | best-effort | **no** |
| Binary `.mb` | **no** | **no** | **no** | **no** | **no** | **no** | **no** |

Notes:

- **UVs:** emitted only when a mesh has `uvst[].uvsp` **and** every authored face
  carries a matching `mu` index list. Partial UV coverage is left unresolved
  (no invented `(0,0)`).
- **Materials / colors:** `lambert` / `phong` / `phongE` / `blinn` / `mia_material(_x)`
  via `shadingEngine.dsm` + `.ss` / Mental Ray `.msg`. Authored channels only
  (no default invent). Connected plugs resolve only when the source float3 is
  authored in the file; computed outputs (e.g. `mib_cie_d.S02`) stay unresolved
  but record `$mat.mayaDiffuseConnectedFrom`.
- **Not full Maya:** construction history, deformers, references (`file -r`),
  animation curves, full Mental Ray utility graphs, file textures, cameras, lights.

## On-disk schematic (covered vs not)

```text
+==============================================================================+
| .ma FILE  (MEL command stream; ASCII)                                        |
+==============================================================================+
|                                                                              |
|  [COVERED] Header comments                                                   |
|  +------------------------------------------------------------------------+  |
|  | //Maya ASCII <year> scene     // required magic prefix "//Maya"        |  |
|  | //Name: ...                                                            |  |
|  +------------------------------------------------------------------------+  |
|                                                                              |
|  [COVERED] Scene preamble                                                    |
|  +------------------------------------------------------------------------+  |
|  | requires maya "<ver>";                                                 |  |
|  | requires "<plugin>" "<ver>";          [counted; not evaluated]         |  |
|  | currentUnit -l ... -a ... -t ...;                                     |  |
|  | fileInfo "product" "...";             [+ other fileInfo keys]          |  |
|  +------------------------------------------------------------------------+  |
|                                                                              |
|  [COVERED] Node / attribute / connection stream                              |
|  +------------------------------------------------------------------------+  |
|  | createNode transform -n "X" [-p "Parent"] [-s];                        |  |
|  | createNode mesh -n "XShape" -p "X";                                    |  |
|  |   setAttr -s V ".vt";                                                  |  |
|  |   setAttr ".vt[a:b]" x y z ...        [CHUNK: vertex float3]           |  |
|  |   setAttr -s E ".ed";                                                  |  |
|  |   setAttr ".ed[a:b]" v0 v1 sm ...     [CHUNK: edge triples]            |  |
|  |   setAttr -s F ".fc";                                                  |  |
|  |   setAttr ".fc[a:b]" -type "polyFaces"                                 |  |
|  |     f N e0 e1 ...                     [signed edge refs]               |  |
|  |     mu 0 N u0 u1 ...                  [optional UV indices]            |  |
|  |   setAttr ".uvst[0].uvsp[a:b]" -type "float2" u v ...                  |  |
|  | createNode lambert|phong|blinn|mia_material_x -n "...";                |  |
|  |   setAttr ".c"|".ambc"|".sc"|".it"|".tr" -type "float3" ...;           |  |
|  |   setAttr ".cp" N; setAttr ".rfl" N;   [phong]                         |  |
|  |   setAttr ".S00"/".S01"/".S03"/".S04"/".S05" ...; [mia]                |  |
|  | createNode shadingEngine -n "...SG";                                   |  |
|  | connectAttr "Shape.iog" "SG.dsm" ...;                                  |  |
|  | connectAttr "shader.oc" "SG.ss" ...;   [or mia .msg -> .mims/.mips]    |  |
|  +------------------------------------------------------------------------+  |
|                                                                              |
|  Edge sign convention (COVERED):                                              |
|    ref >= 0  -> edge[ref] forward (v0,v1)                                    |
|    ref <  0  -> edge[-(ref+1)] reversed (v1,v0)                              |
|                                                                              |
|  [NOT COVERED]                                                               |
|    .mb binary; file -r references; deformers / history; animation;           |
|    cameras / lights as aiCamera/aiLight; file texture nodes; full mia/MR;    |
|    NURBS / subdiv / curves; script nodes; DG evaluation                      |
|                                                                              |
+==============================================================================+
```

## Emit path (Assimp)

```text
stream MEL commands until ';'
  createNode transform/mesh/shader -> tables
  setAttr .vt/.ed/.fc/.uvsp chunks -> MeshData
  connectAttr Shape.iog->SG.dsm, shader->SG -> bindings
for each mesh with non-empty vt+ed+fc:
  walk polyFaces via signed edges -> loops
  triangulate fan; optional UV expand when mu complete
  material index from SG binding (else MA_Default)
build transform hierarchy (-p) under MA_Root
```

## Reverse-engineering sources

There is no byte-level proprietary mystery here — `.ma` is documented as a MEL
subset — but Assimp still needed fixture probes for polyFaces / UV / mia wiring.
This section separates **third-party inputs** from **findings made in this work**.

### Third-party / prior art (used as leads)

| Source | What we took from it |
|--------|----------------------|
| [Autodesk Maya 2011 Help — Organization of Maya ASCII files](https://download.autodesk.com/us/maya/2011help/files/Maya_ASCII_file_format_Organization_of_Maya_ASCII_files.htm) | File must start with `//Maya`; section order: header → references → `requires` → `currentUnit` → `fileInfo` → nodes/`setAttr`/`parent` → script nodes → disconnects → `connectAttr`; `createNode` selects the node for following `setAttr`; only non-default attrs are written |
| MEL command reference (`createNode` / `setAttr` / `connectAttr` / `parent`) | Flag meanings (`-n`, `-p`, `-s`, `-type`) |
| [cgkit `mayaascii`](https://github.com/yamins81/cgkit/blob/master/cgkit/mayaascii.py) | Confirms `.ma` is a MEL *subset* parsed as commands (expressions not evaluated); callback-style reader pattern |
| Upstream Assimp [#3076](https://github.com/assimp/assimp/issues/3076) | Feature request for `.ma`/`.mb`; maintainer note that full fidelity is harder than Blender; Okino quote that modifier stack needs Maya |
| Upstream epic [#6097](https://github.com/assimp/assimp/issues/6097) | Broader “modern DCC” tracking context |

Assimp’s C++ importer is a clean-room stream parser of the understood MEL
commands — not a port of cgkit.

### Observed / derived on `Hydralisk_ma.ma` (this work)

Fixture: `3D-Objekte/Blender/Hydralisk_ma/Hydralisk_ma.ma`
(~605 MiB / 634 176 660 B, ~13.88 M lines, Maya Unlimited 2009 x64).

| Finding | How |
|---------|-----|
| Header `//Maya ASCII 2009 scene`; `requires maya "2009"`; Mental Ray / stereo plugins | File head |
| Units: `currentUnit -l centimeter -a degree -t film` | Same |
| **99** `createNode`; **31** transform; **24** mesh; rest cams/lights/MR/shading | Importer counters + stream count |
| Hierarchy `Models` → SubTool-like parts with `*Shape` mesh children | `createNode … -p` |
| GoZ provenance: dynamic `GoZBrushID` (often `"Hydralisk"`) | `addAttr` / `setAttr` |
| Geometry = `.vt` float3 + `.ed` triples + `.fc` `polyFaces` | `setAttr -s` headers |
| Signed edge refs: `f 3 -36943 458362 43895` → `-(index+1)` when reversed | Sample around first large `.fc` block |
| Authored sizes ~4.45 M vt / ~8.90 M fc; largest `ArmsShape` | Per-mesh `-s` |
| UVs rare: most SubTools have `uvst[0].uvsn="map1"` only; one small `uvsp` (`pPlaneShape1`, 165 float2) | Search + importer `MA_uvspChunkCount=1` |
| Materials: `mia_material_x1` (S00–S05 authored), `lambert2` (`.c` ← `mib_cie_d1.S02` computed) | Tail nodes + bindings |
| mia short names: S00=`diffuse_weight`, S01=`diffuse`, S03=`reflectivity`, S04=`refl_color`, S05=`refl_gloss` | Autodesk mia attr table + MirageYM dummy-node gist |
| No `file -r` references; no sibling `.mb` | Command count / directory |
| Header `//` lines before first `;` must be peeled or `requires maya` is lost | Bug found while adding parser stats; fixed |

### Explicitly not claimed

- Evaluating Maya construction history / deformers without Maya
- Binary `.mb` support
- Full Mental Ray / mia graphs → `aiMaterial`
- That every `.ma` year (2009…202x) is byte-identical in mesh attr layout

## Materials, textures, and unmapped share (Hydralisk)

### What is in the file vs what Assimp imports

| Kind | Present in fixture? | Assimp |
|------|---------------------|--------|
| Transform hierarchy + local T/R/S | yes | imported |
| Polymesh `.vt` / `.ed` / `.fc` | yes (~4.45 M / ~13.4 M / ~8.90 M) | imported → triangulated |
| UV `uvsp`+`mu` | almost none (1 small plane) | imported when complete |
| `mia_material_x` colors/scalars (S00/S01/S03/S04/S05) | yes | diffuse×weight, specular/reflective, reflectivity, gloss meta |
| `lambert2` color | `mib_cie_d1` S00=4500 K, S01=2 → CIE-D eval to `S02` | diffuse RGB from CIE Illuminant D (MR formula); meta T/I |
| lambert/phong ambc/sc/it/tr/cp/rfl | when authored | ambient/specular/emissive/transparent/shininess/reflectivity |
| shadingEngine bindings | yes | mesh material index |
| File texture / image maps | not spotted as embedded blobs | **not** imported |
| Cameras / lights / MR aux nodes | yes (`createNode`) | **not** imported as typed lights/cams |
| Construction history / deformers | may be present as nodes | **not** evaluated |

### Byte coverage vs semantic coverage

Maya “chunks” here = individual `setAttr ".vt[…]"|".ed[…]"|".fc[…]"|".uvsp[…]"`
commands (range payloads), measured by the importer:

```text
Hydralisk_ma.ma  (~605 MiB)
  vt chunks:   26833   ~138.3 MiB
  ed chunks:   80477   ~222.8 MiB
  fc chunks:   17821   ~272.6 MiB
  uvsp chunks:     1   ~2.8 KiB
  geo chunk bytes total:           ~633.7 MiB  (~99.92% of file)
  outside geo setAttr ranges:      ~0.08%       (nodes, shading, units, …)
```

- **By file volume:** almost all bytes are polymesh `setAttr` payloads we decode.
- **By feature/channel:** cameras, lights, Mental Ray graphs, file textures, and
  history remain **unmapped** even though they sit in the tiny non-geo slice
  (and often reference external files).

So “~0.08% of the file unmapped by bytes” does **not** mean “~0.08% of Maya
features left”.

## Parser / emit statistics (importer metadata)

Scene metadata keys (after import):

| Key | Meaning |
|-----|---------|
| `MA_fileBytes` | File size |
| `MA_createNodeCount` / `Other` / `setAttr` / `connectAttr` / `requires` / `fileInfo` / `otherCmd` | MEL command tallies |
| `MA_vt/ed/fc/uvspChunkCount` + `…ChunkBytes` | Geometry range-command counts and sizes |
| `MA_geoChunkBytes` / `MA_geoChunkPercent` | Sum of vt+ed+fc+uvsp chunk bytes vs file |
| `MA_declaredVt/Ed/Fc` vs `MA_parsedVt/Ed/Fc` | `-s` headers vs values actually parsed |
| `MA_facesAuthored` / `MA_facesDropped` / `MA_faceDiscardPercent` | Faces that failed edge-walk |
| `MA_meshesSkippedIncomplete` | Mesh nodes missing vt/ed/fc |
| `MA_meshesWithUvsp` / `MA_meshesWithUVs` | UV arrays present vs emitted to `aiMesh` |

### Hydralisk fixture measurements (`info -r`)

| Metric | `Hydralisk_ma.ma` |
|--------|-------------------|
| createNode / setAttr / connectAttr | 99 / 125 842 / 88 |
| vt/ed/fc/uvsp chunks | 26 833 / 80 477 / 17 821 / 1 |
| **Geo chunk share of file** | **~99.92%** |
| Mesh nodes / emitted / skipped incomplete | 24 / 23 / 1 |
| Faces authored / dropped | 8 904 718 / **0** (0%) |
| Meshes with uvsp / with UVs emitted | 1 / 1 (`pPlaneShape1`) |
| Materials | `MA_Default`; `mia_material_x1` (diffuse×weight ~0.727, specular/refl ~0.554, reflectivity ~0.785, gloss ~0.459); `lambert2` (connected diffuse unresolved) |
| Materials with diffuse / specular / connected-diffuse | 1 / 1 / 1 |
| Vertices / triangles emitted | 4 453 199 / 8 904 858 |

`parsedVt` can be slightly above `declaredVt` when Maya writes overlapping or
re-issued `.vt[a:b]` ranges; Assimp appends what it reads (no silent invent).

## Performance (this host)

Same protocol as ZTL: `/usr/bin/time -v` on release `assimp` against the
Hydralisk fixture. `info -r` skips post-processing; plain `info` applies
`aiProcessPreset_TargetRealtime_MaxQuality`. `dump -b -s` writes a short binary
dump; **`dump -r` does not change post-process flags** (unlike `info -r`), so
dump ±`-r` walls stay close.

| Command | Wall | User | Sys | Max RSS |
|---------|------|------|-----|---------|
| `assimp info Hydralisk_ma.ma -r` | **~15.1 s** | 13.4 s | 1.4 s | ~1.6 GiB |
| `assimp info Hydralisk_ma.ma` | **~84.6 s** | 81.7 s | 2.1 s | ~1.9 GiB |
| `assimp dump … -b -s -r` | ~14.8 s | 12.5 s | 2.1 s | ~1.6 GiB |
| `assimp dump … -b -s` | ~15.6 s | 12.5 s | 2.8 s | ~1.6 GiB |
| `assimp info minimal_header.ma -r` | <0.01 s | — | — | ~10 MiB |

Importer-reported raw import time (`info -r`): ~14.5 s. Without `-r`, post-process
inflates mesh/vert counts (e.g. ~35 meshes / ~10.3 M verts) while triangle count
stays ~8.90 M.

## Assimp status (experimental)

| Channel | Status |
|---------|--------|
| Identify / `//Maya` + `.ma` | **yes** |
| `requires` / `fileInfo` / units → metadata | **yes** |
| Transform hierarchy (`createNode` + `-p`, local T/R/S) | **yes** |
| Mesh `.vt` / `.ed` / `.fc` → triangulated `aiMesh` | **yes** |
| UVs (`uvsp` + `mu`) | **yes** (complete sets only) |
| Materials / colors via shadingEngine | **partial** (authored channels + resolved float3 connects) |
| Lights / full MR utility eval / file textures / `.mb` | **no** |

### Material channel map (Assimp keys)

| Maya / mia | Assimp |
|------------|--------|
| `.c` / `.color` / mia `.S01` (± `.S00` weight) | `AI_MATKEY_COLOR_DIFFUSE`, `AI_MATKEY_BASE_COLOR` |
| `.ambc` | `AI_MATKEY_COLOR_AMBIENT` |
| `.sc` / mia `.S04` | `AI_MATKEY_COLOR_SPECULAR` (+ `COLOR_REFLECTIVE` for S04) |
| `.it` | `AI_MATKEY_COLOR_EMISSIVE` |
| `.tr` | `AI_MATKEY_COLOR_TRANSPARENT`, `AI_MATKEY_OPACITY` = `1-avg(tr)` |
| `.rfl` / mia `.S03` | `AI_MATKEY_REFLECTIVITY` |
| `.cp` | `AI_MATKEY_SHININESS` |
| mia `.S05` | `$mat.mayaReflGloss` (raw; not remapped to Phong exponent) |
| shader type name | `$mat.mayaShaderType` |
| `mib_cie_d` → color (CIE-D from T + I) | diffuse/base + `$mat.mayaCieTemperature` / `$mat.mayaCieIntensity` |
| other unresolved color connect | `$mat.mayaDiffuseConnectedFrom` |

Upstream tracking: [#3076](https://github.com/assimp/assimp/issues/3076).

## Quick tests

| File | Notes |
|------|-------|
| `Hydralisk_ma.ma` | Large GoZ→Maya 2009 ASCII; primary RE + perf fixture |
| `test/models/Maya/minimal_header.ma` | Tiny identify + UV + lambert fixture |
