#!/usr/bin/env python3
"""Regression tests for Oroshi implant-mask policy.

Run with an installed Coriolis built from the patched sources:
    python3 unittests/python/test_oroshi_implants.py

Every layout runs in a fresh process because Hurricane and Oroshi keep the
technology and rule cache for the lifetime of the process. The 180 nm kit
is used only as a regression fixture: disabling a mask here tests generator
behaviour, not the physical validity of the resulting 180 nm layout.
"""

import json
import subprocess
import sys
import unittest
from collections import Counter


def probe(kind, width, nPolicy, pPolicy):
    # Import Analog before the technology and the layout generator.
    from coriolis.Hurricane import DataBase, Library, DbU
    from coriolis import CRL, Analog
    from coriolis.technos.node180 import scn6m_deep_09

    db = DataBase.getDB()
    tech = db.getTechnology()
    for name, value in (('drawNImplant', nPolicy), ('drawPImplant', pPolicy)):
        assert not tech.hasUnitRule(name)
        if value is not None:
            tech.addUnitRule(name, 'regression test only').addValue(float(value))
            assert tech.hasUnitRule(name)
            assert tech.getUnitRule(name).getDoubleValue() == value

    root = db.getRootLibrary() or Library.create(db, 'root')
    lib = Library.create(root, 'ImplantPolicyTest')
    pair = Analog.DifferentialPair.create(lib, 'dp', getattr(Analog.DifferentialPair, kind), False)
    pair.getParameter('Layout Styles').setValue('WIP DP')
    pair.getParameter('W').setValue(DbU.fromPhysical(width, DbU.UnitPowerMicro))
    pair.getParameter('L').setValue(DbU.fromPhysical(0.6, DbU.UnitPowerMicro))
    pair.getParameter('M').setValue(4)
    pair.setMint(2)
    pair.setExternalDummy(1)
    pair.setSourceFirst(True)
    pair.setBulkType(0xf)

    generator = Analog.LayoutGenerator()
    generator.setDevice(pair)
    assert generator.drawLayout()
    bbox = pair.getAbutmentBox()
    assert not bbox.isEmpty()

    shapes = []
    for net in pair.getNets():
        for component in net.getComponents():
            layer = component.getLayer()
            if layer is None: continue  # Logical plugs are not mask geometry.
            box = component.getBoundingBox()
            shapes.append((str(net.getName()), str(layer.getName()),
                           box.getXMin(), box.getYMin(), box.getXMax(), box.getYMax()))
    counts = Counter(shape[1] for shape in shapes)
    for name, value in (('nImplant', nPolicy), ('pImplant', pPolicy)):
        layerName = str(tech.getLayer(name).getName())
        assert (counts[layerName] > 0) == (value != 0), (kind, name, counts)
    assert counts[str(tech.getLayer('active').getName())] > 0
    assert (counts[str(tech.getLayer('nWell').getName())] > 0) == (kind == 'PMOS')
    print(json.dumps({'bbox': (bbox.getXMin(), bbox.getYMin(), bbox.getXMax(), bbox.getYMax()),
                      'shapes': sorted(shapes)}, sort_keys=True))


def probePolicyErrors():
    from coriolis.Hurricane import DataBase, Technology
    from coriolis import CRL, Analog
    from coriolis.oroshi.dtr import Rules

    db = DataBase.getDB() or DataBase.create()
    tech = Technology.create(db, 'test_implant_policy')
    rules = Rules()
    rules.load(tech)
    # An undeclared policy defaults to explicit and must not silently turn a
    # missing layer into an implicit implant.
    try:
        rules.getImplantLayer('nImplant')
    except ValueError as exc:
        assert 'Missing explicit implant layer' in str(exc)
    else:
        raise AssertionError('missing explicit layer accepted')
    tech.addUnitRule('drawNImplant', 'regression test only').addValue(0.0)
    assert rules.getImplantLayer('nImplant') is None
    tech.addUnitRule('drawPImplant', 'regression test only').addValue(2.0)
    try:
        rules.getImplantLayer('pImplant')
    except ValueError as exc:
        assert 'must be 0 or 1' in str(exc)
    else:
        raise AssertionError('invalid mask policy accepted')


class ImplantPolicyTests(unittest.TestCase):
    def runProbe(self, *args):
        process = subprocess.run([sys.executable, __file__, *map(str, args)],
                                 capture_output=True, text=True)
        self.assertEqual(process.returncode, 0, process.stdout + process.stderr)
        self.assertNotIn('[ERROR]', process.stdout + process.stderr)
        return process.stdout

    def test_explicit_defaults(self):
        for kind in ('NMOS', 'PMOS'):
            for width in (4.0, 1.2):
                with self.subTest(kind=kind, width=width):
                    default = self.runProbe('--probe', kind, width, '-', '-')
                    explicit = self.runProbe('--probe', kind, width, 1, 1)
                    self.assertEqual(json.loads(default), json.loads(explicit))

    def test_implicit_masks(self):
        # The narrow-width case also exercises the extra active/implant
        # shapes that Stack draws around diffusion contacts.
        for kind in ('NMOS', 'PMOS'):
            for width in (4.0, 1.2):
                for n, p in ((0, 1), (1, 0), (0, 0)):
                    with self.subTest(kind=kind, width=width, n=n, p=p):
                        self.runProbe('--probe', kind, width, n, p)

    def test_missing_layer_and_invalid_policy(self):
        self.runProbe('--policy-errors')


if __name__ == '__main__':
    if len(sys.argv) > 1 and sys.argv[1] == '--probe':
        _, _, kind, width, n, p = sys.argv
        probe(kind, float(width), None if n == '-' else int(n),
              None if p == '-' else int(p))
    elif len(sys.argv) > 1 and sys.argv[1] == '--policy-errors':
        probePolicyErrors()
    else:
        unittest.main()
