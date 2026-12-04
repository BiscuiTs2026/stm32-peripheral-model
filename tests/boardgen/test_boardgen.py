"""CLI tests for deterministic output and board schema diagnostics."""
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[2]
INPUT = Path("platform/stm32f103/board.json")
OUTPUTS = [
    INPUT.with_name("board_f103c8_ids.h"), INPUT.with_name("board_f103c8.c"),
    Path("tools/BOARDGEN.lock"),
]
MOCK = Path("tests/host/pm_port_mock.h")


class BoardgenTest(unittest.TestCase):
    def setUp(self):
        scratch = tempfile.TemporaryDirectory()
        self.addCleanup(scratch.cleanup)
        self.root = Path(scratch.name)
        for file in (INPUT, MOCK):
            (self.root / file).parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(ROOT / file, self.root / file)
        self.data = json.loads((self.root / INPUT).read_text(encoding="utf-8"))

    def cli(self, *args, status=0):
        result = subprocess.run([sys.executable, str(ROOT / "tools/boardgen.py"), *args],
                                cwd=self.root, capture_output=True, check=False)
        self.assertEqual(result.returncode, status, result.stderr.decode("utf-8"))
        return result

    def save(self):
        (self.root / INPUT).write_text(json.dumps(self.data, ensure_ascii=False), encoding="utf-8")

    def test_deterministic_and_check(self):
        first = self.cli("--report").stdout
        self.assertEqual(first, self.cli("--report").stdout)
        self.assertIn(b"SHARED_PIN A9", first)
        self.assertIn(b"NSS_HARD unavailable", first)
        self.assertIn(b"TIM2 shared period", first)
        self.assertFalse(any((self.root / path).exists() for path in OUTPUTS))
        self.cli("--write")
        previous = {path: (self.root / path).read_bytes() for path in OUTPUTS}
        # BOM and formatting change raw input bytes while preserving canonical data.
        (self.root / INPUT).write_text(json.dumps(self.data, sort_keys=True, indent=1),
                                       encoding="utf-8-sig")
        self.cli("--check")
        self.cli("--write")
        self.assertEqual(previous, {path: (self.root / path).read_bytes() for path in OUTPUTS})

    def test_drift_and_missing_files(self):
        self.cli("--check", status=3)
        self.cli("--write")
        output = self.root / OUTPUTS[0]
        previous = output.read_bytes()
        output.write_bytes(previous.replace(b"\n", b"\r\n"))
        self.assertIn(b"line 1", self.cli("--check", status=2).stderr)
        output.unlink()
        self.assertIn(b"missing output", self.cli("--check", status=2).stderr)
        self.cli("--write")
        extra = output.with_name("board_orphan.h")
        extra.write_bytes(previous)
        self.assertIn(b"unexpected generated output", self.cli("--check", status=2).stderr)
        extra.unlink()
        self.data["board"]["display_name"] = "Changed"
        self.save()
        self.assertIn(b"input-sha256 changed", self.cli("--check", status=2).stderr)
        self.assertEqual(output.read_bytes(), previous)

    def test_collects_validation_errors(self):
        families = self.data["families"]
        gpio = families["gpio"]["entries"]
        gpio[1]["id"] = gpio[0]["id"]
        del gpio[1]["reserved"]
        del families["uart"]["entries"][2]
        del families["uart"]["entries"][1]["pins"][1]["external_pull"]
        families["encoder"]["entries"][0]["irqn"] = "bad();"
        self.save()
        errors = self.cli("--report", status=1).stderr
        for rule in (b"V04", b"V09", b"V11", b"V23", b"V26"):
            self.assertIn(rule, errors)

    def test_rejects_ambiguous_json(self):
        for source, expected in (('{"schema": 1, "schema": 2}', b"V10"),
                                 ('{"id": 1.0}', b"V03"), ('{"id": NaN}', b"V03")):
            with self.subTest(source=source):
                (self.root / INPUT).write_text(source, encoding="utf-8")
                self.assertIn(expected, self.cli("--report", status=1).stderr)
        self.cli("--report", "--write", status=3)

    def test_unknown_pins_are_reportable_only(self):
        uart = self.data["families"]["uart"]["entries"][0]
        uart["pins"] = None
        self.save()
        self.assertIn(b"UNKNOWN_OCCUPANCY", self.cli("--report").stdout)
        self.assertIn(b"V25", self.cli("--write", status=1).stderr)
        self.assertFalse(any((self.root / path).exists() for path in OUTPUTS))

    def test_conflicting_resources(self):
        families = self.data["families"]
        spi = families["spi"]["entries"]
        spi[0]["nss"] = "hard"
        spi[1]["dma"]["rx"] = spi[0]["dma"]["rx"]
        families["gpio"]["entries"][1]["pins"][0]["pin"] = 6
        families["timer"]["entries"][0]["usage"] = "counter"
        self.save()
        errors = self.cli("--write", status=1).stderr
        for rule in (b"V18", b"V19", b"V21", b"V22"):
            self.assertIn(rule, errors)

    def test_editing_uart_pins_regenerates_the_table(self):
        self.cli("--write")
        sku = self.data["families"]["uart"]["entries"][1]
        sku["pins"][0].update(port="D", pin=5)
        sku["pins"][1].update(port="D", pin=6)
        self.save()
        self.cli("--check", status=2)
        self.cli("--write")
        self.cli("--check")
        table = (self.root / OUTPUTS[1]).read_text(encoding="utf-8")
        self.assertIn("[BOARD_UART_DEBUG] = { GPIOD, GPIO_PIN_5, GPIOD, GPIO_PIN_6 },", table)
        self.assertIn("BOARD_UART_DEBUG = 1", (self.root / OUTPUTS[0]).read_text(encoding="utf-8"))

    def test_host_bound_and_custom_output(self):
        mock = self.root / MOCK
        mock.write_bytes(mock.read_bytes().replace(b"MOCK_GPIO_COUNT 5u", b"MOCK_GPIO_COUNT 4u"))
        self.assertIn(b"V24", self.cli("--report", status=1).stderr)
        shutil.copyfile(ROOT / MOCK, mock)
        args = ("--out-dir", "custom", "--lock", "custom/board.lock")
        self.cli("--write", *args)
        self.cli("--check", *args)
        self.cli("--check", "--lock", "custom/board.lock", status=2)


if __name__ == "__main__":
    unittest.main()
