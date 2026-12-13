"""Regression checks for the image and performance test inputs. No Unreal install required."""
import copy
import csv
from pathlib import Path
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "Tools"))
from check_shore import analyse, samples
from profile import combine, compare, profile
from unreal_log import read_log


class CaptureTests(unittest.TestCase):
    def test_window_and_nearest_rank(self):
        names = ("GPU/OpenWaterSolver", "GPU/OpenWaterSurface", "GPU/SingleLayerWaterDepthPrepass",
                 "GPU/SingleLayerWater", "GPU/LumenReflections", "GPU/NaniteVisBuffer", "GPUTime", "FrameTime")
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / "frames.csv"
            with path.open("w", newline="", encoding="utf-8-sig") as stream:
                writer = csv.writer(stream)
                writer.writerow(names)
                for index in range(339):
                    writer.writerow([index] * len(names))
            with self.assertRaisesRegex(RuntimeError, "Short capture"):
                profile(path, 384)
            with path.open("a", newline="") as stream:
                csv.writer(stream).writerow([339] * len(names))
            summary = profile(path, 384)
            self.assertEqual(summary["sample_frames"], 240)
            self.assertEqual(summary["milliseconds"]["GPUTime"], {"median":219.5,"p95":327})

    def test_matched_runs(self):
        normal = {"settings":{"scene":"Shore","output":[2560,1440]},
                  "milliseconds":{"GPUTime":{"median":4.2,"p95":5.4}}}
        slow = copy.deepcopy(normal)
        slow["milliseconds"]["GPUTime"] = {"median":12,"p95":16}
        series = combine([normal, slow, normal])
        self.assertEqual(series["milliseconds"], normal["milliseconds"])
        self.assertEqual(len(series["per_run_milliseconds"]), 3)
        self.assertEqual(compare(normal, slow)["GPUTime"]["median"], 185.71)
        self.assertEqual(compare(series, series)["GPUTime"]["p95"], 0)
        with self.assertRaisesRegex(ValueError, "aggregated"):
            combine([series, series])
        slow["settings"]["output"][1] = 1080
        with self.assertRaisesRegex(ValueError, "Mixed settings"):
            combine([normal, slow])
        with self.assertRaisesRegex(ValueError, "Mixed settings"):
            compare(normal, slow)
        with self.assertRaisesRegex(ValueError, "passes differ"):
            combine([normal, dict(normal,milliseconds={})])

    def test_shore_history(self):
        events = []
        for index in range(1,111):
            front = 18 if index%25 < 12 else 16
            events.append(f"WaterLab: Swash scheduled={index/5} seconds={index/5} front={front} relativeError=0")
        log = "\n".join(events)
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / "swash.log"
            for encoding in ("utf-8-sig", "utf-16"):
                path.write_bytes(log.encode(encoding))
                rows = samples(read_log(path))
                self.assertEqual(analyse(rows)["cycles"], 4)
        with self.assertRaisesRegex(ValueError, "Invalid probe"):
            samples(log.replace("front=18","front=nan"))
        with self.assertRaisesRegex(ValueError, "unordered"):
            analyse(rows[:5] + rows[10:])


if __name__ == "__main__":
    unittest.main()
