/* SPDX-FileCopyrightText: Blender Authors
 *
 * SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <mutex>

#include "BLI_array.hh"
#include "BLI_math_vector_types.hh"
#include "BLI_span.hh"
#include "BLI_vector.hh"

#include "DNA_modifier_types.h"

#include "BKE_camera.h"
#include "BKE_modifier.hh"
#include "BKE_ocean.h"

struct ARegionType;
struct Mesh;
struct Scene;

namespace blender {

void ocean_modifier_panel_register(ARegionType *region_type);

#ifdef WITH_OCEANSIM

inline constexpr const char *OCEAN_ATTR_REF_COORD = "ocean_ref_coord";
inline constexpr const char *OCEAN_ATTR_REF_UV = "ocean_ref_uv";
inline constexpr const char *OCEAN_ATTR_GEOMETRY_NORMAL = "ocean_geometry_normal";
inline constexpr const char *OCEAN_ATTR_GEOMETRY_SUPPORT_COV = "ocean_geometry_support_covariance";
inline constexpr const char *OCEAN_ATTR_CAMERA_LOD_LEVEL = "ocean_camera_lod_level";
inline constexpr const char *OCEAN_ATTR_CAMERA_LOD_SPLIT_LEVEL = "ocean_camera_lod_split_level";
inline constexpr const char *OCEAN_ATTR_CAMERA_LOD_MORPH = "ocean_camera_lod_morph";
inline constexpr const char *OCEAN_ATTR_CAMERA_LOD_RADIUS = "ocean_camera_lod_radius";
inline constexpr const char *OCEAN_ATTR_CAMERA_LOD_LEAF_ID = "ocean_camera_lod_leaf_id";
inline constexpr const char *OCEAN_ATTR_CAMERA_LOD_LEAF_LEVEL = "ocean_camera_lod_leaf_level";
inline constexpr const char *OCEAN_ATTR_CAMERA_LOD_LEAF_SPLIT_LEVEL =
    "ocean_camera_lod_leaf_split_level";
inline constexpr const char *OCEAN_ATTR_CAMERA_LOD_CELL_SIZE = "ocean_camera_lod_cell_size";
inline constexpr const char *OCEAN_ATTR_COMPRESSION = "ocean_compression";
inline constexpr const char *OCEAN_PROP_CAMERA_LOD_CONTRACT = "ocean_camera_lod_contract";
inline constexpr const char *OCEAN_PROP_CAMERA_LOD_LAYOUT = "ocean_camera_lod_layout";
inline constexpr const char *OCEAN_PROP_CAMERA_LOD_POLICY = "ocean_camera_lod_policy";
inline constexpr const char *OCEAN_PROP_CAMERA_LOD_MIN_WAVE_PIXELS =
    "ocean_camera_lod_min_wave_pixels";
inline constexpr const char *OCEAN_CAMERA_LOD_CONTRACT_ADAPTIVE_LEAF = "adaptive_leaf_v1";
inline constexpr const char *OCEAN_CAMERA_LOD_LAYOUT_ADAPTIVE_LEAF = "adaptive_leaf";
inline constexpr const char *OCEAN_SPLIT_DEBUG_ENV = "BLENDER_OCEAN_SPLIT_DEBUG";
inline constexpr const char *OCEAN_CAMERA_LOD_PROFILE_ENV = "BLENDER_OCEAN_CAMERA_LOD_PROFILE";
inline constexpr const char *OCEAN_LOD_POSITION_TOL_ENV = "BLENDER_OCEAN_LOD_POSITION_TOL_M";
inline constexpr const char *OCEAN_LOD_REPROJ_TOL_ENV = "BLENDER_OCEAN_LOD_REPROJ_TOL_PX";
inline constexpr const char *OCEAN_LOD_DEPTH_TOL_ENV = "BLENDER_OCEAN_LOD_DEPTH_TOL_M";
inline constexpr const char *OCEAN_LOD_NORMAL_TOL_ENV = "BLENDER_OCEAN_LOD_NORMAL_TOL_DEG";
inline constexpr const char *OCEAN_LOD_TEMPORAL_TOL_ENV = "BLENDER_OCEAN_LOD_TEMPORAL_TOL_PX";
inline constexpr const char *OCEAN_LOD_GRAZING_TOL_ENV = "BLENDER_OCEAN_LOD_GRAZING_TOL_PX";
inline constexpr const char *OCEAN_LOD_HARD_CAP_ENV = "BLENDER_OCEAN_LOD_HARD_CAP_SCALE";
inline constexpr const char *OCEAN_LOD_FRAME_DT_ENV = "BLENDER_OCEAN_LOD_TEMPORAL_DT";
inline constexpr float OCEAN_GRAVITY = 9.81f;

class OceanEvaluationScope {
 public:
  explicit OceanEvaluationScope(const char *name);
  ~OceanEvaluationScope();

 private:
  const char *name_;
  uint64_t start_ = 0;
  uint64_t id_ = 0;
  static std::mutex event_write_mutex;
  static std::atomic<uint64_t> next_id_;
};

struct OceanCameraProjection {
  CameraParams params;
  float camera_to_object[4][4];
  float object_to_camera[4][4];
  int winx = 0;
  int winy = 0;
  bool is_valid = false;
};

struct OceanSplitMomentLevel {
  int split_level_index = 0;
  float wavelength = 0.0f;
  float cumulative_disp_variance[3] = {0.0f, 0.0f, 0.0f};
  float cumulative_slope_moment[3] = {0.0f, 0.0f, 0.0f};
  float omitted_disp_variance[3] = {0.0f, 0.0f, 0.0f};
  float omitted_slope_covariance[3] = {0.0f, 0.0f, 0.0f};
};

struct OceanLODObservableError {
  float position_m = 0.0f;
  float reprojection_px = 0.0f;
  float depth_m = 0.0f;
  float normal_radians = 0.0f;
  float temporal_px = 0.0f;
  float grazing_px = 0.0f;
};

struct OceanLODObservableTolerances {
  float position_m = 0.0f;
  float reprojection_px = 0.35f;
  float depth_m = 0.0f;
  float normal_radians = DEG2RADF(2.0f);
  float temporal_px = 0.25f;
  float grazing_px = 0.50f;
  float position_soft_scale = 1.5f;
  float hard_cap_scale = 2.0f;
  float temporal_dt = 1.0f / 24.0f;
};

struct OceanLODObservableErrorStats {
  OceanLODObservableError sampled_rms;
  OceanLODObservableError sampled_max;
  OceanLODObservableError margin_rms;
  OceanLODObservableError margin_max;
  OceanLODObservableError rms;
  OceanLODObservableError max;
  int sample_count = 0;
  int position_sample_count = 0;
  bool valid = false;
  bool position_gate_applied = false;
};

struct OceanLODRelevantFootprint {
  float2 min = float2(0.0f, 0.0f);
  float2 max = float2(0.0f, 0.0f);
  bool valid = false;
};

struct OceanCameraProjectionSet {
  Vector<OceanCameraProjection> projections;
  OceanLODRelevantFootprint visible_footprint;
  float2 support_center = float2(0.0f, 0.0f);
  float2 camera_anchor = float2(0.0f, 0.0f);
  bool have_support_center = false;
  bool have_camera_anchor = false;
  bool valid = false;
};

struct OceanLODObservableSample {
  OceanLODObservableError sampled;
  OceanLODObservableError margin;
};

struct OceanCameraLODRegionProfile {
  int call_count = 0;
  int sample_count = 0;
  int sample_eval_count = 0;
  double total_s = 0.0;
  double sample_eval_s = 0.0;
};

struct OceanSplitSupportDebugStats {
  int count = 0;
  int radius_count = 0;
  double radius_min = 0.0;
  double radius_max = 0.0;
  double radius_sum = 0.0;
  double major_min = 0.0;
  double major_max = 0.0;
  double major_sum = 0.0;
  double minor_min = 0.0;
  double minor_max = 0.0;
  double minor_sum = 0.0;
  double wavelength_x_min = 0.0;
  double wavelength_x_max = 0.0;
  double wavelength_x_sum = 0.0;
  double wavelength_z_min = 0.0;
  double wavelength_z_max = 0.0;
  double wavelength_z_sum = 0.0;
  double covariance_trace_min = 0.0;
  double covariance_trace_max = 0.0;
  double covariance_trace_sum = 0.0;
  double normal_y_min = 0.0;
  double normal_y_max = 0.0;
  double normal_y_sum = 0.0;
};

struct OceanCameraLODProjectionCacheKey {
  int winx = 0;
  int winy = 0;
  bool is_ortho = false;
  float clip_start = 0.0f;
  float viewplane[4] = {};
  float object_to_camera[4][4] = {};
  float camera_to_object[4][4] = {};
};

struct OceanCameraLODMeshCacheKey {
  int frame = 0;
  int resolution = 0;
  int scene_resolution_x = 0;
  int scene_resolution_y = 0;
  int scene_scemode = 0;
  int scene_views_format = 0;
  int scene_view_count = 0;
  int repeat_x = 0;
  int repeat_y = 0;
  int spatial_size = 0;
  int spectrum = 0;
  int seed = 0;
  int flag = 0;
  int geometry_mode = 0;
  int lod_levels = 0;
  int lod_usage_mode = 0;
  int lod_validation_mode = 0;
  int lod_policy = 0;
  int camera_type = 0;
  int camera_stereo_convergence_mode = 0;
  float wind_velocity = 0.0f;
  float damp = 0.0f;
  float smallest_wave = 0.0f;
  float depth = 0.0f;
  float wave_alignment = 0.0f;
  float wave_direction = 0.0f;
  float wave_scale = 0.0f;
  float chop_amount = 0.0f;
  float foam_coverage = 0.0f;
  float time = 0.0f;
  float fetch_jonswap = 0.0f;
  float sharpen_peak_jonswap = 0.0f;
  float realsea_fmin = 0.0f;
  float realsea_fmax = 0.0f;
  float realsea_dvar = 0.0f;
  float size = 0.0f;
  float foam_fade = 0.0f;
  float lod_pixel_error = 0.0f;
  float lod_camera_full_spectrum_radius = 0.0f;
  float lod_min_wave_pixels = 0.0f;
  float camera_lens = 0.0f;
  float camera_sensor_x = 0.0f;
  float camera_sensor_y = 0.0f;
  float camera_shiftx = 0.0f;
  float camera_shifty = 0.0f;
  float camera_clip_start = 0.0f;
  float camera_clip_end = 0.0f;
  float camera_ortho_scale = 0.0f;
  float camera_interocular_distance = 0.0f;
  float camera_convergence_distance = 0.0f;
  float object_matrix[4][4] = {};
  float camera_matrix[4][4] = {};
  Vector<OceanCameraLODProjectionCacheKey> projections;
};

struct OceanCameraLODEvaluationStatus {
  bool evaluated = false;
  bool dense = true;
  int levels = 1;
  const char *fallback_reason = nullptr;
};

/* All value settings follow spatial_size in the DNA structure. The pointer and
 * ModifierData prefix is deliberately excluded. Include the effective resolution
 * separately so viewport/render graphs can share results when their grids agree. */
