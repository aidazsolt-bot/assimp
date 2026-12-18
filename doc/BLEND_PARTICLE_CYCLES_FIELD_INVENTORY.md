# ParticleSettings + Cycles shade-module field inventory (blender.git)

Generated from blender.git tags 2.79-5.0. Presence emit only when file SDNA/IDProp resolves.

## ParticleSettings DNA union
Count: 131

- v2.79: 122 fields
- v2.80: 122 fields
- v2.83: 122 fields
- v2.90.0: 122 fields
- v2.93.0: 122 fields
- v3.0.0: 121 fields
- v3.3.0: 121 fields
- v3.6.0: 121 fields
- v4.0.0: 121 fields
- v4.2.0: 121 fields
- v4.5.0: 122 fields
- v5.0.0: 122 fields

## Cycles PropertyGroups (shade modules) -> bag key
### CyclesCurveRenderSettings (`cycles_curves.*`)
- `cycles_curves.cull_backfacing` — tags: v2.79, v2.80, v2.83
- `cycles_curves.maximum_width` — tags: v2.79
- `cycles_curves.minimum_width` — tags: v2.79
- `cycles_curves.primitive` — tags: v2.79, v2.80, v2.83
- `cycles_curves.resolution` — tags: v2.79, v2.80, v2.83
- `cycles_curves.shape` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0, v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles_curves.subdivisions` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0, v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles_curves.use_curves` — tags: v2.79, v2.80, v2.83

### CyclesCurveSettings (`cycles.*`)
- `cycles.radius_scale` — tags: v2.79
- `cycles.root_width` — tags: v2.79
- `cycles.shape` — tags: v2.79
- `cycles.tip_width` — tags: v2.79
- `cycles.use_closetip` — tags: v2.79

### CyclesLampSettings (`cycles.*`)
- `cycles.cast_shadow` — tags: v2.79
- `cycles.is_portal` — tags: v2.79
- `cycles.max_bounces` — tags: v2.79
- `cycles.samples` — tags: v2.79
- `cycles.use_multiple_importance_sampling` — tags: v2.79

### CyclesLightSettings (`cycles.*`)
- `cycles.cast_shadow` — tags: v2.80, v2.83, v2.90.0, v2.93.0, v3.0.0, v3.3.0, v3.6.0, v4.0.0
- `cycles.is_caustics_light` — tags: v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.is_portal` — tags: v2.80, v2.83, v2.90.0, v2.93.0, v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.max_bounces` — tags: v2.80, v2.83, v2.90.0, v2.93.0, v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.samples` — tags: v2.80, v2.83, v2.90.0, v2.93.0
- `cycles.use_multiple_importance_sampling` — tags: v2.80, v2.83, v2.90.0, v2.93.0, v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0

### CyclesMaterialSettings (`cycles.*`)
- `cycles.displacement_method` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0, v3.0.0, v3.3.0, v3.6.0, v4.0.0
- `cycles.emission_sampling` — tags: v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.homogeneous_volume` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0, v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0
- `cycles.sample_as_light` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0, v3.0.0, v3.3.0
- `cycles.use_bump_map_correction` — tags: v4.2.0, v4.5.0, v5.0.0
- `cycles.use_transparent_shadow` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0, v3.0.0, v3.3.0, v3.6.0, v4.0.0
- `cycles.volume_interpolation` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0, v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.volume_sampling` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0, v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.volume_step_rate` — tags: v2.83, v2.90.0, v2.93.0, v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0

