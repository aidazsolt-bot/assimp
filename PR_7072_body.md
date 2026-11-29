## Summary

We spent several days trying to make Assimp's **deprecated** `.blend` importer a bit more useful across real Blender 2.x through 5.x files. This PR is the result, offered as **take it or leave it**.

Upstream already documents BLEND as deprecated ([Fileformats.md](https://github.com/assimp/assimp/blob/master/doc/Fileformats.md), discussion in #5348 / #5350 / #5370). We are not asking anyone to un-deprecate it or commit to long-term maintenance. If this is useful, merge (or cherry-pick); if not, close with no hard feelings.

We also know Blender core's position: Brecht (Blender) wrote that one should not write a `.blend` reader/writer — it is Blender's internal file format, with no guarantee of stability or documented quirks ([devtalk](https://devtalk.blender.org/t/blend-file-errors/15985/2)). This PR does not claim otherwise; it is a best-effort improvement of the existing Assimp importer only.

**Please do not expect too much from the import result.** Blender is not a magic "the file is the finished picture" tool. What it does is wire components together through emitters and related links, put modifiers (and similar operators) in between, and only then produce the look via scene evaluation and rendering. That render result therefore lives largely in the **scene extension and the subsequent render**, not as a self-contained dump inside the model data alone. The models are mainly a **Grundgerüst** — object / mesh / material hierarchy and related DNA — not the finished Blender image.

### What this changes (high level)

- Zstandard-compressed `.blend` (Blender 3+ default): stream decompress via system libzstd or vendored `contrib/zstd` (`ASSIMP_BLEND_SUPPORT_ZSTD`)
- Format v1 / `LargeBHead8` headers (Blender 5 era)
- DNA `pad_up_4`, pre-2.5 `void*` DNA, dangling-pointer null policy
- Per-ID datamap scoping; version-gated CustomData / AttributeStorage mesh hydrate
- Named multi-UV layers up to `AI_MAX_NUMBER_OF_TEXTURECOORDS`
- Assimp `DefaultMaterial` policy; drop procedural `$tex.file` invents
- Image embeds: every DNA `Image` ID block with packed bytes (`Image.packedfile` / `Image.packedfiles`) as `aiTexture`
- Relative texture paths: strip Blender `//` and map `/` to the OS path separator
- BI `MTex` + Cycles Principled flatten to typed `aiMaterial` keys (no inventing missing factors; no promoting `ShaderNodeValue` float to RGB albedo)
- `AI_MATKEY_UVWSRC` from `MTex.uvname` and `ShaderNodeUVMap`: named `uv_map` by mesh layer name; empty / TexCoord.UV / unlinked Image Vector = Blender default/render UV (`active_rnd` promoted to Assimp set 0). No silent UVWSRC 0 when the name does not resolve
- **How a Blender Image Texture becomes a typed Assimp map:** From a Principled (or BI `MTex`) socket the importer walks node links upstream (through groups and Mix Color/RGB: Fac≈0 → Color1, Fac≈1 → Color2, else Color1 then Color2; Fac is never the texture) until it hits an Image Texture node, then writes that image into the matching typed `aiMaterial` slot (e.g. Base Color, Normal). No filename guessing / name-score, no pixel bake or color mix — only **which texture** that slot gets. Unlinked scalar/color sockets use DNA `default_value` only (never invent Fac 0.5)
- Grease Pencil 3: materials + packed fill/stroke images embed and assign; **no** GP stroke meshes. Legacy GP logged as unsupported
- Emission: if Color walks to an Image Texture, that image is also written to BASE_COLOR/DIFFUSE
- Scene graph: `master_collection` objects parented via `Object.parent` (not a flat collection dump)
- Cameras / lights as typed `aiCamera` / `aiLight` (incl. sensor FOV/aspect, ortho width)
- Armature: bone `aiNode` tree under the armature object; `pose.bones[…]` Actions as typed `aiNodeAnim`
- Camera Object Action / NLA strip Actions as typed `aiNodeAnim` (TRS)
- Scene metadata: `AI_METADATA_SOURCE_FORMAT` / `_VERSION` / `_GENERATOR` from the file header; Asset Browser `Asset.Author` / `Asset.Description` / `Asset.Copyright` / `Asset.License` (copyright also mirrored to `AI_METADATA_SOURCE_COPYRIGHT` when present)
- Typed DNA pointers where the loader used to keep `void*` for Image / raw buffers
- Mirror and Subdivision modifiers on meshes are applied during import, so the imported vertex count can differ from the raw (pre-modifier) mesh

Binary fixtures under `test/models/BLEND/`: `BlenderDefault_250_zstd.blend`, `BlenderFormatV1_Header.blend`, `uvwsrc_named_uvmirror.blend`. **No third-party scene files are attached to this PR.**

### Presence policy (materials / nodes)

- Emit a map slot only if a `bNodeLink` chain reaches an Image Texture (or BI `MTex` image).
- Emit a scalar/color factor only from linked constants or the socket's stored `default_value`.
- Not a full Cycles evaluator (no arbitrary shader math result baking).

### Typed scene graph vs Blender modifiers

DNA can describe modifiers / particle systems, but this PR does **not** mirror them as extra `aiNode` children under the typed model root (e.g. empty `Modifier:*` / `ParticleSystem:*` under emitters). Keep object / mesh / material / bone hierarchy typed from DNA. Nesting modifier or particle-system markers into the typed hierarchy is a poor fit for tools that assume a flatter object graph. ParticleSettings are **not** emitted on node metadata in this branch.

### Known limitations (explicit)

- **Typed animations without full native coverage:** Camera and armature pose Actions are listed as typed `aiAnimation` / `aiNodeAnim`. That does **not** mean Assimp evaluates every Blender animation kind (Mesh Cache, Alembic/mesh-sequence, simulations, drivers, etc.), nor that a host gets a Blender-equivalent playback of the full scene just because an `aiAnimation` exists.
- **Linked / referenced `.blend` files:** Follow-up on `feature/blend-linked-libraries` (fork of this branch): Group/Collection instances that reference external `Library` `.blend` paths are resolved with the same `BlendNormalizeRelativePath` + `IOSystem` PushDirectory path rules as textures, loaded once per resolved `openPath` (`linkedBlends` cache), and expanded under the EMPTY instance node via `ExpandDupliInstance`. Linked ID stubs (`code`/`name` only) are filled into Group/Collection before resolve. Scene meta: `BLEND.library.N.filename` / `.resolved`. Probe `classroom.blend`: meshes **177 → 742**. Still not a full Blender library rewrite (no recursive edit-link write-back; lamps/META gaps possible).
- **Incomplete scene hierarchy:** The importer does **not** map the full Blender scene graph. Modifier stacks and shader-path / nodetree linkage graphs are not exposed as typed hierarchy links (typed side stays object / mesh / material / parent / armature bones; no modifier or shader-path node graph in the `aiNode` tree). Principled flatten into `aiMaterial` keys is a material-key summary only, not a full shader graph.

## `assimp info` comparison (in-repo fixtures)

Measured 2026-11-25.

- Assimp columns: `assimp info` (default post-process). Metrics: meshes / vertices / faces / materials / embedded textures (`m` / `v` / `f` / `mats` / `emb`).
- Blender column: same fixtures opened with our **Blender 5.3.0 Alpha** build (`blender -b`, hash `3a8dfe8e58d9`, built 2026-11-24 from `blender.git/build-host`). Counts are **raw mesh datablocks** (`v` = mesh vertices, `tri~=` = polygons triangulated for comparison with Assimp `f`). Extra fields Assimp `info` does not report as first-class scene totals in the same way: `cam` / `lit` / `obj` / `mod` / `lib` / `ps` (particle systems).

| Build | Tip |
|---|---|
| **Upstream Assimp** | `assimp/assimp` master @ `93fe5d82f` |
| **This branch** | `(improve)-blender-2x-5x` @ `21443f489` |
| **Blender (reference)** | 5.3.0 Alpha @ `3a8dfe8e58d9` (2026-11-24) |

| File | Upstream Assimp | This branch | Blender 5.3 |
|---|---|---|---|
| `BlenderDefault_248.blend` | **OK** — m=1 v=8 f=12 mats=1 emb=0 | **OK** — m=1 v=8 f=12 mats=1 emb=0 | **FAIL** — SDNA “Invalid struct size” (5.3 cannot open; Assimp still can) |
| `BlenderDefault_250.blend` | **OK** — m=1 v=24 f=12 mats=1 emb=0 | **OK** — m=1 v=24 f=12 mats=1 emb=0 | m=1 v=8 tri~=12 mats=1 emb=0; cam=1 lit=1 obj=3 |
| `BlenderDefault_250_Compressed.blend` | **OK** — m=1 v=24 f=12 mats=1 emb=0 | **OK** — m=1 v=24 f=12 mats=1 emb=0 | m=1 v=8 tri~=12 mats=1 emb=0; cam=1 lit=1 obj=3 |
| `BlenderDefault_250_zstd.blend` | **FAIL** — no GZIP / no ZSTD path | **OK** — m=1 v=24 f=12 mats=1 emb=0 | m=1 v=8 tri~=12 mats=1 emb=0; cam=1 lit=1 obj=3 |
| `BlenderDefault_262.blend` | **FAIL** — DNA pointer resolve | **OK** — m=1 v=8 f=12 mats=1 emb=0 | m=1 v=8 tri~=12 mats=1 emb=0; cam=1 lit=1 obj=3 |
| `BlenderDefault_269.blend` | **OK** — m=1 v=8 f=12 mats=1 emb=0 | **OK** — m=1 v=8 f=12 mats=1 emb=0 | m=1 v=8 tri~=12 mats=1 emb=0; cam=1 lit=1 obj=3 |
| `BlenderDefault_276.blend` | **OK** — m=1 v=8 f=12 mats=1 emb=0 | **OK** — m=1 v=8 f=12 mats=1 emb=0 | m=1 v=8 tri~=12 mats=1 emb=0; cam=1 lit=1 obj=3 |
| `test_279.blend` | **OK** — m=1 v=84 f=44 mats=1 emb=0 | **OK** — m=1 v=84 f=44 mats=1 emb=0 | m=1 v=84 tri~=44 mats=1 emb=0; cam=1 lit=1 obj=3 |
| `BlenderFormatV1_Header.blend` | **FAIL** — no GZIP / no ZSTD path | **OK** — m=1 v=24 f=12 mats=1 emb=0 | m=1 v=8 tri~=12 mats=1 emb=0; cam=1 lit=0 obj=2 mod=1 (Geometry Nodes on Cube) |
| `uvwsrc_named_uvmirror.blend` | **FAIL** — no GZIP / no ZSTD path | **OK** — m=1 v=4 f=2 mats=1 emb=0 | m=1 v=4 tri~=2 mats=1 emb=0; cam=0 lit=0 obj=1 |
| `TorusLightsCams_250_compressed.blend` | **OK** — m=1 v=2304 f=4608 mats=1 emb=0 | **OK** — m=1 v=2304 f=4608 mats=1 emb=0 | m=1 v=2304 tri~=4608 mats=0 emb=0; cam=2 lit=5 obj=8 |
| `TexturedPlane_ImageUvPacked_248.blend` | **OK** — m=1 v=4 f=2 mats=1 emb=1 | **OK** — m=1 v=4 f=2 mats=1 emb=1 | **FAIL** — SDNA “Invalid struct size” (5.3 cannot open; Assimp still can, emb=1) |

Notes:

- Where both Assimp builds succeed on these fixtures, their counts match. Assimp unlocks ZSTD / format-v1 / `BlenderDefault_262` vs upstream.
- Assimp `v` is often **higher** than Blender raw `v` on the same cube (e.g. 24 vs 8): default post-process splits vertices by UVs/normals. Compare Assimp `f` to Blender `tri~=`.
- Blender-only extras above: cameras/lights/object counts; `BlenderFormatV1_Header` has a **Geometry Nodes** modifier (not Assimp Mirror/Subsurf); `TorusLightsCams` has **mats=0** in Blender while Assimp reports `mats=1` (DefaultMaterial).
- Old 2.48 fixtures that **Blender 5.3 refuses** (`BlenderDefault_248`, `TexturedPlane_ImageUvPacked_248`) still load in Assimp — useful SDNA-compat delta, not a Blender ground-truth row.

## Test plan

- [x] `./unit --gtest_filter='utBlender*'` on `(improve)-blender-2x-5x` @ `21443f489` host build (`assimp-2x5x-buildhost/build-host`) — **27/27 PASSED** (2026-11-25)
- [x] Spot-check `assimp info` on in-repo BLEND fixtures (see comparison table above; upstream @ `93fe5d82f` vs this branch; Blender 5.3 reference column)
- [x] Short material dump on PR fixtures (Importer + `aiProcess_ValidateDataStructure`, 2026-11-25):
  - `uvwsrc_named_uvmirror.blend` — mat `uvwsrc_probe_mat`: `BASE_COLOR`/`DIFFUSE` → `stripe_probe`, **UVWSRC=1** (named UV layer, not silent 0); metallic=0, roughness=0.5 from DNA
  - `TexturedPlane_ImageUvPacked_248.blend` — packed embed `*0` (png) on `BASE_COLOR`/`DIFFUSE`, UVWSRC=0
  - `BlenderDefault_250_zstd.blend` — single `Material`, Kd only, **no** invented map slots
  - `TorusLightsCams_250_compressed.blend` — `DefaultMaterial` only (Blender mats=0)
- [ ] Maintainers: merge, cherry-pick, or close — either is fine given deprecation
