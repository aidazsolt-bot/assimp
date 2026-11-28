# ZBrush Tool (`.ztl`) — Assimp coverage

Proprietary Pixologic/Maxon format. This document is the schematic reference for
what Assimp's experimental `ZTLImporter` reads. See also `code/AssetLib/ZTL/`.

## Version matrix (what Assimp imports)

Legend for the coverage column:

| Symbol | Meaning |
|--------|---------|
| **100%** | Channel fully decoded into `aiScene` for polymesh SubTools that use the coded-array layout below |
| **partial** | Decoded when present and valid; otherwise omitted (never invented) |
| **no** | Not imported |

| ZBrush tool header | Nested codec tag | Chunk PackBits offset | Identify / root | Verts (stride 12) | Faces (16) | Polygroups (4) | UVs (8) | Tool transform | Materials / BPR / polypaint / layers / ZSphere cage / textures / `.zpr` |
|--------------------|------------------|-----------------------|-----------------|-------------------|------------|----------------|---------|----------------|---------------------------------------------------------------------------|
| **4.0** (`"4.0"`) | **5** | **+0** (no prefix) | **100%** | **100%** | **100%** | **100%** | **partial** | **100%** | **no** |
| **4.x R3+** (e.g. `"4.31"`) | **6** | **+4** opaque prefix | **100%** | **100%** | **100%** | **100%** | **partial** | **100%** | **no** |
| Outer tag **4** + codec **6** (some later tools) | **6** | **+4** | **100%** | **100%** | **100%** | **100%** | **partial** | **100%** | **no** |
| Other / unknown layouts | — | — | identify only | **no** | **no** | **no** | **no** | **no** | **no** |

Notes:

- **UVs:** stride-8 arrays are decoded, then accepted only if samples look like real
  UVs (finite, mostly in `[-0.25, 1.25]`). Texture-Off / placeholder streams are dropped.
- **Transform:** when the `0x00008803 0x00008803` + scale/translation marker is found
  near a SubTool, positions become `(x-tx)*s, (-y-ty)*s, (-z-tz)*s`.
- **Not 100% of a ZBrush scene:** only polymesh geometry that uses this TLV coded-array
  pattern. Adaptive Skin / ZSphere *control* cages, 3D layers, polypaint, BPR materials,
  and embedded textures are out of scope.

## On-disk schematic (covered vs not)

