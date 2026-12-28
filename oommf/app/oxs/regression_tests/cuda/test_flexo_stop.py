"""Check time and relaxation criteria without requiring CUDA or Boxsi."""

from pathlib import Path
import runpy
import unittest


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
        for iterations in (0, 10):
            result = benchmark_mif(MODEL, "cpu", "cpu", iterations)
            self.assertIn("stopping_dm_dt 0.1", result)
            self.assertNotIn("stopping_time", result)


if __name__ == "__main__":
    unittest.main()
