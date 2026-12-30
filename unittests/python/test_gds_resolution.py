#!/usr/bin/env python3
"""Exercise the actual GDS exporter on synthetic technologies (no PDK needed).

Each test runs in a fresh process because the Hurricane technology and Cfg
registries are singletons. Inspect the raw GDS UNITS and XY records, not just
a success code or a reconstructed layout. Run after rebuilding Coriolis:
    python3 unittests/python/test_gds_resolution.py -v

Optional CORIOLIS_GDS_TEST_DRIVER is for a locally compiled test entry point
of the same C++ driver, before reinstalling the wheel.
"""
import ctypes
import json
import math
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest

METRIC = "gdsDriver.metricDbu"
USER = "gdsDriver.dbuPerUu"
DRIVER_ENV = "CORIOLIS_GDS_TEST_DRIVER"

def real8(raw):
    """Decode a GDSII base-16 floating-point number."""
    assert len(raw) == 8
    if not any(raw):
        return 0.0
    return (-1 if raw[0] & 0x80 else 1) * (
        int.from_bytes(raw[1:], "big") / 2**56
    ) * 16.0 ** ((raw[0] & 0x7f) - 64)

def read_gds(path):
    data = path.read_bytes()
    units, xy = None, []
    i = 0
    while i < len(data):
        length, record, dtype = struct.unpack_from(">HBB", data, i)
        assert length >= 4 and i + length <= len(data)
        payload = data[i + 4:i + length]
        if record == 0x03:
            assert dtype == 0x05 and len(payload) == 16 and units is None
            units = real8(payload[:8]), real8(payload[8:])
        if record == 0x10:
            assert dtype == 0x03 and len(payload) % 8 == 0
            xy.extend(struct.iter_unpack(">ii", payload))
        i += length
    assert units is not None and xy
    return units, xy

def probe(spec):
    from coriolis import CRL, Cfg, Hurricane as H
    db = H.DataBase.create()
    H.DbU.setPrecision(2)
    H.DbU.setPhysicalsPerGrid(spec["grid_nm"], H.DbU.UnitPowerNano)
    tech = H.Technology.create(db, "GdsResolutionTest")
    layer = H.BasicLayer.create(tech, "metal", H.BasicLayer.Material(H.BasicLayer.Material.metal))
    layer.setGds2Layer(42)
    layer.setGds2Datatype(0)
    root = db.getRootLibrary() or H.Library.create(db, "root")
    lib = H.Library.create(root, "GdsResolution")
    grid = H.DbU.fromGrid(1.0)

    def new_cell(name):
        H.UpdateSession.open()
        cell = H.Cell.create(lib, name)
        cell.setAbutmentBox(H.Box(-2*grid, -grid, 3*grid, 2*grid))
        net = H.Net.create(cell, "n")
        H.Pad.create(net, layer, H.Box(-2*grid, -grid, 3*grid, 2*grid))
        H.UpdateSession.close()
        return cell

    for key, value in spec.get("params", {}).items():
        if isinstance(value, str):
            # Also exercise a wrong Cfg type without performing unsafe conversion.
            Cfg.getParamString(key, value)
        else:
            Cfg.getParamDouble(key, value)

    def cfg_snapshot():
        # Avoid creating defaults while checking whether the export mutates Cfg.
        return tuple(Cfg.hasParameter(k) for k in (METRIC, USER))

    keys_before = cfg_snapshot()
    explicit_before = {k: Cfg.getParamDouble(k).asString()
                       for k, v in spec.get("params", {}).items()
                       if not isinstance(v, str)}

    def save(cell):
        if DRIVER_ENV in os.environ:
            driver = ctypes.CDLL(os.environ[DRIVER_ENV])
            fn = driver.savePatchedGdsByName
            fn.argtypes = [ctypes.c_char_p, ctypes.c_char_p]
            fn.restype = ctypes.c_int
            return fn(b"GdsResolution", str(cell.getName()).encode()) == 1
        CRL.Gds.save(cell)
        return True

    def check_export(name, expected_nm, grid_nm):
        cell = new_cell(name)
        path = Path(name + ".gds")
        try:
            ok = save(cell)
        except Exception as exc:
            print("GDS_REJECTED", str(exc), flush=True)
            ok = False
        if expected_nm is None:
            assert not ok, "Invalid configuration was accepted"
            assert not path.exists(), "Export opened the GDS despite invalid stream units"
            return
        assert ok, "Valid configuration was rejected"
        (dbu_per_uu, metric), xy = read_gds(path)
        assert math.isclose(metric, expected_nm*1e-9, rel_tol=1e-13)
        assert math.isclose(dbu_per_uu, expected_nm*1e-3, rel_tol=1e-13)
        ratio = round(grid_nm / expected_nm)
        # Exact integer coordinates, including negative values and plate width.
        expected = {(-2*ratio, -ratio), (3*ratio, -ratio),
                    (3*ratio, 2*ratio), (-2*ratio, 2*ratio)}
        assert set(xy) == expected, (xy, expected)
        print("GDS_UNITS", dbu_per_uu, metric, "XY", xy, flush=True)

    check_export("units_test", spec.get("expected_nm"), spec["grid_nm"])
    if "repeat_grid_nm" in spec:
        # In automatic mode, a later grid change must not reuse stale defaults.
        H.DbU.setPhysicalsPerGrid(spec["repeat_grid_nm"], H.DbU.UnitPowerNano)
        check_export("units_repeat", spec["repeat_expected_nm"], spec["repeat_grid_nm"])
    assert cfg_snapshot() == keys_before, "Exporter created Cfg parameters"
    for k, value in explicit_before.items():
        assert Cfg.getParamDouble(k).asString() == value, "Exporter changed explicit Cfg value"

