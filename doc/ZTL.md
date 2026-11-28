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
    verts = nearest preceding stride-12 array with count == maxIndex+1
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
