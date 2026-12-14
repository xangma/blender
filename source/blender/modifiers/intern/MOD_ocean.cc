/* SPDX-FileCopyrightText: Blender Authors
 *
 * SPDX-License-Identifier: GPL-2.0-or-later */

/** \file
 * \ingroup modifiers
 */

#include <algorithm>
#include <array>
#include <atomic>
#include <cfloat>
#include <climits>
#include <cmath>
#include <cstdarg>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <functional>
#include <mutex>
#include <thread>
#ifdef _WIN32
#  include <process.h>
#  include <windows.h>
#  define GETPID _getpid
#elif defined(__APPLE__)
#  include <mach/mach_time.h>
#  include <unistd.h>
#  define GETPID getpid
#else
#  include <unistd.h>
#  define GETPID getpid
#endif

#include "BLI_color_types.hh"
#include "BLI_math_base.h"
#include "BLI_math_matrix.h"
#include "BLI_math_vector.h"
#include "BLI_listbase.h"
#include "BLI_listbase_wrapper.hh"
#include "BLI_path_utils.hh"
#include "BLI_task.h"
#include "BLI_task.hh"
#include "BLI_time.h"
#include "BLI_utildefines.h"
#include "BLI_array.hh"
#include "BLI_vector.hh"

#include "BLT_translation.hh"

#include "DNA_customdata_types.h"
#include "DNA_mesh_types.h"
#include "DNA_meshdata_types.h"
#include "DNA_modifier_types.h"
#include "DNA_object_types.h"
#include "DNA_camera_types.h"
#include "DNA_scene_types.h"
#include "DNA_screen_types.h"

#include "BKE_attribute.h"
#include "BKE_attribute.hh"
#include "BKE_customdata.hh"
#include "BKE_idprop.hh"
#include "BKE_lib_id.hh"
#include "BKE_camera.h"
#include "BKE_context.hh"
#include "BKE_mesh.hh"
#include "BKE_mesh_mapping.hh"
#include "BKE_modifier.hh"
#include "BKE_ocean.h"
#include "BKE_scene.hh"

#include "UI_interface_layout.hh"
#include "UI_resources.hh"

#include "RNA_access.hh"
#include "RNA_prototypes.hh"

#include "WM_types.hh" /* For UI free bake operator. */

#include "DEG_depsgraph_build.hh"
#include "DEG_depsgraph_query.hh"

#include "MOD_ui_common.hh"
#include "MOD_ocean_internal.hh"

namespace blender {

#ifdef WITH_OCEANSIM
using blender::Array;
using blender::float2;
using blender::float3;
using blender::Span;
using blender::Vector;
#endif

#ifdef WITH_OCEANSIM

static void init_cache_data(Object *ob, OceanModifierData *omd, const int resolution)
{
  const char *relbase = BKE_modifier_path_relbase_from_global(ob);
  const float wave_scale = ocean_wave_scale_effective(omd);

  omd->oceancache = BKE_ocean_init_cache(omd->cachepath,
                                         relbase,
                                         omd->bakestart,
                                         omd->bakeend,
                                         wave_scale,
                                         omd->chop_amount,
                                         omd->foam_coverage,
                                         omd->foam_fade,
                                         resolution);
}

static void simulate_ocean_modifier(OceanModifierData *omd)
{
  const float wave_scale = ocean_wave_scale_effective(omd);
  BKE_ocean_simulate(omd->ocean, omd->time, wave_scale, omd->chop_amount);
}

#endif /* WITH_OCEANSIM */

/* Modifier Code */

static void free_runtime_data(void *runtime_data_v)
{
#ifdef WITH_OCEANSIM
  ocean_modifier_free_runtime_data(runtime_data_v);
#else
  UNUSED_VARS(runtime_data_v);
#endif
}

static void init_data(ModifierData *md)
{
#ifdef WITH_OCEANSIM
  OceanModifierData *omd = (OceanModifierData *)md;
  INIT_DEFAULT_STRUCT_AFTER(omd, modifier);

  BKE_modifier_path_init(omd->cachepath, sizeof(omd->cachepath), "cache_ocean");

  omd->ocean = BKE_ocean_add();
  if (BKE_ocean_init_from_modifier(omd->ocean, omd, omd->viewport_resolution)) {
    simulate_ocean_modifier(omd);
  }
#else  /* WITH_OCEANSIM */
  UNUSED_VARS(md);
#endif /* WITH_OCEANSIM */
}

static void free_data(ModifierData *md)
{
#ifdef WITH_OCEANSIM
  OceanModifierData *omd = (OceanModifierData *)md;

  BKE_ocean_free(omd->ocean);
  if (omd->oceancache) {
    BKE_ocean_free_cache(omd->oceancache);
  }
  free_runtime_data(omd->modifier.runtime);
  omd->modifier.runtime = nullptr;
#else  /* WITH_OCEANSIM */
  /* unused */
  (void)md;
#endif /* WITH_OCEANSIM */
}

static void copy_data(const ModifierData *md, ModifierData *target, const int flag)
{
#ifdef WITH_OCEANSIM
#  if 0
  const OceanModifierData *omd = (const OceanModifierData *)md;
#  endif
  OceanModifierData *tomd = (OceanModifierData *)target;

  BKE_modifier_copydata_generic(md, target, flag);

  /* The oceancache object will be recreated for this copy
   * automatically when cached=true */
  tomd->oceancache = nullptr;

  tomd->ocean = BKE_ocean_add();
  if (BKE_ocean_init_from_modifier(tomd->ocean, tomd, tomd->viewport_resolution)) {
    simulate_ocean_modifier(tomd);
  }
#else  /* WITH_OCEANSIM */
  /* unused */
  (void)md;
  (void)target;
  (void)flag;
#endif /* WITH_OCEANSIM */
}

#ifdef WITH_OCEANSIM
static void required_data_mask(ModifierData *md, CustomData_MeshMasks *r_cddata_masks)
{
  OceanModifierData *omd = (OceanModifierData *)md;

  if (omd->flag & MOD_OCEAN_GENERATE_FOAM) {
    r_cddata_masks->fmask |= CD_MASK_MCOL; /* XXX Should be loop cddata I guess? */
  }
}
#else  /* WITH_OCEANSIM */
static void required_data_mask(ModifierData * /*md*/, CustomData_MeshMasks * /*r_cddata_masks*/) {}
#endif /* WITH_OCEANSIM */

#ifdef WITH_OCEANSIM

struct GenerateOceanGeometryData {
  MutableSpan<float3> vert_positions;
  MutableSpan<int> face_offsets;
  MutableSpan<int> corner_verts;
  MutableSpan<float2> uv_map;

