"""Portable dependency/version and actual native operation acceptance."""
import json
from pathlib import Path
import importlib.util
import subprocess
import sys
import unittest
from unittest.mock import patch

script=Path(__file__).with_name('geo-roof-probe.py')
spec=importlib.util.spec_from_file_location('nr_geo_roof_probe',script)
assert spec and spec.loader
probe=importlib.util.module_from_spec(spec);spec.loader.exec_module(probe)


class GeodataProbe(unittest.TestCase):
    def test_old_shapely_import_is_not_enough(self):
        with patch.object(probe,'version',side_effect=lambda key:'1.8.5' if key=='shapely' else '1.5.2' if key=='rasterio' else '11.3.0' if key=='pillow' else '2.2.6'):
            with patch.object(probe.importlib,'import_module',wraps=probe.importlib.import_module) as load:
                status=probe.probe()
                self.assertFalse(status['ready'])
                self.assertIn('expected at least 2.0',status['errors']['shapely'])
                self.assertNotIn('shapely',[r.args[0] for r in load.call_args_list])

    def test_loader_failure_names_the_exact_wheel(self):
        original=probe.importlib.import_module
        def fail(module):
            if module=='rasterio':
                raise ImportError('fixture: DLL load failed for GDAL')
            return original(module)
        with patch.object(probe.importlib,'import_module',side_effect=fail):
            status=probe.probe()
        self.assertFalse(status['ready'])
        self.assertIn('DLL load failed',status['errors']['rasterio'])

    def test_actual_worker_metadata_and_native_operations(self):
        checked=subprocess.run([sys.executable,'-I','-B',str(script)],check=True,capture_output=True,text=True,timeout=12)
        state=json.loads(checked.stdout)
        self.assertTrue(state['ready'],state)
        self.assertSetEqual(set(state['versions']),{'numpy','pillow','shapely','rasterio'})
        self.assertEqual(state['errors'],{})


if __name__=='__main__':
    unittest.main()
