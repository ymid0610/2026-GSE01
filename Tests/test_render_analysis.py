import csv
import importlib.util
from pathlib import Path
import tempfile
import unittest

spec = importlib.util.spec_from_file_location("analysis", Path(__file__).parents[1] / "Tools" / "AnalyzeRenderLog.py")
analysis = importlib.util.module_from_spec(spec)
spec.loader.exec_module(analysis)


class RenderAnalysisTests(unittest.TestCase):
    def test_mode_segments_and_gpu_frame_join(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "test_frames.csv"
            fields = ["frame", "elapsed_ms", *analysis.CONFIG, *analysis.METRICS]
            with path.open("w", newline="", encoding="utf-8") as stream:
                writer = csv.DictWriter(stream, fieldnames=fields)
                writer.writeheader()
                for frame, compact in [(1, 1), (2, 1), (3, 0), (4, 0)]:
                    row = dict.fromkeys(fields, 0)
                    row.update(frame=frame, elapsed_ms=frame * 20, frame_interval_ms=20,
                               compact=compact, draw_total=8 if compact else 12,
                               viewport_width=1280, viewport_height=800)
                    writer.writerow(row)
            path.with_name("test_gpu.csv").write_text("frame,gpu_render_ms\n4,9\n2,5\n", encoding="utf-8")
            path.with_name("test_events.log").write_text("0 frame=0 [level_seed] 123\n", encoding="utf-8")
            report = analysis.analyze(path, 0)
            self.assertIn("Segment 1: compact, seed 123", report)
            self.assertIn("Segment 2: reference, seed 123", report)
            first, second = report.split("## Segment 2:", 1)
            self.assertIn("| gpu_render_ms | 5.000", first)
            self.assertIn("| gpu_render_ms | 9.000", second)
            self.assertIn("**50.00**", report)
            self.assertIn("Insufficient samples", analysis.analyze(path, 5))

    def test_invalid_schema_is_not_silently_interpreted(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "bad.csv"
            path.write_text("frame,FPS\n1,60\n", encoding="utf-8")
            with self.assertRaises(ValueError):
                analysis.analyze(path)

    def test_visibility_reset_separates_measurement_windows(self):
        def row(frame, interval):
            result = dict.fromkeys(analysis.CONFIG, 0)
            result.update(frame=frame, frame_interval_ms=interval)
            return result
        groups = analysis.segments([row(1, -1), row(2, 20), row(3, -1), row(4, 20)], [])
        self.assertEqual([len(rows) for _, rows in groups], [2, 2])


if __name__ == "__main__":
    unittest.main()
