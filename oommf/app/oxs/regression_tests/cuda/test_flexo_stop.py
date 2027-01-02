"""Check time and relaxation criteria without requiring CUDA or Boxsi."""

from pathlib import Path
import runpy
import unittest
from unittest.mock import patch

import benchmark_common


HERE = Path(__file__).resolve().parent
benchmark_mif = runpy.run_path(str(HERE / "benchmark-flexo.py"))["benchmark_mif"]
MODEL = (HERE / "flexo-adaptive.mif").read_text(encoding="utf-8")


class FlexoStoppingTest(unittest.TestCase):
    def test_fixed_time(self):
        for backend in ("cpu", "cuda"):
            with self.subTest(backend=backend):
                result = benchmark_mif(MODEL, backend, backend, 0,
                                       flexo=backend, stop_time=125e-9)
                options = result.split()
                self.assertEqual(options.count("stopping_dm_dt"), 1)
                self.assertEqual(options[options.index("stopping_dm_dt")+1], "0")
                self.assertEqual(float(options[options.index("stopping_time")+1]), 125e-9)
                self.assertIn("min_timestep 0", result)
                self.assertIn("error_rate 0.1", result)

    def test_relaxation(self):
        for backend in ("cpu", "cuda"):
            for iterations in (0, 10):
                result = benchmark_mif(MODEL, backend, backend, iterations, flexo=backend)
                self.assertIn("stopping_dm_dt 0.1", result)
                self.assertIn("edmi_boundary 1", result)
                self.assertIn("min_timestep 0", result)
                self.assertIn("error_rate 0.1", result)
                self.assertNotIn("energy_precision -1", result)
                self.assertNotIn("stopping_time", result)
                if not iterations:
                    self.assertNotIn("total_iteration_limit", result)
                self.assertEqual(result.count("Schedule DataTable archive Done"), 1)
                self.assertNotIn("Schedule DataTable archive Step", result)

    @patch("benchmark_common.field_difference", return_value=(0., 0., 1., ""))
    def test_independent_relaxation_times(self, field_difference):
        cpu = {"Total energy": 1., "Oxs_Demag::Energy": 1., "Energy": 1.,
               "Max Spin Ang": 1., "Simulation time": 21e-9, "mx": 1., "my": 0., "mz": 0.}
        gpu = {**cpu, "Simulation time": 22e-9}
        pair = ((2., cpu, "cpu"), (1., gpu, "cuda"))
        with patch("builtins.print"):
            benchmark_common.compare(*pair, driver="", evolver="", exchange="", compare_time=False)
            with self.assertRaises(RuntimeError):
                benchmark_common.compare(*pair, driver="", evolver="", exchange="")
            gpu["mx"] = 0.5
            with self.assertRaises(RuntimeError):
                benchmark_common.compare(*pair, driver="", evolver="", exchange="", compare_time=False)


if __name__ == "__main__":
    unittest.main()