```text
+==============================================================================+
| .ztl FILE                                                                    |
+==============================================================================+
|                                                                              |
|  [COVERED] Header                                                            |
|  +------------------------------------------------------------------------+  |
|  | char[]  magic        "ZBrush File"                                     |  |
|  | char[]  copyright    NUL-terminated ASCII                              |  |
|  | ...     opaque pad                                                     |  |
|  | char[3] "LTZ"        reversed extension marker                         |  |
|  | ...     opaque                                                         |  |
|  | char[]  version      e.g. "4.0" / "4.31"  (NUL-terminated)             |  |
|  +------------------------------------------------------------------------+  |
|                                                                              |
|  [COVERED] TLV record stream  (little-endian)                                |
|  +------------------------------------------------------------------------+  |
|  | u32 START = 0x00018003                                                 |  |
|  | u16 tag                                                                |  |
|  | u32 recordLen          // bytes from START through END inclusive       |  |
|  | u8  payload[recordLen - 14]                                            |  |
|  | u32 END   = 0x00008803                                                 |  |
|  +------------------------------------------------------------------------+  |
|                                                                              |
|  Name-ish records (tag 0x000C / 0x000E, short)  [COVERED as SubTool labels]|
|                                                                              |
|  Coded geometry array  [COVERED]                                             |
|  +------------------------------------------------------------------------+  |
|  | START  tag = 3 | 4                                                     |  |
|  |   u32  unknownA          // often 1024                                 |  |
|  |   u32  strideBytes       // 12 | 16 | 8 | 4                            |  |
|  |   u8   1                                                               |  |
|  |   u32  N                 // element count                              |  |
|  |   u32  N                 // duplicate                                  |  |
|  |   u8   1                                                               |  |
|  |   START  tag = 5 (ZB 4.0) | 6 (ZB 4.x R3+)     <--- version fork      |  |
|  |     u32  uncompressedBytes = N * strideBytes                           |  |
|  |     u16  elem = strideBytes                                            |  |
|  |     u16  stride = strideBytes                                          |  |
|  |     u32  flag = 1                                                      |  |
|  |     u32  unknown         // often 131064                               |  |
|  |     u32  numChunks                                                     |  |
|  |     u32  chunkSizes[numChunks]                                         |  |
|  |     for each chunk of size S:                                          |  |
|  |       tag5: packbits[S]              // ZBrush 4.0                     |  |
|  |       tag6: opaque[4] + packbits[S-4]// ZBrush 4.x R3+                 |  |
|  |         PackBits RLE                                                   |  |
|  |         -> planar byte-unshuffle per 32-bit lane                       |  |
|  |         -> float32  OR  int32 / 2^20                                   |  |
|  |   END                                                                  |  |
|  | END                                                                    |  |
|  +------------------------------------------------------------------------+  |
|                                                                              |
|  Stride meanings (when paired into a SubTool):                               |
|    12 -> vertices xyz          [COVERED -> aiMesh::mVertices]                |
|    16 -> face quad u32x4       [COVERED -> triangulated aiFace;             |
|                                 0xFFFFFFFF or v3==v2 => triangle]            |
|     8 -> UV-like               [PARTIAL -> mTextureCoords[0] if valid]       |
|     4 -> polygroup per face    [COVERED -> metadata + packed mColors[0]]     |
|                                                                              |
|  Tool transform marker  [COVERED when found near SubTool]                    |
|  +------------------------------------------------------------------------+  |
|  | u32 0x00008803                                                         |  |
|  | u32 0x00008803                                                         |  |
|  | f32 scaleX, scaleY, scaleZ   // uniform; invScale = 1/scaleX            |  |
|  | f32 tx, ty, tz                                                         |  |
|  +------------------------------------------------------------------------+  |
|                                                                              |
|  [NOT COVERED]                                                               |
|    BPR / material blobs, polypaint / MRGB, texture images, 3D layers,        |
|    ZSphere *cage* topology (as spheres), GoZ project links, .zpr as project, |
|    animation, lights, cameras, UV Master islands unless stride-8 validates   |
|                                                                              |
+==============================================================================+
```

## Pairing SubTools (Assimp)

```text
scan coded arrays in file order
  for each face array (stride 16):
    maxIndex = max(face indices except 0xFFFFFFFF)
    verts = nearest preceding stride-12 with count == maxIndex+1
            else nearest preceding with count >= maxIndex+1   [4.0 Adaptive Skin]
    uvs   = stride-8 between verts and faces with same count   [optional]
    groups= first stride-4 after faces with count == faceCount [optional]
    xform = transform marker in neighborhood                  [optional]
    emit aiNode + aiMesh (triangulated)
```

## Quick tests used in development

| File | Header | Expected |
|------|--------|----------|
| `Hydralisk.ZTL` (4R3 pack) | 4.31, codec **6** | many SubTool meshes |
| `Hydralisk_3D.ZTL` | 4.0, codec **5** | SubTool meshes (after tag-5 support) |
| `test/models/ZTL/minimal_header.ztl` | 4.31 stub | incomplete scene, chunk metadata only |

## Reverse-engineering sources

There is **no official** Pixologic/Maxon `.ztl` specification. Assimp's loader is
built from public community RE plus local probes against the Hydralisk fixtures.
This section separates **third-party inputs** from **findings made in this work**.

### Third-party / prior art (used as leads)

