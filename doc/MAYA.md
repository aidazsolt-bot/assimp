# Maya ASCII (`.ma`) — Assimp coverage

Experimental importer target for Autodesk Maya ASCII scenes. Binary `.mb` is
**out of scope** (proprietary; needs Maya/runtime evaluation of the modifier
stack — see upstream [#3076](https://github.com/assimp/assimp/issues/3076) and
epic [#6097](https://github.com/assimp/assimp/issues/6097)).

## Reverse-engineering sources

### Third-party / prior art (used as leads)

| Source | What we took from it |
|--------|----------------------|
| [Autodesk Maya 2011 Help — Organization of Maya ASCII files](https://download.autodesk.com/us/maya/2011help/files/Maya_ASCII_file_format_Organization_of_Maya_ASCII_files.htm) | File must start with `//Maya`; section order: header → references → `requires` → `currentUnit` → `fileInfo` → nodes/`setAttr`/`parent` → script nodes → disconnects → `connectAttr`; `createNode` selects the node for following `setAttr`; only non-default attrs are written |
| MEL command reference (createNode / setAttr / connectAttr / parent) | Flag meanings (`-n`, `-p`, `-s`, `-type`) |
| [cgkit `mayaascii`](https://github.com/yamins81/cgkit/blob/master/cgkit/mayaascii.py) | Confirms `.ma` is a MEL *subset* parsed as commands (expressions not evaluated); callback-style reader pattern |
| Upstream Assimp [#3076](https://github.com/assimp/assimp/issues/3076) | Feature request for `.ma`/`.mb`; maintainer note that full fidelity is harder than Blender; Okino quote that modifier stack needs Maya |

### Observed / derived on `Hydralisk_ma.ma` (this work)

Fixture: `3D-Objekte/Blender/Hydralisk_ma/Hydralisk_ma.ma` (~605 MiB, ~13.88 M lines).

| Finding | How |
|---------|-----|
| Header `//Maya ASCII 2009 scene`, `requires maya "2009"`, Mental Ray / stereo plugins | File head |
| Units: `currentUnit -l centimeter -a degree -t film` | Same |
| Product: Maya Unlimited 2009 x64 | `fileInfo` |
| **99** `createNode` total; **31** `transform`, **24** `mesh`, plus cameras/lights/MR/shading | Stream count |
| Hierarchy under `Models` → SubTool-like parts (`Hat`, `Torso`, `Face`, …) with `mesh` children `*Shape` | `createNode … -p` |
| GoZ provenance: dynamic `GoZBrushID` string attr (often `"Hydralisk"`) | `addAttr` / `setAttr` |
| Mesh geometry is classic Maya poly storage: **`.vt`** (float3 points), **`.ed`** (edge triples), **`.fc`** (`-type "polyFaces"`) | `setAttr -s N ".vt"` etc. |
| `polyFaces` lines like `f 3 -36943 458362 43895` — face = N signed edge indices (sign = edge direction) | Sample around first large `.fc` block |
| Authored sizes (sum of SubTool meshes): **~4.45 M** verts, **~8.90 M** faces; largest piece `ArmsShape` (~1.80 M vt / ~3.61 M fc) | Per-mesh `-s` headers |
| UVs mostly absent as full arrays; `uvst[0].uvsn = "map1"` present; one small `uvst[0].uvsp` float2 block near end | Search |
| Materials: `mia_material_x`, `lambert`, `shadingEngine`, Mental Ray nodes; no embedded texture image blobs spotted in first pass | Tail `createNode` + `connectAttr` |
| No `file -r` references in this fixture | Command count |
| `.mb` not present alongside; ASCII only | Directory listing |

### Explicitly not claimed

- Ability to evaluate Maya construction history / deformers without Maya
- Binary `.mb` support
- Full Mental Ray / mia_material graphs → `aiMaterial`
- That every `.ma` version (2009…202x) uses the same mesh attr layout

## On-disk schematic (Hydralisk-shaped ASCII)

```text
//Maya ASCII <year> scene          [REQUIRED magic prefix //Maya]
//Name: ...
requires maya "...";
requires <plugin> "...";           [optional]
currentUnit -l ... -a ... -t ...;
fileInfo "application" "maya";
...
createNode transform -n "Models";
createNode transform -n "Hat" -p "Models";
  addAttr ... GoZBrushID ...
  setAttr ...
createNode mesh -n "HatShape" -p "Hat";
  setAttr -s V ".vt";
  setAttr ".vt[0:k]" x y z ...     [chunked float3]
  setAttr -s E ".ed";
  setAttr ".ed[0:k]" a b c ...     [edge: v0 v1 smooth?]
  setAttr -s F ".fc";
  setAttr ".fc[0:k]" -type "polyFaces"
    f N e0 e1 ...                  [signed edge indices]
...
connectAttr ...;
```

## Assimp status (experimental)

| Channel | Status |
|---------|--------|
| Identify / `//Maya` + `.ma` | **yes** (`MAImporter`) |
| `requires` / `fileInfo` / units → scene metadata | **yes** |
| Transform hierarchy (`createNode` + `-p`, local T/R/S) | **yes** |
| Mesh `.vt` / `.ed` / `.fc` → triangulated `aiMesh` | **yes** (signed edge refs = `-(index+1)` when reversed) |
| UVs (`uvst[].uvsp` float2 + `mu` per face) | **yes** (expands verts when UV indices present) |
| Materials (`lambert` / `phong` / `blinn` / `mia_material_x` via shadingEngine `.dsm`) | **yes** (diffuse color; no texture maps yet) |
| Lights / full Mental Ray graphs / file textures | **no** |
| `.mb` | **no** |

### Hydralisk_ma.ma import check (raw)

| Metric | Result |
|--------|--------|
| Meshes emitted | 23 |
| Vertices | ~4 453 199 (slightly higher after UV expand on `pPlaneShape1`) |
| Triangles | ~8 904 858 |
| Meshes with UVs | 1 (`pPlaneShape1`; SubTools have `map1` name only, no `uvsp`) |
| Materials | `MA_Default`, `mia_material_x1` (diffuse ~0.936), `lambert2` |
| Shading bindings | Hydralisk shapes → `mia_material_x1SG` |
| Wall (info -r, this host) | ~15–16 s |

Upstream tracking: [#3076](https://github.com/assimp/assimp/issues/3076).

## Quick tests

| File | Notes |
|------|-------|
| `Hydralisk_ma.ma` | Large GoZ→Maya 2009 ASCII; primary RE fixture |
| `test/models/Maya/minimal_header.ma` | Tiny identify stub |
