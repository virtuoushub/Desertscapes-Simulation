"""Exercise interrupted ADR-002 runs without timing the simulator."""

import contextlib
import fcntl
import importlib.util
import io
import json
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

from PIL import Image


spec = importlib.util.spec_from_file_location("runner", Path(__file__).with_name("run-transport-benchmark.py"))
runner = importlib.util.module_from_spec(spec)
spec.loader.exec_module(runner)


class CheckpointTest(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name) / "native"
        self.driver = Path(tmp.name) / "driver"
        self.driver.write_bytes(b"same executable")
        self.calls = []
        self.stop = "1-ordered"
        self.enterContext(patch.multiple(runner, ROUNDS=2, STEPS=(1,) * 4, CELLS=1))
        self.enterContext(contextlib.redirect_stdout(io.StringIO()))

    def produce(self, driver, directory, mode, lock_fd):
        self.calls.append(directory.name)
        if directory.name == self.stop:
            (directory / "partial").touch()
            raise TimeoutError("interrupted")
        self.assertFalse((directory / "partial").exists())
        image = Image.new("L", (256, 256))
        image.paste(255, (0, 0, 128, 128))
        seconds = 1 if mode == "ordered" else 2
        with (directory / "report.csv").open("w") as report:
            for name in runner.SCENARIOS:
                image.save(directory / f"{name}.jpg")
                report.write(f"{name},{seconds},1,0,0,100\n")
        (directory / "initial.bin").write_bytes(bytes(48))
        (directory / "final.bin").write_bytes(bytes(32))
        if mode.startswith("verify-"):
            (directory / "trace.bin").write_bytes(bytes(128))

    def execute(self, resume=False):
        return runner.benchmark(self.driver, self.root, resume, self.produce)

    def interrupt(self):
        with self.assertRaises(TimeoutError):
            self.execute()
        self.calls.clear()

    def test_resume_only_missing_processes_and_rebuild_medians(self):
        self.interrupt()
        self.stop = None
        self.assertEqual(self.execute(True), 0)
        self.assertEqual(self.calls, ["1-ordered", "2-direct", "2-ordered", "2-legacy", "verify-direct", "verify-ordered"])
        self.calls.clear()
        self.assertEqual(self.execute(True), 0)
        self.assertFalse(self.calls)

    def test_incompatible_or_corrupt_evidence_is_not_reused(self):
        self.interrupt()
        with patch.object(runner, "STEPS", (2,) * 4), self.assertRaises(ValueError):
            self.execute(True)
        with patch.object(runner, "machine_id", return_value="other"), self.assertRaises(ValueError):
            self.execute(True)
        self.driver.write_bytes(b"new executable")
        with self.assertRaises(ValueError):
            self.execute(True)
        self.driver.write_bytes(b"same executable")
        report = self.root / "1-direct/report.csv"
        report.write_text(report.read_text().replace(",2,", ",9,"))
        with self.assertRaises(ValueError):
            self.execute(True)
        self.assertFalse(self.calls)

    def test_resume_rejects_concurrent_launch_and_out_of_order_manifest(self):
        self.interrupt()
        with (self.root / ".lock").open("a") as lock:
            fcntl.flock(lock, fcntl.LOCK_EX)
            with self.assertRaises(BlockingIOError):
                self.execute(True)
        manifest = self.root / "checkpoint.json"
        state = json.loads(manifest.read_text())
        del state["runs"]["1-legacy"]
        manifest.write_text(json.dumps(state))
        with self.assertRaisesRegex(ValueError, "prefix"):
            self.execute(True)
        self.assertFalse(self.calls)

    def test_failed_validation_cannot_publish_a_run(self):
        self.stop = None
        produce = self.produce

        def mismatch(*args):
            produce(*args)
            if args[1].name == "1-ordered":
                (args[1] / "final.bin").write_bytes(b"x" * 32)

        with self.assertRaisesRegex(ValueError, "final terrain"):
            runner.benchmark(self.driver, self.root, False, mismatch)
        state = json.loads((self.root / "checkpoint.json").read_text())
        self.assertEqual(list(state["runs"]), ["1-legacy", "1-direct"])


if __name__ == "__main__":
    unittest.main()
