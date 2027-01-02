"""Regression tests for the CUDA mesh study, without PBS or GPU hardware."""
import json
from pathlib import Path
import runpy
import struct
import tempfile
import unittest
from unittest.mock import patch

MESH = runpy.run_path(str(Path(__file__).with_name("flexo-mesh.py")))
SUITE = MESH["suite"]


class MeshTest(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)

    def test_only_three_independent_relaxations(self):
        cases = MESH["mesh_cases"]()
        self.assertEqual(list(cases), ["mesh4-gpu","mesh2-gpu","mesh1-gpu"])
        self.assertEqual([c["cells"] for c in cases.values()], [200000,1600000,12800000])
        for case in cases.values():
            h = case["nm"]
            model = SUITE["model"](case)
            for s in ("RandomSeed 42", "edmi_boundary 1", "vector {0 0 2e7}",
                      "min_timestep 0", "error_rate 0.1", "stopping_dm_dt 0.1",
                      "cuda_rkf_stages 1", "cuda_sum_outputs 1", "cuda_merge_partials 1",
                      "xrange {0 800e-9}", "yrange {0 800e-9}", "zrange {0 20e-9}",
                      "cellsize {%de-9 %de-9 %de-9}" % (h,h,h),
                      "cellsize {4e-9 4e-9 4e-9}",
                      "cache_grid "+(":mesh" if h == 4 else ":initial"),
                      "Schedule DataTable archive Step 100", "Schedule DataTable archive Done",
                      "Schedule Oxs_TimeDriver:td:Spin archive Done"):
                self.assertIn(s, model)
            self.assertEqual(model.count("backend cuda"), 3)
            for s in ("energy_precision -1","stopping_time","iteration_limit"):
                self.assertNotIn(s, model)
        self.assertIn("total_iteration_limit 500000", SUITE["model"](SUITE["matrix"]()["mesh1-gpu"]))

    def ovf(self, name, n, values):
        folder = self.root/name
        folder.mkdir(exist_ok=True)
        path = folder/"test-Spin-0.omf"
        with path.open("wb") as stream:
            for a in "xyz":
                stream.write(("# %snodes: %d\n# %smin: 0\n# %smax: 1\n" % (a,n,a,a)).encode())
            stream.write(b"# valuedim: 3\n# Begin: Data Binary 8\n")
            stream.write(struct.pack("<d",123456789012345.))
            for v in values:
                stream.write(struct.pack("<3d",v,0.,0.))
        return path

    def test_common_scale_preserves_local_cancellation(self):
        coarse = self.ovf("a",2,[1,-1]*4)
        fine = self.ovf("b",4,[-1,-1,1,1]*16)
        diff = SUITE["mesh_difference"]
        self.assertEqual(diff(coarse,fine,2),(2.,2.))
        self.assertEqual(diff(coarse,fine,2,2),(0.,0.))
        with self.assertRaises(ValueError):
            diff(coarse,fine,2,3)
        self.ovf("b",4,[float("nan")]*64)
        with self.assertRaises(ValueError):
            diff(coarse,fine,2)

    @patch("builtins.print")
    def test_three_pairs_and_initial_state_guard(self, _):
        rows = {}
        for h,n in ((4,1),(2,2),(1,4)):
            name = str(h)
            self.ovf(name,n,[1]*n**3)
            stats = dict.fromkeys(MESH["ENERGIES"],-float(h))
            stats.update(nm=h,mx=1.,my=0.,mz=0.,angle_deg=0.,time_ns=h,
                         initial_mx=0.,initial_my=0.,initial_mz=0.)
            rows[name] = stats
        for a,b in (("4","2"),("2","1"),("4","1")):
            pair = MESH["compare"](self.root,a,b,rows)
            self.assertEqual(pair["total_J_rel_fine"], int(a)/int(b)-1)
            self.assertEqual(pair["rms_dm_on_4nm"],0.)
        rows["1"]["initial_my"] = .01
        with self.assertRaisesRegex(ValueError,"Initial"):
            MESH["compare"](self.root,"2","1",rows)

    def test_reuse_rejects_mixed_revisions_and_changed_inputs(self):
        out, prev = self.root/"out", self.root/"prev"
        for d in (out,prev):
            (d/"a").mkdir(parents=True)
            (d/"revision.txt").write_text(d.name)
            (d/"a/case.mif").write_text(d.name)
        (out/"cases.json").write_text(json.dumps(MESH["mesh_cases"]()))
        with self.assertRaisesRegex(ValueError,"commit"):
            MESH["study"](out,True,prev)
        for status in ("TIMEOUT","NOT_CONVERGED","ERROR","CONVERGED"):
            (prev/"a/result.json").write_text(json.dumps({"status":status}))
            if status == "CONVERGED":
                with self.assertRaisesRegex(ValueError,"MIF"):
                    MESH["reuse"](out,prev,"a",{})
            else:
                self.assertFalse(MESH["reuse"](out,prev,"a",{}))


if __name__ == "__main__":
    unittest.main()