struct OceanDenseResultKey {
  int resolution = 0;
  float frame = 0.0f;
  bool cuda_requested = false;
  std::array<unsigned char, sizeof(OceanModifierData) - offsetof(OceanModifierData, spatial_size)>
      settings{};

  bool operator==(const OceanDenseResultKey &other) const
  {
    return resolution == other.resolution && frame == other.frame &&
           cuda_requested == other.cuda_requested && settings == other.settings;
  }
};

struct OceanModifierRuntimeData {
  std::mutex camera_lod_result_mutex;
  std::mutex dense_result_mutex;
  Mesh *dense_cached_result = nullptr;
  OceanSamplingSnapshot *dense_sampling_snapshot = nullptr;
  OceanDenseResultKey dense_result_key;
  bool dense_result_key_valid = false;
  Mesh *camera_lod_dense_template = nullptr;
  Mesh *camera_lod_cached_result = nullptr;
  OceanCameraLODMeshCacheKey camera_lod_cached_key;
  bool camera_lod_cached_key_valid = false;
  OceanCameraLODEvaluationStatus camera_lod_cached_status;
  OceanCameraLODEvaluationStatus camera_lod_viewport_status;
  Mesh *camera_lod_topology_template = nullptr;
  OceanCameraLODMeshCacheKey camera_lod_topology_key;
  bool camera_lod_topology_key_valid = false;
  Array<int> camera_lod_topology_levels;
  Array<float> camera_lod_topology_morph_factors;
  Array<float> camera_lod_topology_radii;
  int dense_cells_x = 0;
  int dense_cells_y = 0;
  float2 domain_min = float2(0.0f, 0.0f);
  float2 domain_max = float2(0.0f, 0.0f);
};

