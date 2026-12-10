import json
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[2]
CONVERTER = ROOT / "scripts" / "convert_joint_spectrum_csv.py"


class JointSpectrumCsvConverterTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.directory = Path(self.temp.name)
        self.manifest_path = self.directory / "manifest.json"
        self.output_path = self.directory / "joint.json"
        self.datasets = []
        for index in range(2):
            csv_name = f"sample-{index}.csv"
            (self.directory / csv_name).write_text(
                "bin_low,bin_high,count\n14,16,3\n16,17,0\n",
                encoding="utf-8",
            )
            self.datasets.append({
                "id": f"sample-{index}",
                "sampleId": f"independent-sample-{index}",
                "source": "Test fixture only",
                "version": "fixture-1",
                "provenance": "USER INPUT",
                "modelBasis": "Unit test; not experimental",
                "metadata": {},
                "massUnit": "MeV/c^2",
                "countsKind": "unweighted-integer",
                "model": {
                    "peakResolution": 0.4,
                    "referenceOpeningAngleDegrees": 140,
                    "expectedSignal": 3,
                    "expectedBackground": 6,
                    "backgroundSlope": 0,
                    "relativeUncertainty": [0, 0, 0, 0, 0],
                },
                "csvFile": csv_name,
            })
        self.write_manifest()

    def write_manifest(self):
        self.manifest_path.write_text(json.dumps({
            "formatVersion": "1.0",
            "independence": {
                "disjointSamples": True,
                "independentSystematics": True,
                "basis": "Unit-test declarations only; not verified data.",
            },
            "datasets": self.datasets,
        }), encoding="utf-8")

    def run_converter(self, *args):
        return subprocess.run(
            [sys.executable, str(CONVERTER), str(self.manifest_path), str(self.output_path), *args],
            capture_output=True,
            text=True,
            check=False,
        )

    def test_converts_csv_counts_and_preserves_manifest_without_csv_extension(self):
        result = self.run_converter()
        self.assertEqual(result.returncode, 0, result.stderr)
        document = json.loads(self.output_path.read_text(encoding="utf-8"))
        self.assertEqual(document["formatVersion"], "1.0")
        self.assertTrue(document["independence"]["disjointSamples"])
        self.assertEqual(document["datasets"][0]["binEdges"], [14.0, 16.0, 17.0])
        self.assertEqual(document["datasets"][0]["counts"], [3, 0])
        self.assertEqual(document["datasets"][0]["model"], self.datasets[0]["model"])
        self.assertNotIn("csvFile", document["datasets"][0])

    def test_rejects_weighted_counts_and_does_not_create_output(self):
        (self.directory / "sample-0.csv").write_text(
            "bin_low,bin_high,count\n14,16,3.5\n", encoding="utf-8"
        )
        result = self.run_converter()
        self.assertEqual(result.returncode, 2)
        self.assertIn("unweighted nonnegative integer", result.stderr)
        self.assertFalse(self.output_path.exists())

    def test_rejects_gapped_bins(self):
        (self.directory / "sample-0.csv").write_text(
            "bin_low,bin_high,count\n14,16,3\n16.1,17,1\n", encoding="utf-8"
        )
        result = self.run_converter()
        self.assertEqual(result.returncode, 2)
        self.assertIn("contiguous and ordered", result.stderr)

    def test_refuses_to_replace_output_without_force(self):
        self.output_path.write_text("keep", encoding="utf-8")
        result = self.run_converter()
        self.assertEqual(result.returncode, 2)
        self.assertEqual(self.output_path.read_text(encoding="utf-8"), "keep")
        self.assertEqual(self.run_converter("--force").returncode, 0)

    def test_refuses_to_overwrite_source_csv(self):
        source_csv = self.directory / "sample-0.csv"
        result = subprocess.run(
            [sys.executable, str(CONVERTER), str(self.manifest_path), str(source_csv), "--force"],
            capture_output=True,
            text=True,
            check=False,
        )
        self.assertEqual(result.returncode, 2)
        self.assertIn("must not overwrite", result.stderr)
        self.assertIn("bin_low,bin_high,count", source_csv.read_text(encoding="utf-8"))

    def test_rejects_duplicate_manifest_keys(self):
        self.manifest_path.write_text(
            '{"formatVersion":"1.0","formatVersion":"1.1","independence":{},"datasets":[]}',
            encoding="utf-8",
        )
        result = self.run_converter()
        self.assertEqual(result.returncode, 2)
        self.assertIn("Duplicate JSON key: formatVersion", result.stderr)


if __name__ == "__main__":
    unittest.main()
