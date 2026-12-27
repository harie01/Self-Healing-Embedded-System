import hashlib, unittest
from challenge_model.model import (Nor, Fram, Journal, Controller, Cut, PowerCut,
    PAGE, SECTOR, provision, Mapping)

class GeometryTests(unittest.TestCase):
    def test_page_boundary(self):
        with self.assertRaises(ValueError): Nor().program(PAGE-2,b"\0"*4)
    def test_nor_zero_to_one_rejected(self):
        n=Nor(); n.program(0,b"\0")
        with self.assertRaises(ValueError): n.program(0,b"\xff")
    def test_erase_alignment(self):
        with self.assertRaises(ValueError): Nor().erase(1)

class CrashTests(unittest.TestCase):
    def test_cold_controller_reconstructs_state(self):
        n,f,m=provision(); self.assertEqual(Controller(n,f).boot(),m)
        self.assertEqual(Controller(n,f).boot(),m)
    def test_all_fram_byte_cuts_keep_old_or_new_quorum(self):
        _,f,old=provision(); new=Mapping(2,3,2,old.sha256)
        for cut_at in range(1,781):
            trial=Fram(bytes(f.data))
            try: Journal(trial).commit(new,Cut(cut_at))
            except PowerCut: pass
            got=Journal(trial).boot()
            self.assertIn(got.generation,(1,2))
            self.assertIn(got.active,(1,3))
    def test_sampled_relocation_cuts_keep_valid_mapping(self):
        cuts=[1,2,4095,4096,4097,5000,8191,8192,8200,9000]
        for at in cuts:
            n,f,old=provision(); c=Controller(n,f); c.boot()
            try: c.relocate(3,Cut(at))
            except PowerCut: pass
            got=Journal(f).boot()
            self.assertIn(got.generation,(1,2))
            if got.generation==2:
                self.assertEqual(hashlib.sha256(n.read(3*SECTOR,SECTOR)).hexdigest(),old.sha256)
            else: self.assertEqual(got.active,old.active)
    def test_two_replica_corruption_fails_closed(self):
        _,f,_=provision(); f.data[0]^=1; f.data[2*256]^=1
        with self.assertRaises(RuntimeError): Journal(f).boot()

if __name__=="__main__": unittest.main(verbosity=2)
