import hashlib
import unittest

from challenge_model.model import (
    Nor, Fram, Journal, Controller, Cut, PowerCut,
    PAGE, SECTOR, SECTOR_COUNT, provision, Mapping,
)


class GeometryTests(unittest.TestCase):
    def test_page_boundary(self):
        with self.assertRaises(ValueError):
            Nor().program(PAGE - 2, b"\\x00" * 4)

    def test_nor_zero_to_one_rejected(self):
        nor = Nor()
        nor.program(0, b"\\x00")
        with self.assertRaises(ValueError):
            nor.program(0, b"\\xff")

    def test_erase_alignment_and_bounds(self):
        with self.assertRaises(ValueError):
            Nor().erase(1)
        with self.assertRaises(ValueError):
            Nor().erase(2 * 1024 * 1024)

    def test_fram_bounds(self):
        fram = Fram()
        with self.assertRaises(ValueError):
            fram.read(-1, 1)
        with self.assertRaises(ValueError):
            fram.write(fram.SIZE, b"x")

    def test_cut_position_must_be_positive(self):
        with self.assertRaises(ValueError):
            Cut(0)

    def test_destination_range(self):
        nor, fram, _ = provision()
        controller = Controller(nor, fram)
        controller.boot()
        with self.assertRaises(ValueError):
            controller.relocate(SECTOR_COUNT)


class JournalTests(unittest.TestCase):
    def test_cold_controller_reconstructs_persistent_state(self):
        nor, fram, mapping = provision()
        self.assertEqual(Controller(nor, fram).boot(), mapping)
        self.assertEqual(Controller(nor, fram).boot(), mapping)

    def test_all_fram_byte_cuts_preserve_old_or_new_quorum(self):
        _, fram, old = provision()
        new = Mapping(2, 3, 2, old.sha256)
        for cut_at in range(1, 781):
            trial = Fram(bytes(fram.data))
            try:
                Journal(trial).commit(new, Cut(cut_at))
            except PowerCut:
                pass
            recovered = Journal(trial).boot()
            self.assertIn(recovered.generation, (1, 2))
            self.assertIn(recovered.active, (1, 3))

    def test_two_replica_corruption_fails_closed(self):
        _, fram, _ = provision()
        fram.data[0] ^= 1
        fram.data[2 * 256] ^= 1
        with self.assertRaises(RuntimeError):
            Journal(fram).boot()

    def test_mapping_rejects_out_of_range_and_bad_digest(self):
        digest = hashlib.sha256(b"x").hexdigest()
        with self.assertRaises(ValueError):
            Journal(Fram()).commit(Mapping(1, SECTOR_COUNT, 2, digest))
        with self.assertRaises(ValueError):
            Journal(Fram()).commit(Mapping(1, 1, 2, "not-a-digest"))

    def test_generation_must_advance_one(self):
        _, fram, old = provision()
        with self.assertRaises(ValueError):
            Journal(fram).commit(Mapping(3, 3, 2, old.sha256))


class RelocationTests(unittest.TestCase):
    def test_verified_relocation_and_cold_boot(self):
        nor, fram, old = provision()
        controller = Controller(nor, fram)
        controller.boot()
        updated = controller.relocate(3)
        self.assertEqual(updated.generation, old.generation + 1)
        self.assertEqual(Controller(nor, fram).boot(), updated)

    def test_sampled_nor_and_fram_power_cuts_keep_committed_mapping_safe(self):
        cuts = [1, 2, 4095, 4096, 4097, 5000, 8191, 8192, 8200, 9000]
        for cut_at in cuts:
            nor, fram, old = provision()
            controller = Controller(nor, fram)
            controller.boot()
            try:
                controller.relocate(3, Cut(cut_at))
            except PowerCut:
                pass
            recovered = Journal(fram).boot()
            self.assertIn(recovered.generation, (old.generation, old.generation + 1))
            if recovered.generation == old.generation + 1:
                self.assertEqual(
                    hashlib.sha256(nor.read(3 * SECTOR, SECTOR)).hexdigest(),
                    old.sha256,
                )
            else:
                self.assertEqual(recovered.active, old.active)


if __name__ == "__main__":
    unittest.main(verbosity=2)