struct OceanCameraLODLevel {
  int split_level_index = 0;
  int stride = 1;
  float cell_size = 0.0f;
};

struct OceanCameraLODLeaf {
  int local_level_index = 0;
  int split_level_index = 0;
  int stride = 1;
  float cell_size = 0.0f;
  int min_x = 0;
  int max_x = 0;
  int min_y = 0;
  int max_y = 0;
  OceanLODObservableErrorStats error_stats;
};

struct OceanCameraLODSettings {
  int quadtree_levels = 0;
  int dense_cells_x = 0;
  int dense_cells_y = 0;
  int dense_vert_budget = 0;
  int usage_mode = MOD_OCEAN_LOD_USAGE_GENERAL_RENDER;
  int validation_mode = MOD_OCEAN_LOD_VALIDATE_CAMERA_OBSERVABLE;
  int policy = MOD_OCEAN_LOD_POLICY_PIXEL_ERROR;
  float finest_cell_size = 0.0f;
  float min_wave_pixels = 4.0f;
  float2 domain_min = float2(0.0f, 0.0f);
  float2 domain_max = float2(0.0f, 0.0f);
  float full_spectrum_radius = 0.0f;
  float foam_carrier_cell_size = 0.0f;
  float visible_footprint_guard = 0.0f;
  float2 center = float2(0.0f, 0.0f);
  OceanLODObservableTolerances tolerances;
  bool full_domain_dense = false;
  bool protect_foam_carrier = false;
  const char *error_message = nullptr;
  OceanLODRelevantFootprint visible_footprint;
  OceanCameraProjectionSet projection_set;
  Vector<OceanCameraLODLevel> levels;
  Vector<OceanCameraLODLeaf> leaves;
};