  int res_x, res_y;
  int rx, ry;
  float ox, oy;
  float sx, sy;
  float ix, iy;
};

static void generate_ocean_geometry_verts(void *__restrict userdata,
                                          const int y,
                                          const TaskParallelTLS *__restrict /*tls*/)
{
  GenerateOceanGeometryData *gogd = static_cast<GenerateOceanGeometryData *>(userdata);
  int x;

  for (x = 0; x <= gogd->res_x; x++) {
    const int i = y * (gogd->res_x + 1) + x;
    float *co = gogd->vert_positions[i];
    co[0] = gogd->ox + (x * gogd->sx);
    co[1] = gogd->oy + (y * gogd->sy);
    co[2] = 0.0f;
  }
}

static void generate_ocean_geometry_faces(void *__restrict userdata,
                                          const int y,
                                          const TaskParallelTLS *__restrict /*tls*/)
{
  GenerateOceanGeometryData *gogd = static_cast<GenerateOceanGeometryData *>(userdata);
  int x;

  for (x = 0; x < gogd->res_x; x++) {
    const int fi = y * gogd->res_x + x;
    const int vi = y * (gogd->res_x + 1) + x;

    gogd->corner_verts[fi * 4 + 0] = vi;
    gogd->corner_verts[fi * 4 + 1] = vi + 1;
    gogd->corner_verts[fi * 4 + 2] = vi + 1 + gogd->res_x + 1;
    gogd->corner_verts[fi * 4 + 3] = vi + gogd->res_x + 1;

    gogd->face_offsets[fi] = fi * 4;
  }
}

static void generate_ocean_geometry_uvs(void *__restrict userdata,
                                        const int y,
                                        const TaskParallelTLS *__restrict /*tls*/)
{
  GenerateOceanGeometryData *gogd = static_cast<GenerateOceanGeometryData *>(userdata);
  int x;

  for (x = 0; x < gogd->res_x; x++) {
    const int i = y * gogd->res_x + x;
    float2 *luv = &gogd->uv_map[i * 4];

    (*luv)[0] = x * gogd->ix;
    (*luv)[1] = y * gogd->iy;
    luv++;

    (*luv)[0] = (x + 1) * gogd->ix;
    (*luv)[1] = y * gogd->iy;
    luv++;

    (*luv)[0] = (x + 1) * gogd->ix;
    (*luv)[1] = (y + 1) * gogd->iy;
    luv++;

    (*luv)[0] = x * gogd->ix;
    (*luv)[1] = (y + 1) * gogd->iy;
    luv++;
  }
}

static Mesh *generate_ocean_geometry(OceanModifierData *omd,
                                     Mesh *mesh_orig,
                                     const int resolution,
                                     const bool minimal_carrier)
{
  Mesh *result;

  GenerateOceanGeometryData gogd;

  int verts_num;
  int faces_num;

  const bool use_threading = !minimal_carrier && resolution > 4;

  gogd.rx = minimal_carrier ? 1 : resolution * resolution;
  gogd.ry = minimal_carrier ? 1 : resolution * resolution;
  gogd.res_x = gogd.rx * omd->repeat_x;
  gogd.res_y = gogd.ry * omd->repeat_y;

  verts_num = (gogd.res_x + 1) * (gogd.res_y + 1);
  faces_num = gogd.res_x * gogd.res_y;

  gogd.sx = omd->size * omd->spatial_size;
  gogd.sy = omd->size * omd->spatial_size;
  gogd.ox = -gogd.sx / 2.0f;
  gogd.oy = -gogd.sy / 2.0f;

  gogd.sx /= gogd.rx;
  gogd.sy /= gogd.ry;

  result = BKE_mesh_new_nomain(verts_num, 0, faces_num, faces_num * 4);
  BKE_mesh_copy_parameters_for_eval(result, mesh_orig);

  gogd.vert_positions = result->vert_positions_for_write();
  gogd.face_offsets = result->face_offsets_for_write();
  gogd.corner_verts = result->corner_verts_for_write();

  TaskParallelSettings settings;
  BLI_parallel_range_settings_defaults(&settings);
  settings.use_threading = use_threading;

  /* create vertices */
  BLI_task_parallel_range(0, gogd.res_y + 1, &gogd, generate_ocean_geometry_verts, &settings);

  /* create faces */
  BLI_task_parallel_range(0, gogd.res_y, &gogd, generate_ocean_geometry_faces, &settings);

  bke::mesh_calc_edges(*result, false, false);

  /* add uvs */
  if (result->uv_map_names().size() < MAX_MTFACE) {
    bke::MutableAttributeAccessor attributes = result->attributes_for_write();
    std::string name = BKE_attribute_calc_unique_name(AttributeOwner::from_id(&result->id),
                                                      "UVMap");
    bke::SpanAttributeWriter<float2> uv_map = attributes.lookup_or_add_for_write_span<float2>(
        name, bke::AttrDomain::Corner);

    if (uv_map) { /* unlikely to fail */
      gogd.uv_map = uv_map.span;
      gogd.ix = 1.0 / gogd.rx;
      gogd.iy = 1.0 / gogd.ry;

      BLI_task_parallel_range(0, gogd.res_y, &gogd, generate_ocean_geometry_uvs, &settings);
    }

    uv_map.finish();
  }

  return result;
}

static Mesh *doOcean(ModifierData *md, const ModifierEvalContext *ctx, Mesh *mesh)
{
  OceanEvaluationScope evaluation_scope("ocean.modifier");
  OceanModifierData *omd = (OceanModifierData *)md;
  const bool use_realsea = ELEM(
      omd->spectrum, MOD_OCEAN_SPECTRUM_REALSEA_PM, MOD_OCEAN_SPECTRUM_REALSEA_JONSWAP);
  if (use_realsea &&
      (!std::isfinite(omd->realsea_fmin) || !std::isfinite(omd->realsea_fmax) ||
       !std::isfinite(omd->realsea_dvar) || !std::isfinite(omd->wind_velocity) ||
       !std::isfinite(omd->depth) || !std::isfinite(omd->sharpen_peak_jonswap) ||
       omd->realsea_fmin < 0.0f || omd->realsea_fmax < 0.0f || omd->realsea_dvar <= 0.0f ||
       omd->wind_velocity < 0.0f || omd->depth <= 0.0f ||
       (omd->realsea_fmax > 0.0f && omd->realsea_fmin >= omd->realsea_fmax) ||
       (omd->spectrum == MOD_OCEAN_SPECTRUM_REALSEA_JONSWAP &&
        (!std::isfinite(omd->fetch_jonswap) || omd->fetch_jonswap <= 0.0f))))
  {
    BKE_modifier_set_error(ctx->object,
                           md,
                           "Invalid RealSea settings: require finite nonnegative frequency bounds "
                           "with minimum < nonzero maximum, positive spread/depth/fetch and "
                           "nonnegative wind speed");
    return mesh;
  }
  if (omd->ocean && !BKE_ocean_is_valid(omd->ocean)) {
    BKE_modifier_set_error(ctx->object, md, "Failed to allocate memory");
    return mesh;
  }
  int cfra_scene = int(DEG_get_ctime(ctx->depsgraph));
  Object *ob = ctx->object;
  const bool profile_enabled = ocean_camera_lod_profile_enabled();
  const char *object_name = (ob != nullptr) ? ob->id.name + 2 : "<none>";
  const double profile_start = profile_enabled ? BLI_time_now_seconds() : 0.0;
  double simulation_s = 0.0;
  double geometry_generate_s = 0.0;
  double foam_s = 0.0;
  double settings_requery_s = 0.0;
  double support_prepare_s = 0.0;
  double displacement_s = 0.0;
  double finish_s = 0.0;
  double cleanup_s = 0.0;
  int runtime_sample_calls = 0;
  int runtime_morph_blend_calls = 0;
  int split_support_eval_calls = 0;
  bool camera_lod_dense_fast_path = false;
  bool allocated_ocean = false;
  const bool requested_camera_lod = ocean_use_camera_lod(omd);
  const char *camera_lod_dense_fallback_reason = nullptr;
  const bool use_camera_lod =
      requested_camera_lod &&
      !ocean_camera_lod_requires_dense_fallback(ctx, omd, &camera_lod_dense_fallback_reason);
  const bool camera_lod_cycles_shading = use_camera_lod &&
                                         ocean_camera_lod_uses_cycles_shading(ctx);
  if (requested_camera_lod && !use_camera_lod && camera_lod_dense_fallback_reason != nullptr) {
    BKE_modifier_set_error(ctx->object, md, "%s", camera_lod_dense_fallback_reason);
  }

  Mesh *result = nullptr;
  OceanResult ocr;

  const int resolution = (ctx->flag & MOD_APPLY_RENDER) ? omd->resolution :
                                                          omd->viewport_resolution;

  OceanCameraLODEvaluationStatus evaluation_status;
  evaluation_status.evaluated = requested_camera_lod;
  if (camera_lod_dense_fallback_reason != nullptr) {
    evaluation_status.fallback_reason = omd->cached ? N_("Bake/cache uses dense geometry") :
                                                      N_("This renderer requires dense geometry");
  }
  const auto publish_viewport_status = [&](const OceanCameraLODEvaluationStatus &status) {
    if (!ocean_modifier_context_is_render(ctx) && (ctx->flag & MOD_APPLY_TO_ORIGINAL) == 0) {
      /* Status belongs to the evaluated modifier, while geometry caches belong to the original. */
      ocean_ensure_runtime_data(omd)->camera_lod_viewport_status = status;
    }
  };

  int cfra_for_cache;
  int i;
  Array<int> camera_lod_levels;
  Array<float> camera_lod_morph_factors;
  Array<float> camera_lod_radii;
  OceanCameraLODSettings camera_lod_settings;
  OceanModifierRuntimeData *camera_lod_runtime_data = nullptr;
  std::unique_lock<std::mutex> camera_lod_result_lock;
  OceanCameraLODMeshCacheKey camera_lod_cache_key{};
  bool camera_lod_cache_enabled = false;
  OceanCameraLODMeshCacheKey camera_lod_topology_cache_key{};
  bool camera_lod_topology_cache_enabled = false;
  bool camera_lod_topology_cache_hit = false;

  /* Use cached & inverted value for speed expanded this would read:
   * `(axis / (omd->size * omd->spatial_size)) + 0.5f`. */
#  define OCEAN_CO(_size_co_inv, _v) ((_v * _size_co_inv) + 0.5f)

  const float size_co_inv = 1.0f / (omd->size * omd->spatial_size);

  /* can happen in when size is small, avoid bad array lookups later and quit now */
  if (!isfinite(size_co_inv)) {
    return mesh;
  }

  if (use_camera_lod && omd->geometry_mode == MOD_OCEAN_GEOM_GENERATE) {
    camera_lod_runtime_data = ocean_ensure_runtime_data(ocean_modifier_cache_owner(md, ctx));
    camera_lod_result_lock = std::unique_lock<std::mutex>(
        camera_lod_runtime_data->camera_lod_result_mutex);
    camera_lod_cache_enabled = ocean_camera_lod_cache_key_init(
        ctx, omd, resolution, cfra_scene, camera_lod_cache_key);
    camera_lod_topology_cache_enabled = ocean_camera_lod_topology_cache_key_init(
        ctx, omd, resolution, cfra_scene, camera_lod_topology_cache_key);
    if (camera_lod_cache_enabled) {
      OceanEvaluationScope cache_scope("ocean.topology_cache.lookup");
      Mesh *cached_result = ocean_modifier_runtime_camera_lod_cache_lookup(
          *camera_lod_runtime_data, camera_lod_cache_key, mesh);
      if (cached_result != nullptr) {
        publish_viewport_status(camera_lod_runtime_data->camera_lod_cached_status);
        camera_lod_result_lock.unlock();
        /* Geometry is shared across dependency graphs. Cycles reads the spectral fields
         * from this graph's evaluated modifier, which may still hold another frame. */
        const double simulation_start = profile_enabled ? BLI_time_now_seconds() : 0.0;
        BKE_ocean_ensure(omd, resolution);
        simulate_ocean_modifier(omd);
        if (profile_enabled) {
          simulation_s = BLI_time_now_seconds() - simulation_start;
          ocean_camera_lod_profile_logf(
              object_name,
              "modifier_cache_hit",
              "mode=camera_lod total_s=%.6f simulation_s=%.6f cleanup_s=%.6f "
              "verts=%d faces=%d",
              BLI_time_now_seconds() - profile_start,
              simulation_s,
              cleanup_s,
              cached_result->verts_num,
              cached_result->faces_num);
        }
        return cached_result;
      }
      ocean_modifier_runtime_free_camera_lod_cache(*camera_lod_runtime_data);
    }
  }

  OceanModifierRuntimeData *dense_runtime = nullptr;
  std::unique_lock<std::mutex> dense_result_lock;
  OceanDenseResultKey dense_result_key;
  const char *reuse_env = std::getenv("BLENDER_OCEAN_REUSE");
  const bool reuse_dense = (!reuse_env || reuse_env[0] != '0') && !requested_camera_lod &&
                           !omd->cached && omd->geometry_mode == MOD_OCEAN_GEOM_GENERATE &&
                           (ctx->flag & MOD_APPLY_TO_ORIGINAL) == 0 &&
                           mesh->vertex_group_names.is_empty();
  if (reuse_dense) {
    dense_runtime = ocean_ensure_runtime_data(ocean_modifier_cache_owner(md, ctx));
    dense_result_lock = std::unique_lock<std::mutex>(dense_runtime->dense_result_mutex);
    dense_result_key.resolution = resolution;
    dense_result_key.frame = DEG_get_ctime(ctx->depsgraph);
    const char *cuda_env = std::getenv("BLENDER_OCEAN_CUDA");
    dense_result_key.cuda_requested = cuda_env && cuda_env[0] == '1';
    std::memcpy(dense_result_key.settings.data(),
                reinterpret_cast<const char *>(omd) + offsetof(OceanModifierData, spatial_size),
                dense_result_key.settings.size());
    if (dense_runtime->dense_result_key_valid && dense_runtime->dense_cached_result &&
        dense_runtime->dense_result_key == dense_result_key)
    {
      BKE_ocean_ensure(omd, resolution);
      if (BKE_ocean_sampling_snapshot_restore(omd->ocean, dense_runtime->dense_sampling_snapshot))
      {
        Mesh *cached_result = BKE_mesh_copy_for_eval(*dense_runtime->dense_cached_result);
        BKE_mesh_copy_parameters_for_eval(cached_result, mesh);
        publish_viewport_status(evaluation_status);
        if (profile_enabled) {
          ocean_camera_lod_profile_logf(object_name,
                                        "dense_cache_hit",
                                        "total_s=%.6f resolution=%d verts=%d faces=%d",
                                        BLI_time_now_seconds() - profile_start,
                                        resolution,
                                        cached_result->verts_num,
                                        cached_result->faces_num);
        }
        return cached_result;
      }
    }
  }

  /* do ocean simulation */
  const double simulation_start = profile_enabled ? BLI_time_now_seconds() : 0.0;
  {
    OceanEvaluationScope simulation_scope("ocean.simulation");
    if (omd->cached && !use_camera_lod) {
      if (!omd->oceancache) {
        init_cache_data(ob, omd, resolution);
      }
      BKE_ocean_simulate_cache(omd->oceancache, cfra_scene);
    }
    else {
      /* Apply can allocate a temporary Ocean on the original object. Camera LOD retains
       * its evaluated Ocean so renderers can read the fields at render resolution. */
      allocated_ocean = BKE_ocean_ensure(omd, resolution) && !use_camera_lod;
      simulate_ocean_modifier(omd);
    }
  }
  if (profile_enabled) {
    simulation_s = BLI_time_now_seconds() - simulation_start;
  }

  if (use_camera_lod && omd->geometry_mode == MOD_OCEAN_GEOM_GENERATE) {
    if (camera_lod_topology_cache_enabled) {
      camera_lod_topology_cache_hit = ocean_modifier_runtime_camera_lod_topology_cache_matches(
          *camera_lod_runtime_data, camera_lod_topology_cache_key);
      if (!camera_lod_topology_cache_hit) {
        ocean_modifier_runtime_free_camera_lod_topology_cache(*camera_lod_runtime_data);
      }
    }
  }

  if (use_camera_lod) {
    const double settings_start = profile_enabled ? BLI_time_now_seconds() : 0.0;
    camera_lod_settings = ocean_camera_lod_settings(ctx,
                                                    omd,
                                                    resolution,
                                                    camera_lod_topology_cache_hit ?
                                                        "settings_topology_cache_hit" :
                                                        "settings",
                                                    !camera_lod_topology_cache_hit);
    if (profile_enabled) {
      settings_requery_s = BLI_time_now_seconds() - settings_start;
    }
  }

  if (omd->geometry_mode == MOD_OCEAN_GEOM_GENERATE) {
    OceanEvaluationScope geometry_scope("ocean.geometry_generate");
    const double geometry_generate_start = profile_enabled ? BLI_time_now_seconds() : 0.0;
    if (use_camera_lod) {
      if (!camera_lod_settings.projection_set.valid) {
        const Scene *scene = DEG_get_input_scene(ctx->depsgraph);
        if (scene == nullptr || scene->camera == nullptr) {
          evaluation_status.fallback_reason = N_("Set a scene camera");
        }
        else if (ocean_camera_lod_usage_mode(omd) == MOD_OCEAN_LOD_USAGE_STEREO_DATASET &&
                 !ocean_camera_lod_has_stereo_dataset_views(scene))
        {
          evaluation_status.fallback_reason = N_("Enable Stereo 3D left and right views");
        }
        else {
          evaluation_status.fallback_reason = N_("Camera projection is unavailable");
        }
        BKE_modifier_set_error(
            ctx->object,
            md,
            "%s",
            camera_lod_settings.error_message ?
                camera_lod_settings.error_message :
                "Camera LOD requires valid camera projections; falling back to uniform mesh");
        result = generate_ocean_geometry(omd, mesh, resolution, false);
      }
      else {
        evaluation_status.levels = camera_lod_settings.quadtree_levels;
        camera_lod_dense_fast_path = ocean_camera_lod_uses_dense_generate_fast_path(
            camera_lod_settings);
        evaluation_status.dense = camera_lod_dense_fast_path;
        if (camera_lod_dense_fast_path) {
          result = generate_ocean_geometry_camera_lod_dense(
              omd,
              mesh,
              camera_lod_settings,
              camera_lod_levels,
              camera_lod_morph_factors,
              camera_lod_radii);
        }
        else if (camera_lod_topology_cache_hit && camera_lod_runtime_data != nullptr) {
          result = generate_ocean_geometry_camera_lod_cached_topology(ctx,
                                                                      mesh,
                                                                      *camera_lod_runtime_data,
                                                                      resolution,
                                                                      camera_lod_levels,
                                                                      camera_lod_morph_factors,
                                                                      camera_lod_radii);
        }
        else {
          result = generate_ocean_geometry_camera_lod(
              ctx,
              omd,
              mesh,
              resolution,
              camera_lod_settings,
              camera_lod_levels,
              camera_lod_morph_factors,
              camera_lod_radii);
          if (result == nullptr) {
            evaluation_status.dense = true;
            evaluation_status.levels = 1;
            evaluation_status.fallback_reason = N_("Camera LOD geometry is unavailable");
            BKE_modifier_set_error(ctx->object,
                                   md,
                                   "%s",
                                   camera_lod_settings.error_message ?
                                       camera_lod_settings.error_message :
                                       "Camera LOD requires a scene camera; falling back to "
                                       "uniform mesh");
            result = generate_ocean_geometry(omd, mesh, resolution, false);
          }
        }
        if (result != nullptr && !camera_lod_dense_fast_path && !camera_lod_topology_cache_hit &&
            camera_lod_topology_cache_enabled && camera_lod_runtime_data != nullptr &&
            camera_lod_levels.size() == result->verts_num &&
            camera_lod_morph_factors.size() == result->verts_num &&
            camera_lod_radii.size() == result->verts_num)
        {
          ocean_modifier_runtime_store_camera_lod_topology_cache(
              ctx,
              *camera_lod_runtime_data,
              camera_lod_topology_cache_key,
              *result,
              camera_lod_levels.as_span(),
              camera_lod_morph_factors.as_span(),
              camera_lod_radii.as_span());
        }
      }
    }
    else {
      result = generate_ocean_geometry(omd, mesh, resolution, false);
    }
    if (profile_enabled) {
      geometry_generate_s = BLI_time_now_seconds() - geometry_generate_start;
    }
  }
  else if (omd->geometry_mode == MOD_OCEAN_GEOM_DISPLACE) {
    OceanEvaluationScope displacement_scope("ocean.geometry_displace");
    const double geometry_generate_start = profile_enabled ? BLI_time_now_seconds() : 0.0;
    result = (Mesh *)BKE_id_copy_ex(nullptr, &mesh->id, nullptr, LIB_ID_COPY_LOCALIZE);
    if (profile_enabled) {
      geometry_generate_s = BLI_time_now_seconds() - geometry_generate_start;
    }
  }

  cfra_for_cache = cfra_scene;
  CLAMP(cfra_for_cache, omd->bakestart, omd->bakeend);
  cfra_for_cache -= omd->bakestart; /* shift to 0 based */

  MutableSpan<float3> positions = result->vert_positions_for_write();
  Array<float3> reference_positions(result->verts_num);
  reference_positions.as_mutable_span().copy_from(positions);
  const Span<int> corner_verts = result->corner_verts();
  const bool use_camera_lod_mesh = use_camera_lod && camera_lod_levels.size() == result->verts_num &&
                                   camera_lod_morph_factors.size() == result->verts_num;

  Array<OceanSplitSupport> geometry_supports;
  Array<float3> custom_normals;
  Array<float> split_debug_level_values;
  Array<float> split_debug_radius_values;
  Array<OceanSplitSupportDebugStats> split_debug_level_stats;
  OceanSplitSupportDebugStats split_debug_all_stats;
  const bool split_debug_enabled = use_camera_lod && ocean_split_debug_enabled();
  bool split_debug_has_level_attr = false;
  bool split_debug_has_radius_attr = false;

  bke::SpanAttributeWriter<float3> ref_coord_attr;
  bke::SpanAttributeWriter<float3> geometry_normal_attr;
  bke::SpanAttributeWriter<float3> geometry_support_cov_attr;
  bke::SpanAttributeWriter<float2> ref_uv_attr;
  bke::SpanAttributeWriter<float> camera_lod_level_attr;
  bke::SpanAttributeWriter<float> camera_lod_split_level_attr;
  bke::SpanAttributeWriter<float> camera_lod_morph_attr;
  bke::SpanAttributeWriter<float> camera_lod_radius_attr;

  if (use_camera_lod) {
    OceanEvaluationScope support_scope("ocean.support_prepare");
    const double support_prepare_local_start = profile_enabled ? BLI_time_now_seconds() : 0.0;
    geometry_supports = use_camera_lod_mesh ?
                           Array<OceanSplitSupport>(result->verts_num) :
                           ocean_geometry_supports(omd, *result, reference_positions, resolution);
    if (!camera_lod_cycles_shading) {
      custom_normals.reinitialize(result->verts_num);
    }

    if (split_debug_enabled && use_camera_lod_mesh) {
      split_debug_level_values.reinitialize(result->verts_num);
      split_debug_radius_values.reinitialize(result->verts_num);
      for (const int vert : split_debug_level_values.index_range()) {
        split_debug_level_values[vert] = float(camera_lod_levels[vert]);
        split_debug_radius_values[vert] = camera_lod_radii[vert];
      }
      split_debug_has_level_attr = true;
      split_debug_has_radius_attr = true;
      split_debug_level_stats.reinitialize(*std::max_element(camera_lod_levels.begin(),
                                                             camera_lod_levels.end()) +
                                           1);
    }
    if (profile_enabled) {
      support_prepare_s += BLI_time_now_seconds() - support_prepare_local_start;
    }
  }

  bool cuda_displaced = false;

  /* Add vertex-colors before displacement: allows lookup based on position. */

  if (omd->flag & MOD_OCEAN_GENERATE_FOAM) {
    OceanEvaluationScope attributes_scope("ocean.attributes_foam");
    const double foam_start = profile_enabled ? BLI_time_now_seconds() : 0.0;
    const bool use_cached_foam = omd->oceancache && omd->cached && !use_camera_lod;
    AttributeOwner owner = AttributeOwner::from_id(&result->id);
    bke::MutableAttributeAccessor attributes = result->attributes_for_write();
    bke::SpanAttributeWriter mloopcols = attributes.lookup_or_add_for_write_span<ColorGeometry4b>(
        BKE_attribute_calc_unique_name(owner, omd->foamlayername), bke::AttrDomain::Corner);
    bke::SpanAttributeWriter<float> compression_attr;
    if (!use_cached_foam) {
      /* Live-only diagnostic used by external calibration tooling. Cached Ocean bakes store
       * thresholded foam, not raw Jminus compression, so do not export synthesized zeros. */
      compression_attr = attributes.lookup_or_add_for_write_span<float>(OCEAN_ATTR_COMPRESSION,
                                                                        bke::AttrDomain::Corner);
    }

    bke::SpanAttributeWriter<ColorGeometry4b> mloopcols_spray;
    if (omd->flag & MOD_OCEAN_GENERATE_SPRAY) {
      mloopcols_spray = attributes.lookup_or_add_for_write_span<ColorGeometry4b>(
          BKE_attribute_calc_unique_name(owner, omd->spraylayername), bke::AttrDomain::Corner);
    }

    if (mloopcols) { /* unlikely to fail */
      /* Foam and spray depend only on the undisplaced vertex position. Sample once per
       * vertex, then scatter to the corner domain instead of repeating the full Ocean
       * lookup (including Jacobian eigenvectors) for every incident face corner. */
      Array<ColorGeometry4b> vertex_foam(result->verts_num);
      Array<float> vertex_compression(compression_attr ? result->verts_num : 0);
      Array<ColorGeometry4b> vertex_spray(mloopcols_spray ? result->verts_num : 0);
      if (!use_camera_lod && !use_cached_foam) {
        cuda_displaced = BKE_ocean_sample_cuda(
            omd->ocean,
            result->verts_num,
            size_co_inv,
            omd->foam_coverage,
            (omd->flag & MOD_OCEAN_INVERT_SPRAY) != 0,
            reinterpret_cast<const float *>(reference_positions.data()),
            reinterpret_cast<float *>(positions.data()),
            reinterpret_cast<unsigned char *>(vertex_foam.data()),
            vertex_compression.data(),
            vertex_spray.is_empty() ? nullptr :
                                      reinterpret_cast<unsigned char *>(vertex_spray.data()));
      }
      if (!cuda_displaced) {
        OceanSplitRuntimeReadScope foam_read_scope{};
        if (!use_cached_foam) {
          BKE_ocean_split_runtime_read_begin(omd->ocean, &foam_read_scope);
        }
        for (const int vert : positions.index_range()) {
          ColorGeometry4b *mlcol = &vertex_foam[vert];
          ColorGeometry4b *mlcolspray = vertex_spray.is_empty() ? nullptr : &vertex_spray[vert];
          const float *vco = reference_positions[vert];
          const float u = OCEAN_CO(size_co_inv, vco[0]);
          const float v = OCEAN_CO(size_co_inv, vco[1]);
          float foam;

          if (use_cached_foam) {
            BKE_ocean_cache_eval_uv(omd->oceancache, &ocr, cfra_for_cache, u, v);
            foam = ocr.foam;
            CLAMP(foam, 0.0f, 1.0f);
          }
          else {
            BKE_ocean_eval_uv_in_scope(&foam_read_scope, &ocr, u, v);
            foam = BKE_ocean_jminus_to_foam(ocr.Jminus, omd->foam_coverage);
          }

          mlcol->r = mlcol->g = mlcol->b = char(foam * 255);
          /* This needs to be set (render engine uses) */
          mlcol->a = 255;
          if (!vertex_compression.is_empty()) {
            vertex_compression[vert] = std::max(-ocr.Jminus, 0.0f);
          }

          if (mlcolspray != nullptr) {
            if (omd->flag & MOD_OCEAN_INVERT_SPRAY) {
              mlcolspray->r = ocr.Eminus[0] * 255;
            }
            else {
              mlcolspray->r = ocr.Eplus[0] * 255;
            }
            mlcolspray->g = 0;
            if (omd->flag & MOD_OCEAN_INVERT_SPRAY) {
              mlcolspray->b = ocr.Eminus[2] * 255;
            }
            else {
              mlcolspray->b = ocr.Eplus[2] * 255;
            }
            mlcolspray->a = 255;
          }
        }
        BKE_ocean_split_runtime_read_end(&foam_read_scope);
      }
      for (const int corner : corner_verts.index_range()) {
        const int vert = corner_verts[corner];
        mloopcols.span[corner] = vertex_foam[vert];
        if (compression_attr) {
          compression_attr.span[corner] = vertex_compression[vert];
        }
        if (mloopcols_spray) {
          mloopcols_spray.span[corner] = vertex_spray[vert];
        }
      }
    }

    mloopcols.finish();
    compression_attr.finish();
    mloopcols_spray.finish();
    if (profile_enabled) {
      foam_s = BLI_time_now_seconds() - foam_start;
    }
  }

  if (use_camera_lod) {
    OceanEvaluationScope attribute_scope("ocean.attributes_export");
    const double support_prepare_start = profile_enabled ? BLI_time_now_seconds() : 0.0;
    bke::MutableAttributeAccessor attributes = result->attributes_for_write();
    ref_coord_attr = attributes.lookup_or_add_for_write_only_span<float3>(OCEAN_ATTR_REF_COORD,
                                                                          bke::AttrDomain::Point);
    geometry_normal_attr = attributes.lookup_or_add_for_write_only_span<float3>(
        OCEAN_ATTR_GEOMETRY_NORMAL, bke::AttrDomain::Point);
    geometry_support_cov_attr = attributes.lookup_or_add_for_write_only_span<float3>(
        OCEAN_ATTR_GEOMETRY_SUPPORT_COV, bke::AttrDomain::Point);
    ref_uv_attr = attributes.lookup_or_add_for_write_only_span<float2>(
        OCEAN_ATTR_REF_UV, bke::AttrDomain::Point);
    if (use_camera_lod_mesh) {
      camera_lod_level_attr = attributes.lookup_or_add_for_write_only_span<float>(
          OCEAN_ATTR_CAMERA_LOD_LEVEL, bke::AttrDomain::Point);
      camera_lod_split_level_attr = attributes.lookup_or_add_for_write_only_span<float>(
          OCEAN_ATTR_CAMERA_LOD_SPLIT_LEVEL, bke::AttrDomain::Point);
      camera_lod_morph_attr = attributes.lookup_or_add_for_write_only_span<float>(
          OCEAN_ATTR_CAMERA_LOD_MORPH, bke::AttrDomain::Point);
      camera_lod_radius_attr = attributes.lookup_or_add_for_write_only_span<float>(
          OCEAN_ATTR_CAMERA_LOD_RADIUS, bke::AttrDomain::Point);
    }
    if (profile_enabled) {
      support_prepare_s += BLI_time_now_seconds() - support_prepare_start;
    }
  }

  /* displace the geometry */

  /* NOTE: tried to parallelized that one and previous foam loop,
   * but gives 20% slower results... odd. */
  {
    OceanEvaluationScope displacement_scope("ocean.displacement");
    const double displacement_start = profile_enabled ? BLI_time_now_seconds() : 0.0;
    if (!cuda_displaced && !use_camera_lod && !(omd->oceancache && omd->cached)) {
      cuda_displaced = BKE_ocean_sample_cuda(
          omd->ocean,
          result->verts_num,
          size_co_inv,
          omd->foam_coverage,
          false,
          reinterpret_cast<const float *>(reference_positions.data()),
          reinterpret_cast<float *>(positions.data()),
          nullptr,
          nullptr,
          nullptr);
    }
    const int verts_num = result->verts_num;
    OceanSplitRuntimeReadScope split_read_scope{};
    const OceanSplitRuntimeReadScope *split_read_scope_ptr = nullptr;
    const bool use_live_dense = !cuda_displaced && !use_camera_lod &&
                                !(omd->oceancache && omd->cached);
    if ((use_camera_lod_mesh || use_live_dense) &&
        BKE_ocean_split_runtime_read_begin(omd->ocean, &split_read_scope))
    {
      split_read_scope_ptr = &split_read_scope;
    }

    for (i = 0; !cuda_displaced && i < verts_num; i++) {
      float *vco = positions[i];
      const float3 reference_co = reference_positions[i];
      const float2 ref_uv = ocean_reference_uv(reference_co, size_co_inv);

      if (use_camera_lod) {
        if (ref_coord_attr) {
          ref_coord_attr.span[i] = ocean_reference_coord(reference_co, omd);
        }
        if (ref_uv_attr) {
          ref_uv_attr.span[i] = ref_uv;
        }
        OceanSplitSupport geometry_support = geometry_supports[i];
        float geometry_disp[3] = {0.0f, 0.0f, 0.0f};
        float geometry_normal[3] = {0.0f, 1.0f, 0.0f};
        int split_level_index = 0;
        int local_level_index = 0;
        float morph_factor = 1.0f;

        if (use_camera_lod_mesh) {
          runtime_sample_calls++;
          split_level_index = std::clamp(
              camera_lod_levels[i], 0, std::max(BKE_ocean_split_level_count_get(omd->ocean) - 1, 0));
          local_level_index = split_level_index;
          const float cell_size = (local_level_index < camera_lod_settings.levels.size()) ?
                                      camera_lod_settings.levels[local_level_index].cell_size :
                                      (camera_lod_settings.finest_cell_size *
                                       exp2f(float(local_level_index)));
          const float support_wavelength = std::max(
              2.0f * std::max(cell_size, 1.0e-6f),
              BKE_ocean_split_min_wavelength_get(omd->ocean) * exp2f(float(split_level_index)));
          geometry_support = ocean_support_isotropic(support_wavelength);

          if (split_read_scope_ptr != nullptr) {
            BKE_ocean_split_runtime_sample_level_in_scope(
                split_read_scope_ptr, split_level_index, ref_uv.x, ref_uv.y, geometry_disp, geometry_normal);
          }
          else {
            BKE_ocean_split_runtime_sample_level(
                omd->ocean, split_level_index, ref_uv.x, ref_uv.y, geometry_disp, geometry_normal);
          }

          morph_factor = camera_lod_morph_factors[i];
          if (split_level_index > 0 && morph_factor < 1.0f) {
            runtime_sample_calls++;
            runtime_morph_blend_calls++;
            float finer_disp[3] = {0.0f, 0.0f, 0.0f};
            float finer_normal[3] = {0.0f, 1.0f, 0.0f};
            if (split_read_scope_ptr != nullptr) {
              BKE_ocean_split_runtime_sample_level_in_scope(
                  split_read_scope_ptr, split_level_index - 1, ref_uv.x, ref_uv.y, finer_disp, finer_normal);
            }
            else {
              BKE_ocean_split_runtime_sample_level(
                  omd->ocean, split_level_index - 1, ref_uv.x, ref_uv.y, finer_disp, finer_normal);
            }
            interp_v3_v3v3(geometry_disp, finer_disp, geometry_disp, morph_factor);
            interp_v3_v3v3(geometry_normal, finer_normal, geometry_normal, morph_factor);
            normalize_v3(geometry_normal);
          }
        }
        else {
          split_support_eval_calls++;
          OceanSplitResult split_result;
          BKE_ocean_eval_uv_split_support(
              omd->ocean, &split_result, ref_uv.x, ref_uv.y, &geometry_support, &geometry_support);
          copy_v3_v3(geometry_disp, split_result.geometry_disp);
          copy_v3_v3(geometry_normal, split_result.geometry_normal);
        }

        geometry_supports[i] = geometry_support;

        vco[2] += geometry_disp[1];

        if (omd->chop_amount > 0.0f) {
          vco[0] += geometry_disp[0];
          vco[1] += geometry_disp[2];
        }

        if (geometry_normal_attr) {
          geometry_normal_attr.span[i] = float3(
              geometry_normal[0], geometry_normal[1], geometry_normal[2]);
        }
        if (geometry_support_cov_attr) {
          geometry_support_cov_attr.span[i] = float3(
              geometry_support.covariance[0], geometry_support.covariance[1], geometry_support.covariance[2]);
        }
        if (camera_lod_level_attr) {
          camera_lod_level_attr.span[i] = float(local_level_index);
        }
        if (camera_lod_split_level_attr) {
          camera_lod_split_level_attr.span[i] = float(split_level_index);
        }
        if (camera_lod_morph_attr) {
          camera_lod_morph_attr.span[i] = morph_factor;
        }
        if (camera_lod_radius_attr && i < camera_lod_radii.size()) {
          camera_lod_radius_attr.span[i] = camera_lod_radii[i];
        }
        if (!custom_normals.is_empty()) {
          custom_normals[i] = float3(geometry_normal[0], geometry_normal[2], geometry_normal[1]);
        }

        if (split_debug_enabled) {
          const float radius = (split_debug_has_radius_attr &&
                                i < split_debug_radius_values.size()) ?
                                   split_debug_radius_values[i] :
                                   0.0f;
          ocean_split_support_debug_accumulate(split_debug_all_stats,
                                               geometry_support,
                                               radius,
                                               split_debug_has_radius_attr,
                                               geometry_normal[1]);

          if (split_debug_has_level_attr && i < split_debug_level_values.size()) {
            const float level_value = split_debug_level_values[i];
            if (isfinite(level_value)) {
              const int debug_level_index = std::max(0, int(floorf(level_value + 0.5f)));
              if (debug_level_index < split_debug_level_stats.size()) {
                ocean_split_support_debug_accumulate(split_debug_level_stats[debug_level_index],
                                                     geometry_support,
                                                     radius,
                                                     split_debug_has_radius_attr,
                                                     geometry_normal[1]);
              }
            }
          }
        }
      }
      else {
        const float u = ref_uv.x;
        const float v = ref_uv.y;

        if (omd->oceancache && omd->cached) {
          BKE_ocean_cache_eval_uv(omd->oceancache, &ocr, cfra_for_cache, u, v);
        }
        else {
          BKE_ocean_eval_uv_in_scope(split_read_scope_ptr, &ocr, u, v);
        }

        vco[2] += ocr.disp[1];

        if (omd->chop_amount > 0.0f) {
          vco[0] += ocr.disp[0];
          vco[1] += ocr.disp[2];
        }
      }
    }
    if (split_read_scope_ptr != nullptr) {
      BKE_ocean_split_runtime_read_end(&split_read_scope);
    }
    if (profile_enabled) {
      displacement_s = BLI_time_now_seconds() - displacement_start;
    }
  }

  result->tag_positions_changed();

  if (use_camera_lod) {
    const double finish_start = profile_enabled ? BLI_time_now_seconds() : 0.0;
    double finish_debug_s = 0.0;
    double finish_attr_s = 0.0;
    double finish_normal_override_s = 0.0;
    double finish_custom_normal_s = 0.0;
    if (split_debug_enabled) {
      const double debug_start = profile_enabled ? BLI_time_now_seconds() : 0.0;
      ocean_split_support_debug_log_stats(ob->id.name + 2, "all", split_debug_all_stats);
      for (const int debug_level_index : split_debug_level_stats.index_range()) {
        if (split_debug_level_stats[debug_level_index].count == 0) {
          continue;
        }
        char label[32];
        std::snprintf(label, sizeof(label), "level=%d", debug_level_index);
        ocean_split_support_debug_log_stats(
            ob->id.name + 2, label, split_debug_level_stats[debug_level_index]);
      }
      fflush(stdout);
      if (profile_enabled) {
        finish_debug_s = BLI_time_now_seconds() - debug_start;
      }
    }

    const double attr_start = profile_enabled ? BLI_time_now_seconds() : 0.0;
    if (ref_coord_attr) {
      ref_coord_attr.finish();
    }
    if (geometry_normal_attr) {
      geometry_normal_attr.finish();
    }
    if (geometry_support_cov_attr) {
      geometry_support_cov_attr.finish();
    }
    if (camera_lod_level_attr) {
      camera_lod_level_attr.finish();
    }
    if (camera_lod_split_level_attr) {
      camera_lod_split_level_attr.finish();
    }
    if (camera_lod_morph_attr) {
      camera_lod_morph_attr.finish();
    }
    if (camera_lod_radius_attr) {
      camera_lod_radius_attr.finish();
    }
    if (ref_uv_attr) {
      ref_uv_attr.finish();
    }
    if (profile_enabled) {
      finish_attr_s = BLI_time_now_seconds() - attr_start;
    }

    if (use_camera_lod_mesh && !custom_normals.is_empty()) {
      const double normal_override_start = profile_enabled ? BLI_time_now_seconds() : 0.0;
      const blender::Span<float3> mesh_normals = result->vert_normals();
      for (const int vert : custom_normals.index_range()) {
        if (vert < camera_lod_levels.size() &&
            camera_lod_levels[vert] == 0)
        {
          custom_normals[vert] = mesh_normals[vert];
        }
      }
      if (profile_enabled) {
        finish_normal_override_s = BLI_time_now_seconds() - normal_override_start;
      }
    }

    if (!custom_normals.is_empty()) {
      /* Non-Cycles renderers fall back to explicit geometry-band displacement plus geometry-band
       * normals. Cycles uses the exported ocean normal attributes directly and avoids building a
       * large custom-normal layer. */
      const double custom_normal_start = profile_enabled ? BLI_time_now_seconds() : 0.0;
      blender::bke::mesh_set_custom_normals_from_verts(*result, custom_normals);
      if (profile_enabled) {
        finish_custom_normal_s = BLI_time_now_seconds() - custom_normal_start;
      }
    }
    if (profile_enabled) {
      finish_s = BLI_time_now_seconds() - finish_start;
      ocean_camera_lod_profile_logf(
          object_name,
          "finish",
          "total_s=%.6f debug_s=%.6f attr_s=%.6f normal_override_s=%.6f "
          "custom_normal_s=%.6f verts=%d corners=%d",
          finish_s,
          finish_debug_s,
          finish_attr_s,
          finish_normal_override_s,
          finish_custom_normal_s,
          result->verts_num,
          result->corners_num);
    }
  }

  if (camera_lod_cache_enabled && camera_lod_runtime_data != nullptr && result != nullptr) {
    const double cache_store_start = profile_enabled ? BLI_time_now_seconds() : 0.0;
    ocean_modifier_runtime_free_camera_lod_cache(*camera_lod_runtime_data);
    camera_lod_runtime_data->camera_lod_cached_result = BKE_mesh_copy_for_eval(*result);
    camera_lod_runtime_data->camera_lod_cached_key = camera_lod_cache_key;
    camera_lod_runtime_data->camera_lod_cached_status = evaluation_status;
    camera_lod_runtime_data->camera_lod_cached_key_valid =
        camera_lod_runtime_data->camera_lod_cached_result != nullptr;
    if (profile_enabled) {
      ocean_camera_lod_profile_logf(
          object_name,
          "modifier_cache_store",
          "mode=camera_lod total_s=%.6f store_s=%.6f verts=%d faces=%d",
          BLI_time_now_seconds() - profile_start,
          BLI_time_now_seconds() - cache_store_start,
          result->verts_num,
          result->faces_num);
    }
  }

  if (dense_runtime && result) {
    const double store_start = profile_enabled ? BLI_time_now_seconds() : 0.0;
    if (BKE_ocean_sampling_snapshot_store(omd->ocean, &dense_runtime->dense_sampling_snapshot)) {
      if (dense_runtime->dense_cached_result) {
        BKE_id_free(nullptr, dense_runtime->dense_cached_result);
      }
      dense_runtime->dense_cached_result = BKE_mesh_copy_for_eval(*result);
      dense_runtime->dense_result_key = dense_result_key;
      dense_runtime->dense_result_key_valid = true;
      if (profile_enabled) {
        ocean_camera_lod_profile_logf(object_name,
                                      "dense_cache_store",
                                      "total_s=%.6f store_s=%.6f resolution=%d verts=%d faces=%d",
                                      BLI_time_now_seconds() - profile_start,
                                      BLI_time_now_seconds() - store_start,
                                      resolution,
                                      result->verts_num,
                                      result->faces_num);
      }
    }
    else {
      dense_runtime->dense_result_key_valid = false;
    }
  }

  if (allocated_ocean) {
    const double cleanup_start = profile_enabled ? BLI_time_now_seconds() : 0.0;
    BKE_ocean_free(omd->ocean);
    omd->ocean = nullptr;
    if (profile_enabled) {
      cleanup_s = BLI_time_now_seconds() - cleanup_start;
    }
  }

  if (profile_enabled) {
    ocean_camera_lod_profile_logf(
        object_name,
        "modifier",
        "mode=%s geometry_mode=%d resolution=%d total_s=%.6f simulation_s=%.6f "
        "geometry_generate_s=%.6f foam_s=%.6f settings_requery_s=%.6f support_prepare_s=%.6f "
        "displacement_s=%.6f finish_s=%.6f cleanup_s=%.6f verts=%d faces=%d "
        "use_camera_lod_mesh=%d dense_fast_path=%d topology_cache_hit=%d "
        "runtime_sample_calls=%d runtime_morph_blend_calls=%d "
        "split_support_eval_calls=%d",
        use_camera_lod ? "camera_lod" : "dense_reference",
        int(omd->geometry_mode),
        resolution,
        BLI_time_now_seconds() - profile_start,
        simulation_s,
        geometry_generate_s,
        foam_s,
        settings_requery_s,
        support_prepare_s,
        displacement_s,
        finish_s,
        cleanup_s,
        result ? result->verts_num : 0,
        result ? result->faces_num : 0,
        int(use_camera_lod_mesh),
        int(camera_lod_dense_fast_path),
        int(camera_lod_topology_cache_hit),
        runtime_sample_calls,
        runtime_morph_blend_calls,
        split_support_eval_calls);
  }

#  undef OCEAN_CO

  if (result != nullptr) {
    publish_viewport_status(evaluation_status);
  }
  return result;
}
#else  /* WITH_OCEANSIM */
static Mesh *doOcean(ModifierData * /*md*/, const ModifierEvalContext * /*ctx*/, Mesh *mesh)
{
  return mesh;
}
#endif /* WITH_OCEANSIM */

static Mesh *modify_mesh(ModifierData *md, const ModifierEvalContext *ctx, Mesh *mesh)
{
  return doOcean(md, ctx, mesh);
}

static void update_depsgraph(ModifierData *md, const ModifierUpdateDepsgraphContext *ctx)
{
#ifdef WITH_OCEANSIM
  OceanModifierData *omd = (OceanModifierData *)md;
  if (ocean_use_camera_lod(omd) && ctx->scene != nullptr) {
    DEG_add_depends_on_transform_relation(ctx->node, "Ocean Modifier");
    DEG_add_scene_camera_relation(ctx->node, ctx->scene, DEG_OB_COMP_TRANSFORM, "Ocean Modifier");
    DEG_add_scene_camera_relation(ctx->node, ctx->scene, DEG_OB_COMP_PARAMETERS, "Ocean Modifier");
    DEG_add_scene_relation(ctx->node, ctx->scene, DEG_SCENE_COMP_PARAMETERS, "Ocean Modifier");
  }
#else
  UNUSED_VARS(md, ctx);
#endif
}

static void blend_read(BlendDataReader * /*reader*/, ModifierData *md)
{
  OceanModifierData *omd = reinterpret_cast<OceanModifierData *>(md);
  omd->oceancache = nullptr;
  omd->ocean = nullptr;
}

ModifierTypeInfo modifierType_Ocean = {
    /*idname*/ "Ocean",
    /*name*/ N_("Ocean"),
    /*struct_name*/ "OceanModifierData",
    /*struct_size*/ sizeof(OceanModifierData),
    /*srna*/ &RNA_OceanModifier,
    /*type*/ ModifierTypeType::Constructive,
    /*flags*/ eModifierTypeFlag_AcceptsMesh | eModifierTypeFlag_SupportsEditmode |
        eModifierTypeFlag_EnableInEditmode,
    /*icon*/ ICON_MOD_OCEAN,

    /*copy_data*/ copy_data,
    /*deform_verts*/ nullptr,

    /*deform_matrices*/ nullptr,
    /*deform_verts_EM*/ nullptr,
    /*deform_matrices_EM*/ nullptr,
    /*modify_mesh*/ modify_mesh,
    /*modify_geometry_set*/ nullptr,

    /*init_data*/ init_data,
    /*required_data_mask*/ required_data_mask,
    /*free_data*/ free_data,
    /*is_disabled*/ nullptr,
    /*update_depsgraph*/ update_depsgraph,
    /*depends_on_time*/ nullptr,
    /*depends_on_normals*/ nullptr,
    /*foreach_ID_link*/ nullptr,
    /*foreach_tex_link*/ nullptr,
    /*free_runtime_data*/ free_runtime_data,
    /*panel_register*/ ocean_modifier_panel_register,
    /*blend_write*/ nullptr,
    /*blend_read*/ blend_read,
    /*foreach_cache*/ nullptr,
    /*foreach_working_space_color*/ nullptr,
};

}  // namespace blender
