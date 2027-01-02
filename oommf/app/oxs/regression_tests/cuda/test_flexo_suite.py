"""Exercise the PBS suite without submitting jobs or requiring CUDA."""

from contextlib import redirect_stdout
import csv
import io
import json
from itertools import product
from pathlib import Path
import runpy
import struct
import tempfile
import unittest
from unittest.mock import patch

SUITE = runpy.run_path(str(Path(__file__).with_name("flexo-suite.py")))


class SuiteTest(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.out = Path(tmp.name)
        self.cases = SUITE["matrix"](True)
        (self.out/"cases.json").write_text(json.dumps(self.cases))

    def test_flexo_snapshot(self):
        live, fixed = self.out/"live", self.out/"snapshot"
        module = Path("app/oxs/local/flexomeenergy")
        for root in (live, fixed):
            (root/module).mkdir(parents=True)
            (root/SUITE["TESTS"]).mkdir(parents=True)
            (root/module/"flexomeenergy-cell.h").write_bytes(b"old")
            (root/SUITE["TESTS"]/"flexo-gradient.cpp").write_bytes(b"test")
        (live/module/"flexomeenergy-cell.h").write_bytes(b"updated")
        (live/module/"flexomeenergy.obj").write_bytes(b"object")
        include = SUITE["include_flexo_sources"]
        with patch.dict(include.__globals__, ROOT=live):
            changes = include(fixed)
            self.assertEqual(len(changes), 1)
            self.assertIn("flexomeenergy-cell.h", changes[0])
            self.assertEqual((fixed/module/"flexomeenergy-cell.h").read_bytes(), b"updated")
            self.assertFalse((fixed/module/"flexomeenergy.obj").exists())
            self.assertEqual(include(fixed), [])

    def test_matrix(self):
        self.assertEqual(len(self.cases), 31)
        self.assertEqual(len(SUITE["matrix"]()), 29)
        self.assertEqual({c["version"] for c in self.cases.values()}, {"fixed"})
        factors = {(c["floor"], c["rate"]) for c in self.cases.values()
                   if c["backend"] == "cpu" and c["rate"] != "0.01"}
        self.assertEqual(factors, set(product(("0", "1e-12"), ("0.1", "1"))))
        for c in self.cases.values():
            with self.subTest(case=c["name"]):
                mif = SUITE["model"](c)
                self.assertIn("stopping_dm_dt 0.1", mif)
                self.assertNotIn("stopping_time", mif)
                self.assertIn("min_timestep "+c["floor"]+"\n", mif)
                self.assertIn("error_rate "+c["rate"]+"\n", mif)
                self.assertIn("vector {0 0 "+c["field"]+"}", mif)
                self.assertIn("RandomSeed "+str(c["seed"])+"\n", mif)
                if c["name"].startswith("mesh"):
                    self.assertIn("cache_grid "+(":mesh" if c["nm"] == 4 else ":initial"), mif)
                else:
                    self.assertNotIn("cache_grid", mif)
                expected = {"cpu": 0, "resident": 3, "terms": 3}.get(c["backend"], 1)
                self.assertEqual(mif.count("backend cuda"), expected)
                self.assertEqual("cuda_rkf_stages 1" in mif, c["backend"] == "resident")
                if c["kind"] == "backend":
                    ref = self.cases[c["reference"]]
                    for key in ("nm", "version", "seed", "rate", "floor", "field"):
                        self.assertEqual(ref[key], c[key])

    def test_queue(self):
        ids = ["%d.host" % i for i in range(33)]
        with patch("subprocess.check_output", side_effect=ids) as qsub, redirect_stdout(io.StringIO()):
            SUITE["submit"](self.out)
            SUITE["submit"](self.out)
        self.assertEqual(qsub.call_count, 33)
        for i, call in enumerate(qsub.call_args_list):
            cmd = call[0][0]
            self.assertEqual(cmd[0], "qsub")
            if i:
                self.assertIn("depend=afterany:"+ids[i-1], cmd)
            else:
                self.assertIn("CASE=build", cmd)
        self.assertIn("CASE=report", cmd)

    def test_old_run_not_submitted(self):
        self.cases["legacy-gpu"] = {"version": "legacy"}
        (self.out/"cases.json").write_text(json.dumps(self.cases))
        with patch("subprocess.check_output") as qsub:
            with self.assertRaisesRegex(RuntimeError, "new directory"):
                SUITE["submit"](self.out)
            qsub.assert_not_called()

    @patch("builtins.print")
    def test_single_build(self, _):
        root = self.out/"fixed"/"oommf"
        root.mkdir(parents=True)
        with patch("subprocess.run") as run:
            SUITE["build"](self.out)
        builds = [call[1]["cwd"] for call in run.call_args_list if "pimake" in call[0][0]]
        self.assertEqual(builds, [root])
        self.assertTrue((self.out/"fixed"/"ready").is_file())

    @patch("builtins.print")
    def test_unfinished(self, _):
        for name in ("base-cpu", "base-gpu"):
            d = self.out/name
            d.mkdir()
            (d/"result.json").write_text(json.dumps({"status":"NOT_CONVERGED"}))
        self.assertFalse(SUITE["report"](self.out))
        with (self.out/"comparisons.csv").open() as results:
            self.assertTrue(all(c["status"] == "SKIPPED" for c in csv.DictReader(results)))

    @patch("builtins.print")
    def test_limit_is_not_convergence(self, _):
        (self.out/"fixed").mkdir()
        (self.out/"fixed"/"ready").touch()
        d = self.out/"base-cpu"
        d.mkdir()
        (d/"m-Spin-0.omf").write_bytes(b"test")
        run = SUITE["run_case"]
        with patch.dict(run.__globals__, metrics=lambda d: {"rate_deg_ns":0.101}), \
                patch("subprocess.run") as proc:
            proc.return_value.returncode = 0
            self.assertFalse(run(self.out, "base-cpu"))
        self.assertEqual(json.loads((d/"result.json").read_text())["status"], "NOT_CONVERGED")

    def test_mesh_average(self):
        def ovf(n, values):
            path = self.out/str(n)
            with path.open("wb") as handle:
                for a in "xyz":
                    handle.write(("# %snodes: %d\n# %smin: 0\n# %smax: 1\n" % (a,n,a,a)).encode())
                handle.write(b"# valuedim: 3\n# Begin: Data Binary 8\n")
                handle.write(struct.pack("<d", 123456789012345.))
                for x in values:
                    handle.write(struct.pack("<3d", x, 0., 0.))
            return path
        coarse = ovf(2, [1,-1]*4)
        fine = ovf(4, [1,1,-1,-1]*16)
        self.assertEqual(SUITE["mesh_difference"](coarse, fine, 2), (0.,0.))
        fine = ovf(4, [1,-1]*32)
        self.assertEqual(SUITE["mesh_difference"](coarse, fine, 2), (1.,1.))


if __name__ == "__main__":
    unittest.main()