| Source | What we took from it |
|--------|----------------------|
| [JensRestemeier/zbrformat](https://github.com/JensRestemeier/zbrformat) (and related notes) | TLV framing idea: `START = 0x00018003`, `END = 0x00008803`, record = tag + length |
| [crisprintsstuff/OxyBrush](https://github.com/crisprintsstuff/OxyBrush) `crates/oxy-ztl` (`parser.rs`, `rle.rs`) | Multi-chunk PackBits decompress; planar byte-unshuffle; float vs `int32/2^20`; outer stride 12/16/4; transform signature `0x00008803×2` + scale/translation; Y/Z flip when applying transform; SubTool name tags `0x000C` / `0x000E`; preference for keeping larger vert/face buffers per named region |
| ZBrushCentral threads on ZTL parsing (community discussion) | Confirmation that the format is undocumented; no authoritative layout beyond “tool/project binary” |
| GoZ / public ZBrush docs (high level only) | Context that GoZ and tool files are separate pipelines; not used as a byte-level layout |

OxyBrush was treated as a **MIT/Apache-licensed reference implementation** to
cross-check decode steps. Assimp’s C++ code is a clean-room port of the
*understood behavior*, not a line copy of the Rust crate.

### Observed / derived in this Assimp work (Hydralisk probes)

Fixtures: `Hydralisk.ZTL` (header `4.31`) and `Hydralisk_3D.ZTL` (header `4.0`).

| Finding | How |
|---------|-----|
| Magic `"ZBrush File"` + `LTZ` + version string | Hex/header dump of both fixtures |
| Outer mesh wrapper tag **3** with payload `u32 A, u32 stride, u8 1, u32 N, u32 N, u8 1` | Pattern search matching OBJ/ZTL vertex counts on `Hydralisk.ZTL` |
| Nested codec tag **6** on 4.31 vs tag **5** on 4.0 | Side-by-side compare of first coded arrays in both files |
| Chunk PackBits: tag **6** needs **+4** prefix, tag **5** needs **+0** | A/B decode: skip 0 vs 4 → sane AABB / face indices only for the matching skip |
| Stride **8** UV-like arrays exist but are often invalid when Texture Off | Decode + domain filter (`[-0.25, 1.25]`); Hydralisk samples rejected |
| Face↔vert pairing by `maxIndex+1`, with `vertCount >= need` fallback | Validated on 4.31 (exact counts); required on 4.0 Adaptive Skin / ZSphere skins where point buffers can be larger than indexed verts |
| Polygroups as stride-4 parallel to faces | Same outer/codec envelope; IDs stored in metadata + packed `mColors[0]` |
| Transform markers mostly identity scale on Hydralisk but still apply Y/Z flip | Scan for transform signature near SubTool ranges |
| `Hydralisk_3D.ZTL` names (`Skin_ZSphere*`, GoZ paths) | Name-tag scan; explains non-1:1 HD buffers vs face counts |
| Materials/BPR/Texture/Layer/Mask as **property names** only; no valid embedded JPEG/PNG maps | ASCII marker scan + PIL on `\xff\xd8\xff` candidates (false positives inside PackBits) |
| Byte share: ~99.7–99.9% PackBits geometry arrays; ~0.1–0.3% outside (settings/props) | Nested TLV scan; unique byte ranges of stride 12/16/8/4 coded arrays vs file size |

### Explicitly not claimed

- Full official coverage of every ZBrush major/minor release
- Polypaint, BPR materials, texture blobs, `.zpr` as a project container
- That OxyBrush and Assimp will always agree on SubTool *splitting* (Assimp pairs
  by face index range; OxyBrush also keys off name changes and “largest buffer wins”)

## Materials, textures, and unmapped share (Hydralisk probes)

Measured on the two development fixtures (not a universal ZBrush guarantee).

### What is in the file vs what Assimp imports

| Kind | Present in fixtures? | Assimp |
|------|----------------------|--------|
| Polymesh verts / faces / polygroups / tool transform | yes (coded arrays) | imported |
| UV-like stride-8 streams | yes; often invalid when Texture Off | decode + domain filter; often dropped |
| BPR / material **UI property names** (`BPR Material Blend`, `Texture On`, `Colorize`, `UV Map Size`, …) | yes, per SubTool, in the small non-geometry region | **not** imported |
| Layer / Mask property names | yes (settings region) | **not** imported |
| Embedded texture **image maps** (JPEG/PNG/TIFF) | **no** valid images found; `\xff\xd8\xff` hits inside PackBits fail to open as JPEG | **not** imported |
| Polypaint / MRGB as a clear channel | not confirmed on these fixtures (`MRGB` four-byte hits look like binary coincidence) | **not** imported |

ZBrush often keeps look textures outside the tool (export pack / `.zpr` / host maps). A `.ztl` can still carry **flags and blend settings** without shipping the maps.

### Byte coverage vs semantic coverage

Two different questions:

```text
Hydralisk.ZTL   (4.31, ~132 MiB)
  PackBits geometry coded arrays (stride 12/16/8/4):  ~99.7% of file bytes
  Outside those arrays (settings / props / names):    ~0.3%
  Of which material/texture *maps*:                   ~0  (names/flags only)
  Stride-8 UV-like share of file:                     ~0.4%  (often rejected)

Hydralisk_3D.ZTL (4.0, ~201 MiB)
  PackBits geometry coded arrays:                     ~99.9%
  Outside those arrays:                               ~0.1%
  Embedded image maps:                                ~0
  Stride-8 UV-like share of file:                     ~13%   (large; often rejected)
```

- **By file volume:** almost all bytes are geometry PackBits we already know how to decompress; only ~0.1–0.3% sits outside those arrays.
- **By feature/channel:** materials, BPR, layers, masks, and texture maps are **unmapped** (0% of that channel class). UVs are structurally present but frequently not assigned to `aiScene` after the domain gate.

So “~0.2% of the file unmapped by bytes” does **not** mean “~0.2% of ZBrush features left” — the missing look pipeline lives in that small settings slice (and often outside the `.ztl` entirely).

## Pairing note (4.0 Adaptive Skin)

When `maxIndex+1` does not equal a preceding stride-12 count, Assimp selects the
nearest preceding vertex array with `elementCount >= maxIndex+1` and keeps the
full buffer (faces simply do not reference surplus points). This was required for
`Hydralisk_3D.ZTL` and is documented here so it is not mistaken for an invented
vertex set.

## Coded-array discard rates (importer)

`FindCodedArrays` accepts every outer tag 3/4 + codec 5/6 record that matches the
stride header. `BuildSubTools` then **pairs** face arrays to verts/UVs/polygroups.
Anything discovered but not referenced by a SubTool is treated as an unused /
“spurious for mesh emit” coded array (still valid TLV, just not wired into
`aiScene`).

Scene metadata (after import):

| Key | Meaning |
|-----|---------|
| `ZTL_codedBytesTotal` / `Used` / `Unused` | Sum of outer TLV `recordBytes` for all / paired / unpaired coded arrays |
| `ZTL_codedDiscardPercent` | `100 * Unused / Total` |
| `ZTL_codedUnusedArrayCount` | Count of unpaired coded arrays |
| `ZTL_unusedCodedBytesStride{4,8,12,16}` | Unused bytes split by stride |
| `ZTL_uvDiscardPercent` | Share of stride-8 bytes not accepted as UVs |
| `ZTL_surplusVertPercent` | In **emitted** meshes: verts stored but above `maxIndex+1` |

### Hydralisk fixture measurements

| Metric | `Hydralisk_3D.ZTL` (4.0) | `Hydralisk.ZTL` (4.31) |
|--------|--------------------------|-------------------------|
| Coded arrays found | 96 (30×12, 22×16, 22×8, 22×4) | 96 (same shape) |
| **Coded bytes discarded (unpaired)** | **~89.6%** | **~2.1%** |
| Unused breakdown | almost all orphan **stride-12** HD buffers + **100%** of stride-8 UVs | mostly UVs + a few orphan verts/faces |
| Surplus verts inside paired meshes | **~76.4%** of stored verts unused by face indices | **~0%** (exact `needVerts` match) |
| Authored faces dropped (OOB) | **0%** → tris emitted = 2× quads / 1× tris | **0%** |
| PackBits chunks rejected on face path | ~0% | ~0.2% |

Why `Hydralisk_3D` looks “incomplete”: ZBrush 4.0 Adaptive Skin / ZSphere skins
store large point buffers (and extra HD levels as separate stride-12 arrays) while
the paired face arrays only index a small cage/skin subset. Assimp still emits all
points of the chosen buffer (surplus kept), and leaves unpaired HD arrays out of
the scene — that is the ~90% coded-byte discard, not missing face triangles from
arrays that *did* pair (those triangulate fully).
