#### Supported file formats ####

__Importers__:

- 3D
- [3DS](https://en.wikipedia.org/wiki/.3ds)
- [3MF](https://en.wikipedia.org/wiki/3D_Manufacturing_Format)
- AC
- [AC3D](https://en.wikipedia.org/wiki/AC3D)
- ACC
- AMJ
- ASE
- ASK
- B3D
- [BVH](https://en.wikipedia.org/wiki/Biovision_Hierarchy)
- CSM
- COB
- [DAE/Collada](https://en.wikipedia.org/wiki/COLLADA)
- [DXF](https://en.wikipedia.org/wiki/AutoCAD_DXF)
- ENFF
- [FBX](https://en.wikipedia.org/wiki/FBX)
- [glTF 1.0](https://en.wikipedia.org/wiki/GlTF#glTF_1.0) + GLB
- [glTF 2.0](https://en.wikipedia.org/wiki/GlTF#glTF_2.0):
  At the moment for glTF2.0 the following extensions are supported:
  + KHR_lights_punctual ( 5.0 )
  + KHR_materials_pbrSpecularGlossiness ( 5.0 )
  + KHR_materials_unlit ( 5.0 )
  + KHR_texture_transform ( 5.1 under test )
  Custom / underscore vertex attributes and mesh/primitive extras are exposed via the
  ABI-safe [sidecar API](Sidecar.md) (`include/assimp/sidecar.h`).
  Unmapped material extensions such as `KHR_materials_iridescence` use the material
  sidecar (`aiMaterialSidecar`) until typed MATKEYs exist.
  `KHR_animation_pointer` channels that are not classic node TRS/weights use the
  animation sidecar (`aiAnimationSidecar`).
  `KHR_implicit_shapes` / `KHR_physics_rigid_bodies` use the scene-level physics
  sidecar (`aiPhysicsSidecar`).
  `KHR_gaussian_splatting` uses the typed [Gaussian API](GaussianSplatting.md)
  (`aiGetGaussianSplat`) plus mesh-sidecar extension JSON.
- HMB
- IFC-STEP
- IQM
- IRR / IRRMESH
- [LWO](https://en.wikipedia.org/wiki/LightWave_3D)
- LWS
- LXO
- MA (Maya ASCII)
   - **Experimental:** hierarchy, polymesh `.vt`/`.ed`/`.fc`, `uvsp`/`mu` UVs,
     lambert/mia diffuse via shadingEngine bindings. No `.mb` / file textures.
     Coverage schematic, RE sources, chunk/parser stats, and Hydralisk
     performance: [doc/MAYA.md](MAYA.md). Upstream request:
     https://github.com/assimp/assimp/issues/3076
- [M3D](https://bztsrc.gitlab.io/model3d)
   - **REQUIRES OPT-IN:** enable cmake options `ASSIMP_BUILD_M3D_IMPORTER`/`ASSIMP_BUILD_M3D_EXPORTER`
      - NOTE: author of `M3D` format abandoned assimp support; implementation is incomplete and buggy.
- MD2
- MD3
- MD5
- MDC
- MDL
- MESH / MESH.XML
- MOT
- MS3D
- NDO
- NFF
- [OBJ](https://en.wikipedia.org/wiki/Wavefront_.obj_file)
- [OFF](https://en.wikipedia.org/wiki/OFF_(file_format))
- [OGEX](https://en.wikipedia.org/wiki/Open_Game_Engine_Exchange)
- [PLY](https://en.wikipedia.org/wiki/PLY_(file_format)) — see also [PLY.md](PLY.md) (mesh vs. 3DGS `f_dc_*` / `f_rest_*`)
- SPZ (Niantic Labs compressed 3DGS) — see [GaussianSplatting.md](GaussianSplatting.md)
- SPLAT (antimatter15 binary 3DGS) — see [GaussianSplatting.md](GaussianSplatting.md)
- KSPLAT (mkkellogg GaussianSplats3D) — see [GaussianSplatting.md](GaussianSplatting.md)
- PMX
- PRJ
- Q3O
- Q3S
- RAW
- SCN
- SIB
- SMD
- [STP](https://en.wikipedia.org/wiki/ISO_10303-21)
- [STL](https://en.wikipedia.org/wiki/STL_(file_format))
- TER
- UC
- [USD](https://en.wikipedia.org/wiki/Universal_Scene_Description)
   - **REQUIRES OPT-IN:** enable cmake option `ASSIMP_BUILD_USD_IMPORTER`
   - To use latest v1.0.0 USD release also enable cmake option `ASSIMP_USD_BETA`
- VRML/WRL
   - **REQUIRES OPT-IN:** enable cmake option `ASSIMP_BUILD_VRML_IMPORTER`
- VTA
- X
- [X3D](https://en.wikipedia.org/wiki/X3D)
- XGL
- ZGL
- ZTL (ZBrush Tool)
   - **Experimental / limited:** proprietary binary. Polymesh SubTools via PackBits
     coded arrays (ZBrush **4.0** codec tag **5**, **4.x R3+** codec tag **6**):
     verts / faces / polygroups / optional UVs / tool transform.
   - Materials/BPR/layers: property names may exist in-tool; image maps not confirmed
     on Hydralisk fixtures and are not imported. Byte vs semantic coverage in
     [doc/ZTL.md](ZTL.md).
   - Full schematic + coverage matrix + RE provenance (third-party vs local findings):
     [doc/ZTL.md](ZTL.md).

Note: support for [BLEND](https://en.wikipedia.org/wiki/.blend_(file_format)) is deprecated.
It is too time-consuming to maintain an undocumented format which contains so much more than we need.

Additionally, some formats are supported by dependency on non-free code or external SDKs (not built by default):

- [C4D](https://en.wikipedia.org/wiki/Cinema_4D) (https://github.com/assimp/assimp/wiki/Cinema4D-&-Melange) IMporting geometry + node hierarchy are currently supported

__Exporters__:

- DAE (Collada)
- STL
- OBJ
- PLY
- X
- 3DS
- JSON (for WebGl, via https://github.com/acgessler/assimp2json)
- ASSBIN
- STEP
- [PBRTv4](https://github.com/mmp/pbrt-v4)
- glTF 1.0 (partial)
- glTF 2.0 (partial)
- 3MF ( experimental )
- FBX ( experimental )