### CyclesObjectSettings (`cycles.*`)
- `cycles.ao_distance` — tags: v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.dicing_rate` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0, v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0
- `cycles.is_caustics_caster` — tags: v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.is_caustics_receiver` — tags: v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.is_holdout` — tags: v2.80, v2.83, v2.90.0, v2.93.0
- `cycles.is_shadow_catcher` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0
- `cycles.motion_steps` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0, v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.shadow_terminator_geometry_offset` — tags: v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.shadow_terminator_offset` — tags: v2.90.0, v2.93.0, v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.use_adaptive_subdivision` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0, v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0
- `cycles.use_camera_cull` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0, v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.use_deform_motion` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0, v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.use_distance_cull` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0, v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.use_motion_blur` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0, v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0

### CyclesRenderSettings (`cycles.*`)
- `cycles.aa_samples` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0
- `cycles.adaptive_min_samples` — tags: v2.83, v2.90.0, v2.93.0, v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.adaptive_threshold` — tags: v2.83, v2.90.0, v2.93.0, v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.ao_bounces` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0, v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.ao_bounces_render` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0, v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.ao_samples` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0
- `cycles.auto_scrambling_distance` — tags: v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.bake_type` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0, v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.blur_glossy` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0, v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.camera_cull_margin` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0, v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.caustics_reflective` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0, v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.caustics_refractive` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0, v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.debug_bvh_layout` — tags: v2.80, v2.83, v2.90.0, v2.93.0, v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.debug_bvh_time_steps` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0, v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.debug_bvh_type` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0, v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.debug_cancel_timeout` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0
- `cycles.debug_opencl_device_type` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0
- `cycles.debug_opencl_kernel_single_program` — tags: v2.79
- `cycles.debug_opencl_kernel_type` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0
- `cycles.debug_opencl_mem_limit` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0
- `cycles.debug_optix_cuda_streams` — tags: v2.83, v2.90.0, v2.93.0
- `cycles.debug_optix_curves_api` — tags: v2.90.0, v2.93.0
- `cycles.debug_reset_timeout` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0
- `cycles.debug_text_timeout` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0
- `cycles.debug_tile_size` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0
- `cycles.debug_use_compact_bvh` — tags: v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.debug_use_cpu_avx` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0, v3.0.0, v3.3.0
- `cycles.debug_use_cpu_avx2` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0, v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.debug_use_cpu_split_kernel` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0
- `cycles.debug_use_cpu_sse2` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0, v3.0.0, v3.3.0, v3.6.0, v4.0.0
- `cycles.debug_use_cpu_sse3` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0, v3.0.0, v3.3.0
- `cycles.debug_use_cpu_sse41` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0, v3.0.0, v3.3.0, v3.6.0, v4.0.0
- `cycles.debug_use_cpu_sse42` — tags: v4.2.0, v4.5.0, v5.0.0
- `cycles.debug_use_cuda_adaptive_compile` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0, v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.debug_use_cuda_split_kernel` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0
- `cycles.debug_use_hair_bvh` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0, v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.debug_use_hip_adaptive_compile` — tags: v4.5.0, v5.0.0
- `cycles.debug_use_metal_adaptive_compile` — tags: v4.5.0, v5.0.0
- `cycles.debug_use_opencl_debug` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0
- `cycles.debug_use_optix_debug` — tags: v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.debug_use_qbvh` — tags: v2.79
- `cycles.debug_use_spatial_splits` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0, v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.denoiser` — tags: v2.90.0, v2.93.0, v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.denoising_input_passes` — tags: v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.denoising_prefilter` — tags: v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.denoising_quality` — tags: v4.2.0, v4.5.0, v5.0.0
- `cycles.denoising_use_gpu` — tags: v4.2.0, v4.5.0, v5.0.0
- `cycles.device` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0, v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.dicing_camera` — tags: v2.80, v2.83, v2.90.0, v2.93.0, v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.dicing_rate` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0, v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.diffuse_bounces` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0, v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.diffuse_samples` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0
- `cycles.direct_light_sampling_type` — tags: v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.distance_cull_margin` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0, v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.fast_gi_method` — tags: v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.feature_set` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0, v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0
- `cycles.film_exposure` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0, v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.film_transparent` — tags: v2.79
- `cycles.film_transparent_glass` — tags: v2.80, v2.83, v2.90.0, v2.93.0, v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.film_transparent_roughness` — tags: v2.80, v2.83, v2.90.0, v2.93.0, v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.filter_type` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0, v3.0.0
- `cycles.filter_width` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0, v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.glossy_bounces` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0, v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.glossy_samples` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0
- `cycles.guiding_directional_sampling_type` — tags: v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.guiding_distribution_type` — tags: v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.guiding_roughness_threshold` — tags: v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.guiding_training_samples` — tags: v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.light_sampling_threshold` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0, v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.max_bounces` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0, v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.max_subdivisions` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0, v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.mesh_light_samples` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0
- `cycles.min_bounces` — tags: v2.79
- `cycles.min_light_bounces` — tags: v2.80, v2.83, v2.90.0, v2.93.0, v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.min_transparent_bounces` — tags: v2.80, v2.83, v2.90.0, v2.93.0, v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.motion_blur_position` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0, v3.0.0, v3.3.0, v3.6.0, v4.0.0
- `cycles.offscreen_dicing_scale` — tags: v2.80, v2.83, v2.90.0, v2.93.0, v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.pixel_filter_type` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0, v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.preview_aa_samples` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0
- `cycles.preview_active_layer` — tags: v2.79
- `cycles.preview_adaptive_min_samples` — tags: v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.preview_adaptive_threshold` — tags: v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.preview_denoiser` — tags: v2.90.0, v2.93.0, v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.preview_denoising` — tags: v2.83
- `cycles.preview_denoising_input_passes` — tags: v2.93.0, v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.preview_denoising_prefilter` — tags: v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.preview_denoising_quality` — tags: v4.2.0, v4.5.0, v5.0.0
- `cycles.preview_denoising_start_sample` — tags: v2.83, v2.90.0, v2.93.0, v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.preview_denoising_use_gpu` — tags: v4.2.0, v4.5.0, v5.0.0
- `cycles.preview_dicing_rate` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0, v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.preview_pause` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0, v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.preview_samples` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0, v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.preview_scrambling_distance` — tags: v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.preview_start_resolution` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0
- `cycles.progressive` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0
- `cycles.rolling_shutter_duration` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0, v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.rolling_shutter_type` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0, v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.sample_all_lights_direct` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0
- `cycles.sample_all_lights_indirect` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0
- `cycles.sample_clamp_direct` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0, v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.sample_clamp_indirect` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0, v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.sample_offset` — tags: v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.sample_subset_length` — tags: v4.5.0, v5.0.0
- `cycles.samples` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0, v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.sampling_pattern` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0, v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.scrambling_distance` — tags: v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.seed` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0, v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.shading_system` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0, v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.subsurface_samples` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0
- `cycles.surface_guiding_probability` — tags: v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.texture_limit` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0, v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.texture_limit_render` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0, v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.tile_order` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0
- `cycles.tile_size` — tags: v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.time_limit` — tags: v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.transmission_bounces` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0, v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.transmission_samples` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0
- `cycles.transparent_max_bounces` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0, v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.transparent_min_bounces` — tags: v2.79
- `cycles.use_adaptive_sampling` — tags: v2.83, v2.90.0, v2.93.0, v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.use_animated_seed` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0, v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.use_auto_tile` — tags: v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.use_bvh_embree` — tags: v2.80, v2.83
- `cycles.use_camera_cull` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0, v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.use_denoising` — tags: v2.90.0, v2.93.0, v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.use_deterministic_guiding` — tags: v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.use_distance_cull` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0, v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.use_fast_gi` — tags: v2.93.0, v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.use_guiding` — tags: v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.use_guiding_direct_light` — tags: v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.use_guiding_mis_weights` — tags: v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.use_layer_samples` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0, v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.use_light_tree` — tags: v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.use_preview_adaptive_sampling` — tags: v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.use_preview_denoising` — tags: v2.90.0, v2.93.0, v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.use_progressive_refine` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0
- `cycles.use_sample_subset` — tags: v4.5.0, v5.0.0
- `cycles.use_square_samples` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0
- `cycles.use_surface_guiding` — tags: v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.use_transparent_shadows` — tags: v2.79
- `cycles.use_volume_guiding` — tags: v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.volume_biased` — tags: v5.0.0
- `cycles.volume_bounces` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0, v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.volume_guiding_probability` — tags: v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.volume_max_steps` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0, v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.volume_preview_step_rate` — tags: v2.83, v2.90.0, v2.93.0, v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.volume_samples` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0
- `cycles.volume_step_rate` — tags: v2.83, v2.90.0, v2.93.0, v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.volume_step_size` — tags: v2.79, v2.80

### CyclesVisibilitySettings (`cycles_visibility.*`)
- `cycles_visibility.camera` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0, v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles_visibility.cycles_visibility` — tags: v2.79, v2.79
- `cycles_visibility.diffuse` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0, v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles_visibility.glossy` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0, v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles_visibility.scatter` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0, v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles_visibility.shadow` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0, v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles_visibility.transmission` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0, v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0

### CyclesWorldSettings (`cycles.*`)
- `cycles.homogeneous_volume` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0, v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0
- `cycles.is_caustics_light` — tags: v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.max_bounces` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0, v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.sample_as_light` — tags: v2.79
- `cycles.sample_map_resolution` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0, v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.samples` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0
- `cycles.sampling_method` — tags: v2.80, v2.83, v2.90.0, v2.93.0, v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.volume_interpolation` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0, v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.volume_sampling` — tags: v2.79, v2.80, v2.83, v2.90.0, v2.93.0, v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
- `cycles.volume_step_size` — tags: v2.83, v2.90.0, v2.93.0, v3.0.0, v3.3.0, v3.6.0, v4.0.0, v4.2.0, v4.5.0, v5.0.0
