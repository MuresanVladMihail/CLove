"""Exercise the same scanner as tools/check.sh, including deliberate failures."""

import io
from contextlib import redirect_stdout
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools"))
from check_game import document, errors
from profile_aurelia import frame_time, percentile95, report


class Gates(unittest.TestCase):
    def test_profile_units(self):
        self.assertEqual(frame_time(32.18), "32.1800 ms (31.1 FPS)")
        self.assertEqual(frame_time(16.6), "16.6000 ms (60.2 FPS)")
        with self.assertRaises(ValueError):
            frame_time(0)
        output = io.StringIO()
        with redirect_stdout(output):
            report([[s, 0.001, 0.00005, 1, 0.002] for s in (0.01, 0.03)])
        self.assertEqual(percentile95([10, 30]), 29)
        self.assertIn("p95 29.0000 ms (34.5 FPS)", output.getvalue())
        self.assertIn("Mean throughput 50.0 FPS", output.getvalue())
        self.assertIn("Frame max 30.0000 ms (33.3 FPS)", output.getvalue())
        self.assertIn("Box3D per frame median 50.0 µs", output.getvalue())

    def test_bad_gameplay_and_mission(self):
        with tempfile.TemporaryDirectory() as tmp:
            game = Path(tmp)
            (game / "scripts").mkdir()
            (game / "motion.fh").write_text("g.speed = 3.75;")
            (game / "scripts/bay.fh").write_text("let spawn = [1,\n 2, -1];")
            (game / "scripts/dock.fh").write_text("love.scene.place(id, 1, 0, 2, yaw, 1);")
            (game / "hud.fh").write_text('label("Station 07"); # speed 4\nlet alphaIndex = 3;')
            issues = list(errors(game))
            self.assertEqual(len(issues), 3, issues)
            self.assertIn("motion.fh:1: magic number 3.75", issues[0])
            self.assertIn("scripts/bay.fh:1: literal position", issues[1])
            self.assertIn("scripts/dock.fh:1: literal position", issues[2])

    def test_invalid_documents(self):
        for text in (
            '{"version":1,"version":1}',
            '{"version":true}',
            '{"version":1,"x":1e999}',
            '{"version":1,"x":NaN}',
            '{"version":2}',
            '{"version":1} trailing',
        ):
            with self.subTest(text=text), self.assertRaises(ValueError):
                document(text)


if __name__ == "__main__":
    unittest.main()
