import unittest
from tools.check_sensor import Baseline, Frames, describe

class SensorCheckTests(unittest.TestCase):
    def test_split_serial_lines_preserve_unavailable_and_readings(self):
        f = Frames()
        self.assertEqual(f.feed(b"HR: -- | SpO"), [])
        lines = f.feed(b"2: -- | SOS: OFF\r\nHR: 72 bpm | SpO2: 99.0% | SOS: OFF\r\n")
        b = Baseline()
        self.assertTrue(all(b.accept(line) for line in lines))
        self.assertEqual(b.hr, [None, 72])
        self.assertEqual(b.spo2, [None, 99])

    def test_raw_rate_handles_timestamp_rollover_without_changing_samples(self):
        b = Baseline()
        for t, ir in [(0xfffffff0, 60000), (24, 60100), (64, 59900)]:
            b.accept(f"RAW fetched_ms=100 approximate_sample_ms={t} red=59000 ir={ir}")
        self.assertEqual(b.approximate_rate(), 25)
        self.assertEqual(b.ir_range, (59900, 60100))
        self.assertEqual(b.max_ir_step, 200)

    def test_summary_keeps_outliers_and_does_not_fill_missing_values(self):
        stats = describe([None, 70, 140, 70], 70)
        self.assertEqual(stats["unavailable"], 1)
        self.assertEqual((stats["low"], stats["high"]), (70, 140))
        self.assertAlmostEqual(stats["mean_abs_difference"], 70 / 3)
        self.assertNotIn("median", describe([None]))

    def test_synthetic_output_is_rejected(self):
        with self.assertRaises(ValueError):
            Baseline().accept("[SYNTHETIC] HR: -- | SpO2: 97.0% | SOS: ON (low oxygen)")

    def test_quality_summary_preserves_rejected_library_candidates(self):
        b = Baseline()
        b.accept("HR_QUALITY candidate_bpm=130 library_valid=1 accepted=0 correlation=0.990 period_samples=23.10 rms=400.0")
        b.accept("HR_QUALITY candidate_bpm=65 library_valid=1 accepted=1 correlation=0.990 period_samples=23.10 rms=400.0")
        b.accept("HR_QUALITY candidate_bpm=-999 library_valid=0 accepted=0 correlation=0.000 period_samples=0.00 rms=0.0")
        self.assertEqual(b.candidates, [130, 65])
        self.assertEqual(b.accepted_candidates, [65])
        self.assertEqual(b.quality_rows[0]["reason"], "unreported")

    def test_reported_reason_is_preserved_instead_of_inferred_from_rounded_scores(self):
        b = Baseline()
        b.accept("HR_QUALITY candidate_bpm=65 library_valid=1 accepted=0 correlation=0.000 period_samples=0.00 rms=20.0 reason=weak_signal")
        self.assertEqual(b.quality_rows[0]["reason"], "weak_signal")
        self.assertFalse(b.quality_rows[0]["accepted"])