inline float ocean_wave_scale_effective(const OceanModifierData *omd)
{
  return (omd->flag & MOD_OCEAN_USE_WAVE_SCALE) ? omd->wave_scale : 1.0f;
}

bool ocean_use_camera_lod(const OceanModifierData *omd);
int ocean_camera_lod_policy(const OceanModifierData *omd);
int ocean_camera_lod_validation_mode(const OceanModifierData *omd);
int ocean_camera_lod_usage_mode(const OceanModifierData *omd);
bool ocean_camera_lod_profile_enabled();
void ocean_camera_lod_profile_logf(const char *object_name,
                                   const char *stage,
                                   const char *fmt,
                                   ...);
bool ocean_split_debug_enabled();
OceanSplitSupport ocean_support_isotropic(float wavelength);
void ocean_support_finalize(OceanSplitSupport &support, float fallback_wavelength);
void ocean_split_support_debug_accumulate(OceanSplitSupportDebugStats &stats,
                                          const OceanSplitSupport &support,
                                          float radius,
                                          bool has_radius,
                                          float geometry_normal_y);
void ocean_split_support_debug_log_stats(const char *object_name,
                                          const char *label,
                                          const OceanSplitSupportDebugStats &stats);
Array<OceanSplitSupport> ocean_geometry_supports(const OceanModifierData *omd,
                                                 const Mesh &mesh,
                                                 Span<float3> reference_positions,
                                                 int resolution);
