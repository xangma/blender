# SPDX-FileCopyrightText: 2026 Blender Authors
#
# SPDX-License-Identifier: GPL-2.0-or-later

"""Check physical Ocean controls against saved legacy storage and evaluated geometry.

Run with: blender -b --factory-startup --python-exit-code 1 --python physics_ocean_controls.py
"""

import json
import math
from pathlib import Path
import tempfile

import bpy
import numpy as np


def make_ocean(name):
    bpy.ops.mesh.primitive_plane_add()
    obj = bpy.context.object
    obj.name = name
    modifier = obj.modifiers.new("Ocean", "OCEAN")
    modifier.spectrum = "REALSEA_JONSWAP"
    modifier.geometry_mode = "GENERATE"
    modifier.use_camera_lod = False
    modifier.resolution = modifier.viewport_resolution = 8
    modifier.spatial_size = 500
    modifier.size = 1.0
    modifier.repeat_x = modifier.repeat_y = 1
    modifier.wind_velocity = 15.0
    modifier.depth = 1000.0
    modifier.choppiness = 0.0
    modifier.use_wave_scale = False
    modifier.wave_scale = 1.0
    modifier.realsea_fmin = 0.05
    modifier.realsea_fmax = 1.0
    modifier.realsea_use_spread = False
    modifier.fetch_jonswap = 100000.0
    modifier.random_seed = 0
    modifier.time = 0.0
    return obj, modifier


def close(actual, expected):
    assert math.isclose(actual, expected, rel_tol=1e-6, abs_tol=1e-6), (actual, expected)


def height_field(obj, modifier):
    bpy.context.view_layer.update()
    evaluated = obj.evaluated_get(bpy.context.evaluated_depsgraph_get())
    mesh = evaluated.to_mesh()
    try:
        n = modifier.viewport_resolution ** 2
        assert len(mesh.vertices) == (n + 1) ** 2
        coordinates = np.empty(3 * len(mesh.vertices), dtype=np.float32)
        mesh.vertices.foreach_get("co", coordinates)
        # Exclude duplicate periodic endpoints when measuring variance.
        heights = coordinates.reshape(n + 1, n + 1, 3)[:-1, :-1, 2].astype(np.float64)
        assert np.isfinite(heights).all()
        return heights
    finally:
        evaluated.to_mesh_clear()


def check_stock_defaults():
    """Simulate stock 5.2 SDNA without needing a second Blender executable."""
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.mesh.primitive_plane_add()
    obj = bpy.context.object
    modifier = obj.modifiers.new("Ocean", "OCEAN")
    assert modifier.spectrum == "PHILLIPS" and not modifier.use_camera_lod
    assert modifier.use_wave_scale and modifier.realsea_use_spread
    modifier.wave_scale = 2.5
    modifier.use_foam = True
    # Stock flags contain neither fork-specific bit. Hide the fork fields from
    # SDNA matching without changing block lengths or the file version.
    modifier.use_wave_scale = modifier.realsea_use_spread = False
    modifier.lod_levels = 1
    with tempfile.TemporaryDirectory(prefix="ocean-stock-") as directory:
        path = Path(directory) / "stock.blend"
        bpy.ops.wm.save_as_mainfile(filepath=str(path), compress=False)
        blocks, marker, data = path.read_bytes().rpartition(b"SDNANAME")
        assert marker
        for field in (b"realsea_fmin", b"realsea_fmax", b"realsea_dvar", b"lod_pixel_error", b"lod_levels"):
            name = b"\0" + field + b"\0"
            assert name in data, field
            data = data.replace(name, b"\0_" + field[1:] + b"\0")
        path.write_bytes(blocks + marker + data)
        bpy.ops.wm.open_mainfile(filepath=str(path))
        restored = bpy.context.object.modifiers["Ocean"]
        assert restored.use_wave_scale and restored.realsea_use_spread
        assert restored.use_foam and not restored.use_camera_lod
        close(restored.wave_scale, 2.5)
        close(restored.realsea_fmin, 0.05)
        close(restored.lod_pixel_error, 0.5)
        assert restored.lod_levels == 5


def main():
    check_stock_defaults()
    bpy.ops.wm.read_factory_settings(use_empty=True)
    obj, modifier = make_ocean("PhysicalGamma")
    prop = modifier.bl_rna.properties["realsea_peak_enhancement"]
    close(prop.hard_min, 1.0)
    close(prop.hard_max, 6.0)
    close(prop.default, 3.3)
    assert not prop.is_animatable

    # Reading an old zero must preserve storage and the exact default sea.
    assert modifier.sharpen_peak_jonswap == 0.0
    close(modifier.realsea_peak_enhancement, 3.3)
    assert modifier.sharpen_peak_jonswap == 0.0
    default_heights = height_field(obj, modifier)
    modifier.realsea_peak_enhancement = 3.3
    close(modifier.sharpen_peak_jonswap, 0.33)
    assert np.allclose(height_field(obj, modifier), default_heights, rtol=1e-5, atol=1e-5)

    # This is an effective geometry check: moving the physical slider upwards
    # must increase peak energy instead of the old zero-to-positive discontinuity.
    gammas = (1.0, 1.1, 2.0, 3.3, 5.9, 6.0)
    variances = []
    for gamma in gammas:
        modifier.realsea_peak_enhancement = gamma
        close(modifier.realsea_peak_enhancement, gamma)
        variances.append(float(np.var(height_field(obj, modifier))))
    assert all(b > a for a, b in zip(variances, variances[1:])), variances

    # Old raw values retain their existing effective meanings without migration.
    saved = []
    for name, spectrum, raw, effective in (
            ("SavedZero", "REALSEA_JONSWAP", 0.0, 3.3),
            ("SavedLow", "REALSEA_JONSWAP", 0.001, 1.0),
            ("SavedHigh", "REALSEA_JONSWAP", 0.9, 6.0),
            ("SavedLegacy", "JONSWAP", 0.9, 6.0)):
        _, old_modifier = make_ocean(name)
        old_modifier.resolution = old_modifier.viewport_resolution = 1
        old_modifier.spectrum = spectrum
        old_modifier.sharpen_peak_jonswap = raw
        close(old_modifier.realsea_peak_enhancement, effective)
        close(old_modifier.sharpen_peak_jonswap, raw)
        saved.append((name, spectrum, raw, effective))

    modifier.realsea_peak_enhancement = 4.2
    saved.append((obj.name, modifier.spectrum, 0.42, 4.2))
    with tempfile.TemporaryDirectory(prefix="ocean-controls-") as directory:
        path = str(Path(directory) / "ocean-controls.blend")
        bpy.ops.wm.save_as_mainfile(filepath=path)
        bpy.ops.wm.open_mainfile(filepath=path)
        for name, spectrum, raw, effective in saved:
            reopened = bpy.data.objects[name].modifiers["Ocean"]
            assert reopened.spectrum == spectrum
            assert not reopened.use_wave_scale and not reopened.realsea_use_spread
            close(reopened.sharpen_peak_jonswap, raw)
            close(reopened.realsea_peak_enhancement, effective)

    print(json.dumps({"gamma": gammas, "height_variance": variances, "saved_cases": len(saved)}))
    print("Ocean physical controls and legacy file compatibility: PASS")


if __name__ == "__main__":
    main()
