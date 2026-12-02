import importlib.util
import math
from pathlib import Path
import unittest

spec = importlib.util.spec_from_file_location("radio_model", Path(__file__).resolve().parents[1] / "tools/radio_model.py")
model = importlib.util.module_from_spec(spec)
spec.loader.exec_module(model)


class RadioModelTests(unittest.TestCase):
    def test_synthetic_air_round_trip_and_clock_resolution(self):
        result = model.timing_budget(10)
        self.assertAlmostEqual(result["one_way_tof_ns"], 33.3564095198152)
        self.assertAlmostEqual(result["synthetic_reconstructed_m"], 10)
        self.assertAlmostEqual(result["one_way_distance_per_clock_tick_m"], 299792.458)
        self.assertAlmostEqual(result["round_trip_distance_per_clock_tick_m"], 149896.229)
        self.assertIsNone(result["hardware_measured_distance_m"])

    def test_software_timestamps_cannot_be_converted_to_metres(self):
        for kind in ("millis", "micros", "ack_rtt", "rxdone", "unsynchronized", ""):
            with self.assertRaises(ValueError):
                model.synthetic_air_distance(1e6, timestamp_kind=kind)

    def test_lossless_limit_and_conductive_attenuation(self):
        air = model.lossy_medium(433e6, 1, 0)
        water = model.lossy_medium(433e6, 81, 0)
        conductive = model.lossy_medium(433e6, 81, 4)
        self.assertAlmostEqual(air["phase_velocity_m_s"], model.C)
        self.assertAlmostEqual(water["phase_velocity_m_s"], model.C / 9)
        self.assertEqual(water["absorption_db_per_m"], 0)
        self.assertLess(conductive["phase_velocity_m_s"], water["phase_velocity_m_s"])
        self.assertGreater(conductive["absorption_db_per_m"], 100)
        self.assertIsNone(conductive["packet_group_velocity_m_s"])
        self.assertIsNone(conductive["achievable_radio_range_m"])

    def test_nonphysical_inputs_rejected(self):
        for bad in (-1, math.nan, math.inf):
            with self.assertRaises(ValueError): model.timing_budget(bad)
            with self.assertRaises(ValueError): model.lossy_medium(433e6, 81, bad)
        with self.assertRaises(ValueError): model.lossy_medium(0, 81, 4)
        with self.assertRaises(ValueError): model.lossy_medium(433e6, 0, 4)
        with self.assertRaises(ValueError): model.timing_budget(1, 0)