float2 ocean_reference_plane_coord(const float3 &reference_co, const OceanModifierData *omd);
float2 ocean_reference_uv(const float3 &reference_co, float size_co_inv);
float3 ocean_reference_coord(const float3 &reference_co, const OceanModifierData *omd);
bool ocean_modifier_context_is_render(const ModifierEvalContext *ctx);
bool ocean_camera_lod_uses_cycles_shading(const ModifierEvalContext *ctx);
bool ocean_camera_lod_requires_dense_fallback(const ModifierEvalContext *ctx,
                                              const OceanModifierData *omd,
                                              const char **r_reason);

void ocean_modifier_free_runtime_data(void *runtime_data_v);
OceanModifierRuntimeData *ocean_ensure_runtime_data(OceanModifierData *omd);
OceanModifierData *ocean_modifier_cache_owner(ModifierData *md, const ModifierEvalContext *ctx);
void ocean_modifier_runtime_free_camera_lod_cache(OceanModifierRuntimeData &runtime_data);
void ocean_modifier_runtime_free_camera_lod_topology_cache(OceanModifierRuntimeData &runtime_data);
bool ocean_camera_lod_cache_key_init(const ModifierEvalContext *ctx,
                                     const OceanModifierData *omd,
                                     int resolution,
                                     int frame,
                                     OceanCameraLODMeshCacheKey &r_key);
bool ocean_camera_lod_topology_cache_key_init(const ModifierEvalContext *ctx,
                                              const OceanModifierData *omd,
                                              int resolution,
                                              int frame,
                                              OceanCameraLODMeshCacheKey &r_key);
bool ocean_camera_lod_cache_keys_equal(const OceanCameraLODMeshCacheKey &a,
                                       const OceanCameraLODMeshCacheKey &b);
Mesh *ocean_modifier_runtime_camera_lod_cache_lookup(const OceanModifierRuntimeData &runtime_data,
                                                   const OceanCameraLODMeshCacheKey &key,
                                                   Mesh *mesh_orig);
bool ocean_modifier_runtime_camera_lod_topology_cache_matches(
    const OceanModifierRuntimeData &runtime_data, const OceanCameraLODMeshCacheKey &key);
void ocean_modifier_runtime_store_camera_lod_topology_cache(
    const ModifierEvalContext *ctx,
    OceanModifierRuntimeData &runtime_data,
    const OceanCameraLODMeshCacheKey &key,
    const Mesh &topology_mesh,
    Span<int> point_levels,
    Span<float> point_morph_factors,
    Span<float> point_radius);
bool ocean_camera_lod_has_stereo_dataset_views(const Scene *scene);
OceanCameraLODSettings ocean_camera_lod_settings(const ModifierEvalContext *ctx,
                                                 const OceanModifierData *omd,
                                                 int resolution,
                                                 const char *profile_stage,
                                                 bool build_leaves);
bool ocean_camera_lod_uses_dense_generate_fast_path(const OceanCameraLODSettings &settings);
Mesh *generate_ocean_geometry_camera_lod_dense(OceanModifierData *omd,
                                               Mesh *mesh_orig,
                                               const OceanCameraLODSettings &lod_settings,
                                               Array<int> &r_point_levels,
                                               Array<float> &r_point_morph_factors,
                                               Array<float> &r_point_radius);
Mesh *generate_ocean_geometry_camera_lod_cached_topology(const ModifierEvalContext *ctx,
                                                         Mesh *mesh_orig,
                                                         const OceanModifierRuntimeData &runtime_data,
                                                         int resolution,
                                                         Array<int> &r_point_levels,
                                                         Array<float> &r_point_morph_factors,
                                                         Array<float> &r_point_radius);
Mesh *generate_ocean_geometry_camera_lod(const ModifierEvalContext *ctx,
                                         OceanModifierData *omd,
                                         Mesh *mesh_orig,
                                         int resolution,
                                         const OceanCameraLODSettings &lod_settings,
                                         Array<int> &r_point_levels,
                                         Array<float> &r_point_morph_factors,
                                         Array<float> &r_point_radius);

#endif /* WITH_OCEANSIM */

}  // namespace blender
