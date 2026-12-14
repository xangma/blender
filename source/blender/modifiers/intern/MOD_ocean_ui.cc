/* SPDX-FileCopyrightText: Blender Authors
 *
 * SPDX-License-Identifier: GPL-2.0-or-later */

/** \file
 * \ingroup modifiers
 */

#include <cstdio>
#include <cstring>

#include "BLT_translation.hh"

#include "DNA_modifier_types.h"
#include "DNA_object_types.h"
#include "DNA_scene_types.h"
#include "DNA_screen_types.h"

#include "BKE_context.hh"
#include "BKE_modifier.hh"

#include "DEG_depsgraph_query.hh"

#include "UI_interface_layout.hh"
#include "UI_resources.hh"

#include "RNA_access.hh"
#include "RNA_prototypes.hh"

#include "WM_types.hh"

#include "MOD_ocean_internal.hh"
#include "MOD_ui_common.hh"

namespace blender {

#ifdef WITH_OCEANSIM
static void ocean_fft_grid_info_draw(ui::Layout &layout,
                                     const int viewport_resolution,
                                     const int render_resolution)
{
  const int view_side = viewport_resolution * viewport_resolution;
  const int render_side = render_resolution * render_resolution;
  char label[128];
  std::snprintf(label,
                sizeof(label),
                IFACE_("FFT Grid: %dx%d view / %dx%d render"),
                view_side,
                view_side,
                render_side,
                render_side);
  layout.label(label, ICON_NONE);
}
#endif

static void panel_draw(const bContext * /*C*/, Panel *panel)
{
  ui::Layout &layout = *panel->layout;
#ifdef WITH_OCEANSIM

  PointerRNA ob_ptr;
  PointerRNA *ptr = modifier_panel_get_property_pointers(panel, &ob_ptr);

  layout.use_property_split_set(true);

  ui::Layout &col = layout.column(false);
  col.prop(ptr, "geometry_mode", UI_ITEM_NONE, std::nullopt, ICON_NONE);
  const bool generate_mode = RNA_enum_get(ptr, "geometry_mode") == MOD_OCEAN_GEOM_GENERATE;
  if (generate_mode) {
    ui::Layout &sub = col.column(true);
    sub.prop(ptr, "repeat_x", UI_ITEM_NONE, IFACE_("Repeat X"), ICON_NONE);
    sub.prop(ptr, "repeat_y", UI_ITEM_NONE, IFACE_("Y"), ICON_NONE);
  }

  ui::Layout &sub = col.column(true);
  sub.prop(ptr, "viewport_resolution", UI_ITEM_NONE, IFACE_("Resolution Viewport"), ICON_NONE);
  sub.prop(ptr, "resolution", UI_ITEM_NONE, IFACE_("Render"), ICON_NONE);
  ocean_fft_grid_info_draw(
      sub, RNA_int_get(ptr, "viewport_resolution"), RNA_int_get(ptr, "resolution"));

  col.prop(ptr, "time", UI_ITEM_NONE, std::nullopt, ICON_NONE);

  col.prop(ptr, "depth", UI_ITEM_NONE, std::nullopt, ICON_NONE);
  col.prop(ptr, "size", UI_ITEM_NONE, std::nullopt, ICON_NONE);
  col.prop(ptr, "spatial_size", UI_ITEM_NONE, std::nullopt, ICON_NONE);

  col.prop(ptr, "random_seed", UI_ITEM_NONE, std::nullopt, ICON_NONE);

  col.prop(ptr, "use_normals", UI_ITEM_NONE, std::nullopt, ICON_NONE);

  modifier_error_message_draw(layout, ptr);

#else  /* WITH_OCEANSIM */
  layout.label(RPT_("Built without Ocean modifier"), ICON_NONE);
#endif /* WITH_OCEANSIM */
}

#ifdef WITH_OCEANSIM
static void waves_panel_draw(const bContext * /*C*/, Panel *panel)
{
  ui::Layout &layout = *panel->layout;

  PointerRNA *ptr = modifier_panel_get_property_pointers(panel, nullptr);
  const bool use_realsea = ELEM(RNA_enum_get(ptr, "spectrum"),
                                MOD_OCEAN_SPECTRUM_REALSEA_PM,
                                MOD_OCEAN_SPECTRUM_REALSEA_JONSWAP);
  const bool use_wave_scale = RNA_boolean_get(ptr, "use_wave_scale");

  layout.use_property_split_set(true);

  ui::Layout *col = &layout.column(false);
  if (!use_wave_scale) {
    col->prop(ptr,
              "use_wave_scale",
              UI_ITEM_NONE,
              use_realsea ? IFACE_("Use Amplitude Gain") : IFACE_("Use Scale"),
              ICON_NONE);
  }
  ui::Layout *sub = &col->column(false);
  sub->active_set(use_wave_scale);
  sub->prop(ptr,
            "wave_scale",
            UI_ITEM_NONE,
            use_realsea ? IFACE_("Amplitude Gain") : IFACE_("Scale"),
            ICON_NONE);
  if (!use_realsea) {
    col->prop(ptr, "wave_scale_min", UI_ITEM_NONE, std::nullopt, ICON_NONE);
  }
  col->prop(ptr, "choppiness", UI_ITEM_NONE, std::nullopt, ICON_NONE);
  col->prop(ptr,
            "wind_velocity",
            UI_ITEM_NONE,
            use_realsea ? IFACE_("Wind Speed (U19.5)") : IFACE_("Wind Velocity"),
            ICON_NONE);

  layout.separator();

  col = &layout.column(false);
  if (use_realsea) {
    const bool use_spread = RNA_boolean_get(ptr, "realsea_use_spread");
    col->prop(ptr, "realsea_use_spread", UI_ITEM_NONE, IFACE_("Directional Spread"), ICON_NONE);
    ui::Layout &spread_sub = col->column(false);
    spread_sub.active_set(use_spread);
    spread_sub.prop(ptr, "realsea_spread", UI_ITEM_NONE, IFACE_("Spread Width"), ICON_NONE);
    spread_sub.prop(ptr, "wave_direction", UI_ITEM_NONE, IFACE_("Direction"), ICON_NONE);
  }
  else {
    col->prop(ptr, "wave_alignment", ui::ITEM_R_SLIDER, IFACE_("Alignment"), ICON_NONE);
    ui::Layout &alignment_sub = col->column(false);
    alignment_sub.active_set(RNA_float_get(ptr, "wave_alignment") > 0.0f);
    alignment_sub.prop(ptr, "wave_direction", UI_ITEM_NONE, IFACE_("Direction"), ICON_NONE);
    alignment_sub.prop(ptr, "damping", UI_ITEM_NONE, std::nullopt, ICON_NONE);
  }
}

static void foam_panel_draw_header(const bContext * /*C*/, Panel *panel)
{
  ui::Layout &layout = *panel->layout;

  PointerRNA *ptr = modifier_panel_get_property_pointers(panel, nullptr);

  layout.prop(ptr, "use_foam", UI_ITEM_NONE, IFACE_("Foam"), ICON_NONE);
}

static void foam_panel_draw(const bContext * /*C*/, Panel *panel)
{
  ui::Layout &layout = *panel->layout;

  PointerRNA *ptr = modifier_panel_get_property_pointers(panel, nullptr);

  bool use_foam = RNA_boolean_get(ptr, "use_foam");

  layout.use_property_split_set(true);

  ui::Layout &col = layout.column(false);
  col.active_set(use_foam);
  col.prop(ptr, "foam_layer_name", UI_ITEM_NONE, IFACE_("Data Layer"), ICON_NONE);
  col.prop(ptr, "foam_coverage", UI_ITEM_NONE, IFACE_("Coverage"), ICON_NONE);
}

static void spray_panel_draw_header(const bContext * /*C*/, Panel *panel)
{
  ui::Layout &layout = *panel->layout;

  PointerRNA *ptr = modifier_panel_get_property_pointers(panel, nullptr);

  bool use_foam = RNA_boolean_get(ptr, "use_foam");

  ui::Layout &row = layout.row(false);
  row.active_set(use_foam);
  row.prop(
      ptr, "use_spray", UI_ITEM_NONE, CTX_IFACE_(BLT_I18NCONTEXT_ID_MESH, "Spray"), ICON_NONE);
}

static void spray_panel_draw(const bContext * /*C*/, Panel *panel)
{
  ui::Layout &layout = *panel->layout;

  PointerRNA *ptr = modifier_panel_get_property_pointers(panel, nullptr);

  bool use_foam = RNA_boolean_get(ptr, "use_foam");
  bool use_spray = RNA_boolean_get(ptr, "use_spray");

  layout.use_property_split_set(true);

  ui::Layout &col = layout.column(false);
  col.active_set(use_foam && use_spray);
  col.prop(ptr, "spray_layer_name", UI_ITEM_NONE, IFACE_("Data Layer"), ICON_NONE);
  col.prop(ptr, "invert_spray", UI_ITEM_NONE, IFACE_("Invert"), ICON_NONE);
}

static void spectrum_panel_draw(const bContext * /*C*/, Panel *panel)
{
  ui::Layout &layout = *panel->layout;

  PointerRNA *ptr = modifier_panel_get_property_pointers(panel, nullptr);

  int spectrum = RNA_enum_get(ptr, "spectrum");

  layout.use_property_split_set(true);

  ui::Layout &col = layout.column(false);
  col.prop(ptr, "spectrum", UI_ITEM_NONE, std::nullopt, ICON_NONE);
  if (ELEM(spectrum,
           MOD_OCEAN_SPECTRUM_TEXEL_MARSEN_ARSLOE,
           MOD_OCEAN_SPECTRUM_JONSWAP,
           MOD_OCEAN_SPECTRUM_REALSEA_JONSWAP))
  {
    if (spectrum == MOD_OCEAN_SPECTRUM_REALSEA_JONSWAP) {
      col.prop(ptr, "realsea_peak_enhancement", ui::ITEM_R_SLIDER, IFACE_("Gamma"), ICON_NONE);
    }
    else {
      col.prop(ptr, "sharpen_peak_jonswap", ui::ITEM_R_SLIDER, std::nullopt, ICON_NONE);
    }
    col.prop(ptr, "fetch_jonswap", UI_ITEM_NONE, IFACE_("Fetch"), ICON_NONE);
  }

  if (ELEM(spectrum, MOD_OCEAN_SPECTRUM_REALSEA_PM, MOD_OCEAN_SPECTRUM_REALSEA_JONSWAP)) {
    col.separator();
    col.prop(ptr, "realsea_fmin", UI_ITEM_NONE, IFACE_("Min Frequency (Hz)"), ICON_NONE);
    col.prop(ptr, "realsea_fmax", UI_ITEM_NONE, IFACE_("Max Frequency (Hz)"), ICON_NONE);
  }
}

static void split_panel_draw_header(const bContext * /*C*/, Panel *panel)
{
  PointerRNA *ptr = modifier_panel_get_property_pointers(panel, nullptr);
  const OceanModifierData *omd = static_cast<const OceanModifierData *>(ptr->data);
  ui::Layout &row = panel->layout->row(false);
  row.active_set(omd->geometry_mode == MOD_OCEAN_GEOM_GENERATE);
  row.prop(ptr, "use_camera_lod", UI_ITEM_NONE, IFACE_("Camera LOD"), ICON_NONE);
}

static void camera_lod_status_draw(const bContext *C,
                                   ui::Layout &layout,
                                   Object *object,
                                   OceanModifierData *omd)
{
  const Scene *scene = CTX_data_scene(C);
  char label[256];
  std::snprintf(label,
                sizeof(label),
                IFACE_("Scene Camera: %s"),
                scene && scene->camera ? scene->camera->id.name + 2 : IFACE_("None"));
  layout.label(label, ICON_CAMERA_DATA);

  if (omd->geometry_mode != MOD_OCEAN_GEOM_GENERATE) {
    layout.label(RPT_("Inactive in Displace mode"), ICON_INFO);
    return;
  }
  if (!ocean_use_camera_lod(omd)) {
    layout.label(RPT_("Disabled (dense mesh)"), ICON_INFO);
    return;
  }
  if ((omd->modifier.mode & eModifierMode_Realtime) == 0) {
    layout.label(RPT_("Viewport modifier disabled"), ICON_INFO);
    return;
  }

  /* Read the current dependency graph without scheduling simulation from a UI draw. */
  Depsgraph *depsgraph = CTX_data_depsgraph_pointer(C);
  Object *object_eval = DEG_get_evaluated(depsgraph, object);
  ModifierData *modifier_eval = object_eval != object &&
                                        DEG_id_is_fully_evaluated(depsgraph, &object_eval->id) &&
                                        DEG_object_geometry_is_evaluated(*object_eval) ?
                                    BKE_modifiers_findby_persistent_uid(
                                        object_eval, omd->modifier.persistent_uid) :
                                    nullptr;
  const OceanModifierRuntimeData *runtime = modifier_eval &&
                                                    modifier_eval->type == eModifierType_Ocean ?
                                                static_cast<const OceanModifierRuntimeData *>(
                                                    modifier_eval->runtime) :
                                                nullptr;
  if (runtime == nullptr || !runtime->camera_lod_viewport_status.evaluated) {
    layout.label(RPT_("Viewport: Awaiting evaluation"), ICON_INFO);
  }
  else {
    const OceanCameraLODEvaluationStatus &status = runtime->camera_lod_viewport_status;
    if (status.dense) {
      layout.label(status.fallback_reason != nullptr ? RPT_(status.fallback_reason) :
                                                       RPT_("Viewport: Dense mesh"),
                   ICON_INFO);
    }
    else {
      std::snprintf(
          label, sizeof(label), IFACE_("Viewport: Adaptive LOD (%d levels)"), status.levels);
      layout.label(label, ICON_NONE);
      if (status.fallback_reason != nullptr) {
        layout.label(RPT_(status.fallback_reason), ICON_INFO);
      }
    }
  }
  if (scene && !STREQ(scene->r.engine, RE_engine_id_CYCLES)) {
    layout.label(RPT_("Final render uses dense mesh; select Cycles for LOD"), ICON_INFO);
  }
}

static void split_panel_draw(const bContext *C, Panel *panel)
{
  ui::Layout &layout = *panel->layout;

  PointerRNA ob_ptr;
  PointerRNA *ptr = modifier_panel_get_property_pointers(panel, &ob_ptr);
  OceanModifierData *omd = static_cast<OceanModifierData *>(ptr->data);
  const bool use_camera_lod = ocean_use_camera_lod(omd);
  const bool is_recoverable = ocean_camera_lod_policy(omd) ==
                              MOD_OCEAN_LOD_POLICY_RECOVERABLE_WAVES;

  layout.use_property_split_set(true);

  camera_lod_status_draw(C, layout, static_cast<Object *>(ob_ptr.data), omd);
  layout.separator();

  ui::Layout &col = layout.column(false);
  col.active_set(use_camera_lod);
  col.prop(ptr, "lod_policy", UI_ITEM_NONE, IFACE_("Policy"), ICON_NONE);
  if (is_recoverable) {
    col.prop(ptr, "lod_min_wave_pixels", UI_ITEM_NONE, std::nullopt, ICON_NONE);
  }
  col.prop(ptr,
           "lod_pixel_error",
           UI_ITEM_NONE,
           is_recoverable ? IFACE_("Pixel Error Bound") : IFACE_("Pixel Error"),
           ICON_NONE);
  col.prop(ptr, "lod_levels", UI_ITEM_NONE, IFACE_("Maximum Levels"), ICON_NONE);
}

static void split_advanced_panel_draw(const bContext * /*C*/, Panel *panel)
{
  ui::Layout &layout = *panel->layout;

  PointerRNA *ptr = modifier_panel_get_property_pointers(panel, nullptr);
  OceanModifierData *omd = static_cast<OceanModifierData *>(ptr->data);
  const bool use_camera_lod = ocean_use_camera_lod(omd);
  const bool stereo_dataset_mode = RNA_enum_get(ptr, "lod_usage_mode") ==
                                   MOD_OCEAN_LOD_USAGE_STEREO_DATASET;
  const bool use_realsea = ELEM(RNA_enum_get(ptr, "spectrum"),
                                MOD_OCEAN_SPECTRUM_REALSEA_PM,
                                MOD_OCEAN_SPECTRUM_REALSEA_JONSWAP);

  layout.use_property_split_set(true);

  ui::Layout &lod_col = layout.column(false);
  lod_col.active_set(use_camera_lod);
  lod_col.prop(ptr,
               "lod_camera_full_spectrum_radius",
               UI_ITEM_NONE,
               IFACE_("Full-spectrum Radius"),
               ICON_NONE);
  lod_col.prop(ptr, "lod_usage_mode", UI_ITEM_NONE, IFACE_("Usage"), ICON_NONE);
  if (stereo_dataset_mode) {
    lod_col.label(RPT_("Validity: Geometry Strict (required)"), ICON_NONE);
  }
  else {
    lod_col.prop(ptr, "lod_validation_mode", UI_ITEM_NONE, IFACE_("Validity"), ICON_NONE);
  }

  layout.separator();
  layout.prop(ptr,
              "use_wave_scale",
              UI_ITEM_NONE,
              use_realsea ? IFACE_("Use Amplitude Gain") : IFACE_("Use Scale"),
              ICON_NONE);
}

static void bake_panel_draw(const bContext * /*C*/, Panel *panel)
{
  ui::Layout &layout = *panel->layout;

  PointerRNA *ptr = modifier_panel_get_property_pointers(panel, nullptr);

  layout.use_property_split_set(true);

  bool is_cached = RNA_boolean_get(ptr, "is_cached");
  bool use_foam = RNA_boolean_get(ptr, "use_foam");
  const bool use_camera_lod = ocean_use_camera_lod(static_cast<OceanModifierData *>(ptr->data));

  if (use_camera_lod && !is_cached) {
    layout.label(IFACE_("Camera LOD uses live simulation only"), ICON_INFO);
    layout.label(IFACE_("Bake/cache is unavailable while Camera LOD is enabled"), ICON_NONE);
    return;
  }

  if (is_cached) {
    PointerRNA op_ptr = layout.op("OBJECT_OT_ocean_bake",
                                  IFACE_("Delete Bake"),
                                  ICON_NONE,
                                  wm::OpCallContext::InvokeDefault,
                                  UI_ITEM_NONE);
    RNA_boolean_set(&op_ptr, "free", true);
  }
  else {
    PointerRNA op_ptr = layout.op("OBJECT_OT_ocean_bake",
                                  IFACE_("Bake"),
                                  ICON_NONE,
                                  wm::OpCallContext::InvokeDefault,
                                  UI_ITEM_NONE);
    RNA_boolean_set(&op_ptr, "free", false);
  }

  layout.prop(ptr, "filepath", UI_ITEM_NONE, std::nullopt, ICON_NONE);

  ui::Layout *col = &layout.column(true);
  col->enabled_set(!is_cached);
  col->prop(ptr, "frame_start", UI_ITEM_NONE, IFACE_("Frame Start"), ICON_NONE);
  col->prop(ptr, "frame_end", UI_ITEM_NONE, IFACE_("End"), ICON_NONE);

  col = &layout.column(false);
  col->active_set(use_foam);
  col->prop(ptr, "bake_foam_fade", UI_ITEM_NONE, std::nullopt, ICON_NONE);
}
#endif /* WITH_OCEANSIM */

void ocean_modifier_panel_register(ARegionType *region_type)
{
  PanelType *panel_type = modifier_panel_register(region_type, eModifierType_Ocean, panel_draw);
#ifdef WITH_OCEANSIM
  modifier_subpanel_register(region_type, "waves", "Waves", nullptr, waves_panel_draw, panel_type);
  PanelType *foam_panel = modifier_subpanel_register(
      region_type, "foam", "", foam_panel_draw_header, foam_panel_draw, panel_type);
  modifier_subpanel_register(
      region_type, "spray", "", spray_panel_draw_header, spray_panel_draw, foam_panel);
  modifier_subpanel_register(
      region_type, "spectrum", "Spectrum", nullptr, spectrum_panel_draw, panel_type);
  PanelType *split_panel = modifier_subpanel_register(
      region_type, "split", "", split_panel_draw_header, split_panel_draw, panel_type);
  modifier_subpanel_register(
      region_type, "advanced", "Advanced", nullptr, split_advanced_panel_draw, split_panel);
  modifier_subpanel_register(region_type, "bake", "Bake", nullptr, bake_panel_draw, panel_type);
#else
  UNUSED_VARS(panel_type);
#endif /* WITH_OCEANSIM */
}

}  // namespace blender
