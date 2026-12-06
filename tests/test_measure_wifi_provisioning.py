import importlib.util
from pathlib import Path
import sys
import unittest

class WifiMeasurementTest(unittest.TestCase):
    def module(self):
        sys.path.insert(0,str(Path(__file__).parents[1]/'scripts'))
        spec=importlib.util.spec_from_file_location('measure_wifi',Path(__file__).parents[1]/'scripts/measure_wifi_provisioning.py')
        module=importlib.util.module_from_spec(spec);spec.loader.exec_module(module);return module

    def test_delta_uses_feature_off_build_not_historical_baseline(self):
        module=self.module()
        result=module.measurement_summary({'A':{'bin_bytes':1000},'B':{'bin_bytes':1016},'C':{'bin_bytes':6000}})
        self.assertEqual(result,{'B-A':16,'C-B':4984,'C-A':5000})

    def test_no_final_delta_for_incomplete_measurement(self):
        module=self.module()
        with self.assertRaises(ValueError):module.measurement_summary({'A':{'bin_bytes':1000}})

if __name__=='__main__':unittest.main()
