"""Runner contract tests; no C++ compiler, ROM or GPU required."""

import contextlib
import io
import json
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

import run_remaster_tests as runner


class RunnerTests(unittest.TestCase):
    def test_incremental_build_reuses_but_rebuilds_changed_inputs(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            header = root / "header with spaces.h"
            header.write_text("first")
            slot = root / "cache"
            compiles = []

            def compile_command(command, log, timeout, env):
                compiles.append(command)
                Path(command[-1]).write_bytes(b"executable")
                Path(command[command.index("-MF") + 1]).write_text(
                    "test: " + str(header).replace(" ", "\\ ") + "\n")
                log.write_text("compiled\n")
                return {"status": "passed", "seconds": 1, "returncode": 0}

            def build(identity=None, rebuild=False):
                directory = root / f"run-{len(list(root.glob('run-*')))}"
                directory.mkdir()
                binary = directory / "test"
                with patch.object(runner, "command_to_log", side_effect=compile_command):
                    result = runner.incremental_compile(
                        ["c++", "source.cpp", "-o", str(binary)], binary, directory, slot,
                        identity or {"flags": "O0"}, 10, {}, rebuild)
                self.assertTrue(binary.is_file())
                return result

            self.assertFalse(build()["cache_hit"])
            self.assertTrue(build()["cache_hit"])
            header.write_text("second")
            self.assertFalse(build()["cache_hit"])
            self.assertFalse(build({"flags": "O2"})["cache_hit"])
            self.assertTrue(build({"flags": "O2"})["cache_hit"])
            self.assertFalse(build({"flags": "O2"}, rebuild=True)["cache_hit"])
            (slot / "test").write_bytes(b"corrupt executable")
            self.assertFalse(build({"flags": "O2"})["cache_hit"])
            (slot / "manifest.json").write_text("not json")
            self.assertFalse(build({"flags": "O2"})["cache_hit"])
            self.assertEqual(len(compiles), 6)

    def test_dependency_file_continuations_and_missing_headers(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            first, second = root / "one.h", root / "two.h"
            first.write_text("one")
            second.write_text("two")
            depfile = root / "test.d"
            depfile.write_text(f"test: {first} \\\n {second}\n")
            self.assertEqual(set(runner.dependency_snapshot(depfile)),
                             {str(first), str(second)})
            second.unlink()
            with self.assertRaises(OSError):
                runner.dependency_snapshot(depfile)

    def test_failed_rebuild_invalidates_old_executable(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            slot = root / "cache"
            slot.mkdir()
            (slot / "test").write_bytes(b"stale")
            (slot / "manifest.json").write_text("{}")
            directory = root / "run"
            directory.mkdir()
            binary = directory / "test"
            with patch.object(runner, "command_to_log", return_value={"status": "failed"}):
                result = runner.incremental_compile(
                    ["c++", "source.cpp", "-o", str(binary)], binary, directory, slot,
                    {}, 10, {}, rebuild=True)
            self.assertEqual(result["status"], "failed")
            self.assertFalse(binary.exists())
            self.assertFalse((slot / "manifest.json").exists())

    def test_headers_changed_during_compilation_are_not_cached(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            header = root / "changed.h"
            header.write_text("before")
            directory, slot = root / "run", root / "cache"
            directory.mkdir()
            binary = directory / "test"

            def compile_command(command, log, timeout, env):
                header.write_text("during compilation")
                Path(command[command.index("-MF") + 1]).write_text(f"test: {header}\n")
                binary.write_bytes(b"binary")
                return {"status": "passed"}

            with patch.object(runner, "command_to_log", side_effect=compile_command):
                result = runner.incremental_compile(
                    ["c++", "source.cpp", "-o", str(binary)], binary, directory, slot, {}, 10, {})
            self.assertIn("changed during compilation", result["cache_note"])
            self.assertFalse((slot / "manifest.json").exists())

    def test_timing_summary_includes_failures_and_overhead(self):
        report = {"seconds": 20, "tests": [
            {"name": "slow", "kind": "portable", "status": "run_failed",
             "compile": {"seconds": 3}, "run": {"seconds": 8}},
            {"name": "compile_failure", "kind": "metal", "status": "compile_failed",
             "compile": {"seconds": 4}},
            {"name": "setup_failure", "kind": "portable", "status": "error"}]}
        summary = runner.timing_summary(report)
        self.assertEqual(summary["compile_seconds"], 7)
        self.assertEqual(summary["run_seconds"], 8)
        self.assertEqual(summary["overhead_seconds"], 5)
        self.assertEqual(summary["groups"]["portable"]["tests"], 2)
        self.assertEqual([t["name"] for t in summary["slowest"]],
                         ["slow", "compile_failure", "setup_failure"])
        self.assertIsNone(runner.timing_summary({})["overhead_seconds"])

    def test_existing_timings_do_not_execute_or_rewrite_report(self):
        with tempfile.TemporaryDirectory() as temporary:
            path = Path(temporary) / "results.json"
            original = json.dumps({"status": "failed", "tests": [], "seconds": 1})
            path.write_text(original)
            output = io.StringIO()
            with patch.object(runner, "command_to_log") as command, \
                    contextlib.redirect_stdout(output):
                self.assertEqual(runner.main(["--timings", str(path)]), 0)
            command.assert_not_called()
            self.assertEqual(path.read_text(), original)
            self.assertIn("failed:", output.getvalue())
            self.assertIn("overhead: 1.00s", output.getvalue())

    def test_partial_timing_report_is_labeled(self):
        output = io.StringIO()
        with contextlib.redirect_stdout(output):
            runner.print_timings({"status": "running", "tests": []})
        self.assertIn("Partial report", output.getvalue())

    def test_timing_top_limit(self):
        tests = [{"name": str(i), "status": "passed", "compile": {"seconds": i}}
                 for i in range(3)]
        output = io.StringIO()
        with contextlib.redirect_stdout(output):
            runner.print_timings({"tests": tests}, top=1)
        self.assertIn("Slowest 1 tests", output.getvalue())
        self.assertEqual(output.getvalue().count("passed"), 1)
        with contextlib.redirect_stderr(io.StringIO()), self.assertRaises(SystemExit) as error:
            runner.main(["--top", "0", "--list"])
        self.assertEqual(error.exception.code, 2)

    def test_corner_parity_is_optimized_without_disabling_checks(self):
        args = runner.argparse.Namespace(suite="full", legacy_smoke=False, metal=False)
        specs = runner.test_specs(args)
        corner = next(s for s in specs if s["name"] == "dungeon_corner_candidate_parity")
        flags = runner.BASE_FLAGS + corner["flags"]
        self.assertEqual([f for f in flags if f.startswith("-O")][-1], "-O2")
        self.assertIn("-UNDEBUG", flags)
        self.assertNotIn("-DNDEBUG", flags)
        self.assertEqual(corner["source"], "remaster/tests/dungeon_corner_candidate_parity_test.cpp")
        self.assertEqual(corner["arguments"], [])
        # The exception is local: ordinary portable tests still use debug/O0.
        for spec in specs:
            if spec["name"].startswith("dungeon_small_stack_") or spec is corner:
                continue
            self.assertFalse(any(f.startswith("-O") for f in spec["flags"]), spec["name"])

    def test_selection_and_list_are_side_effect_free(self):
        with patch.object(runner, "command_to_log") as command:
            output = io.StringIO()
            with contextlib.redirect_stdout(output):
                self.assertEqual(runner.main(["--list", "--suite", "full", "--metal"]), 0)
            expected = len(runner.test_specs(runner.argparse.Namespace(suite="full", legacy_smoke=False, metal=True)))
            self.assertIn(f"{expected} selected; no tests executed", output.getvalue())
            self.assertIn("remaster/tests/dungeon_transition_attributes_test.cpp", output.getvalue())
            self.assertIn("dungeon_oriented_obstacle", output.getvalue())
            self.assertIn("dungeon_floor_continuity", output.getvalue())
            self.assertIn("dungeon_frame_recognition", output.getvalue())
            self.assertIn("sprite_obstacle", output.getvalue())
            self.assertIn("obstacle_group_editor", output.getvalue())
            self.assertIn("dungeon_small_stack_optimized", output.getvalue())
            self.assertNotIn("legacy_remaster_smoke", output.getvalue())
            command.assert_not_called()

    def exercise(self, failure=None, metal=False, changing=False):
        calls = []
        specs = [dict(name=n, source="synthetic.cpp", kind="metal" if metal else "portable",
                      flags=[], arguments=[], description="runner contract") for n in ("one", "two")]

        def command(cmd, log, timeout, env):
            calls.append(cmd)
            log.write_text("all output retained\n")
            status = "passed"
            if "-o" in cmd:
                if failure == "compile" and cmd[-1].endswith("one/test"):
                    status = "failed"
                else:
                    Path(cmd[-1]).write_bytes(b"binary")
            elif cmd[0].endswith("one/test") and failure == "run":
                status = "failed"
            return dict(command=cmd, status=status, returncode=0 if status == "passed" else 1)

        with tempfile.TemporaryDirectory() as temporary:
            args = ["--output", temporary, "--sanitize"] + (["--metal"] if metal else [])
            fingerprints = [{"sha256": "initial"}] * 20
            if changing:
                fingerprints[3] = {"sha256": "changed"}
            with patch.object(runner, "test_specs", return_value=specs), \
                    patch.object(runner, "source_snapshot", side_effect=fingerprints), \
                    patch.object(runner, "command_to_log", side_effect=command), \
                    patch.object(runner, "git_text", return_value="dirty"), \
                    patch.object(runner.shutil, "which", return_value=None), \
                    patch.object(runner.sys, "platform", "linux" if metal else "darwin"), \
                    contextlib.redirect_stdout(io.StringIO()):
                code = runner.main(args)
            results = list(Path(temporary).glob("*/results.json"))
            self.assertEqual(len(results), 1)
            report = json.loads(results[0].read_text())
        return code, report, calls

    def test_pass_and_sanitizer_flags(self):
        code, report, calls = self.exercise()
        self.assertEqual(code, 0)
        self.assertEqual(report["counts"]["passed"], 2)
        compile_command = calls[1]
        self.assertIn("-UNDEBUG", compile_command)
        self.assertIn("-fsanitize=address,undefined", compile_command)
        self.assertIn("-fno-sanitize-recover=all", compile_command)
        self.assertEqual(report["timing_summary"]["groups"]["portable"]["tests"], 2)

    def test_compile_failure_continues_without_running_stale_binary(self):
        code, report, calls = self.exercise(failure="compile")
        self.assertEqual(code, 1)
        self.assertEqual([t["status"] for t in report["tests"]], ["compile_failed", "passed"])
        self.assertFalse(any(c[0].endswith("one/test") for c in calls))

    def test_runtime_failure_is_not_a_pass_and_later_test_runs(self):
        code, report, _ = self.exercise(failure="run")
        self.assertEqual(code, 1)
        self.assertEqual(report["counts"], dict(selected=2, executed=2, passed=1, failed=1, not_executed=0))

    def test_metal_unavailable_fails_not_skips(self):
        code, report, calls = self.exercise(metal=True)
        self.assertEqual(code, 1)
        self.assertEqual(report["counts"]["passed"], 0)
        self.assertIn("requires macOS", report["tests"][0]["error"])
        self.assertEqual(len(calls), 1)  # compiler identification only

    def test_source_mutation_invalidates_gate(self):
        code, report, _ = self.exercise(changing=True)
        self.assertEqual(code, 1)
        self.assertEqual(report["tests"][0]["status"], "inputs_changed")


if __name__ == "__main__":
    unittest.main()