class GdsResolutionTests(unittest.TestCase):
    def run_case(self, grid_nm, expected_nm, params=None, **extra):
        spec = dict(grid_nm=grid_nm, expected_nm=expected_nm, params=params or {}, **extra)
        with tempfile.TemporaryDirectory(prefix="coriolis_gds_units_") as tmp:
            p = subprocess.run([sys.executable, "-B", str(Path(__file__).resolve()),
                                "--probe", json.dumps(spec)], cwd=tmp,
                               stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
            self.assertEqual(p.returncode, 0, p.stdout)

    def test_auto_25nm_grid(self):
        self.run_case(25, 5)

    def test_auto_5nm_grid(self):
        self.run_case(5, 1)

    def test_auto_fractional_grid(self):
        self.run_case(2.5, 0.5)

    def test_auto_nonstandard_grid(self):
        self.run_case(7.5, 1.5)

    def test_auto_coarse_grid(self):
        self.run_case(100, 10)

    def test_auto_recomputed_without_cfg_mutation(self):
        self.run_case(25, 5, repeat_grid_nm=2.5, repeat_expected_nm=0.5)

    def test_explicit_pair(self):
        self.run_case(25, 1, {METRIC: 1e-9, USER: 0.001})

    def test_explicit_metric_only(self):
        self.run_case(25, 5, {METRIC: 5e-9})

    def test_explicit_user_only(self):
        self.run_case(5, 1, {USER: 0.001})

    def test_explicit_fractional_grid(self):
        self.run_case(2.5, 0.5, {METRIC: 0.5e-9, USER: 0.0005})

    def test_inconsistent_units(self):
        self.run_case(25, None, {METRIC: 10e-9, USER: 0.001})

    def test_nonintegral_grid_ratio(self):
        self.run_case(2.5, None, {METRIC: 1e-9, USER: 0.001})

    def test_resolution_larger_than_grid(self):
        self.run_case(5, None, {METRIC: 10e-9, USER: 0.01})

    def test_zero_metric(self):
        self.run_case(5, None, {METRIC: 0.0})

    def test_negative_user(self):
        self.run_case(5, None, {USER: -0.001})

    def test_nan_metric(self):
        self.run_case(5, None, {METRIC: float("nan")})

    def test_infinite_metric(self):
        self.run_case(5, None, {METRIC: float("inf")})

    def test_wrong_cfg_type(self):
        self.run_case(5, None, {METRIC: "1e-9"})

    def test_grid_ratio_overflow(self):
        self.run_case(5, None, {METRIC: 1e-20})

if __name__ == "__main__":
    if len(sys.argv) > 1 and sys.argv[1] == "--probe":
        probe(json.loads(sys.argv[2]))
    else:
        unittest.main()
