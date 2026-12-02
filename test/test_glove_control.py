import unittest
from tools.glove_control import confirmed

class ControlConfirmationTests(unittest.TestCase):
    def test_calibration_requires_accepted_start_and_finished_state(self):
        ready = "STATUS calibrated=1 collecting=0 cal_failed=0"
        self.assertIsNone(confirmed("calibrate", ready, False))
        self.assertTrue(confirmed("calibrate", ready, True))
        self.assertIsNone(confirmed("calibrate", "STATUS calibrated=1 collecting=1 cal_failed=0", True))

    def test_failed_calibration_is_not_reported_as_success(self):
        self.assertFalse(confirmed("calibrate", "STATUS calibrated=0 collecting=0 cal_failed=1", True))

    def test_alert_state_must_match_device_confirmation(self):
        self.assertTrue(confirmed("alerts off", "STATUS alerts_enabled=0 buzzer=0"))
        self.assertFalse(confirmed("alerts off", "STATUS alerts_enabled=1 buzzer=0"))
        self.assertIsNone(confirmed("alerts off", "HR: -- | SpO2: -- | SOS: OFF"))
        self.assertFalse(confirmed("alerts on", "STATUS alerts_enabled=1 output_locked=1"))
        self.assertTrue(confirmed("alerts on", "STATUS alerts_enabled=1 output_locked=0"))
