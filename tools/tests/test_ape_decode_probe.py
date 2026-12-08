import struct
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'ape_probe'))
import ape_decode_probe as probe


def seal(data):
    struct.pack_into('<I', data, 1020, probe.checksum(data[:-4]))
    return bytes(data)


def report():
    data = bytearray(1024)
    struct.pack_into('<8I', data, 0, probe.MAGIC, 1, 2, 200, 200, 16, 16, 42000)
    for index, item in enumerate(probe.expectations()):
        status = 4 if item['cancel'] else 3 if index == 12 else 2
        config = item['compression'] | (item['bits'] << 16) | (item['channels'] << 24)
        normal = status == 2
        struct.pack_into('<13I', data, 32 + index * 52, status, config, item['rate'],
                         item['samples'] if normal else 0, item['hash'] if normal else 2166136261,
                         100 if normal else 0, 1000, 100 if item['cancel'] else 0,
                         0 if item['compression'] == 1000 else 10,
                         20 if item['name'].startswith('interim_') else 0,
                         (2 if item['name'].startswith('interim_') else 1) if normal else 0, 0, 0)
    return seal(data)


class DecodeReportTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.valid = report()

    def change(self, case, field, value):
        data = bytearray(self.valid)
        struct.pack_into('<I', data, 32 + case * 52 + probe.FIELDS.index(field) * 4, value)
        return probe.parse(seal(data))

    def test_complete_reference_pcm_and_operations_are_accepted(self):
        self.assertTrue(probe.parse(self.valid)['hardware_verified'])

    def test_torn_write_and_short_report_are_rejected(self):
        data = bytearray(self.valid)
        data[100] ^= 1
        for damaged in (data, self.valid[:-1]):
            with self.assertRaises(ValueError):
                probe.parse(damaged)

    def test_running_checkpoint_is_not_hardware_evidence(self):
        data = bytearray(self.valid)
        struct.pack_into('<I', data, 8, 1)
        with self.assertRaises(ValueError):
            probe.parse(seal(data))

    def test_wrong_pcm_and_unsafe_shutdown_are_rejected(self):
        for field, value in (('hash', 0), ('samples', 1), ('stop_result', 2), ('backend_result', 4)):
            self.assertFalse(self.change(4, field, value)['hardware_verified'])

    def test_corrupt_input_cannot_publish_pcm(self):
        self.assertFalse(self.change(12, 'samples', 1)['hardware_verified'])

    def test_cancellation_must_interrupt_work_and_finish_promptly(self):
        self.assertFalse(self.change(13, 'hifi_jobs', 0)['hardware_verified'])
        self.assertFalse(self.change(14, 'interim_polls', 0)['hardware_verified'])
        self.assertFalse(self.change(14, 'cancel_us', 250001)['hardware_verified'])

    def test_crc_mode_and_first_output_are_measured(self):
        self.assertFalse(self.change(7, 'mode_mask', 1)['hardware_verified'])
        self.assertFalse(self.change(7, 'first_us', 0)['hardware_verified'])


if __name__ == '__main__':
    unittest.main()
