#!/usr/bin/env python3
"""Package per-bin CSV counts into the documented joint-spectrum JSON format."""

import argparse
import csv
import json
import math
import os
import re
import sys
import tempfile
from decimal import Decimal, InvalidOperation
from pathlib import Path


MAX_FILE_BYTES = 2 * 1024 * 1024
MAX_BINS = 1000
MAX_COUNT = 2**53
ROOT_KEYS = {"formatVersion", "independence", "datasets"}
INDEPENDENCE_KEYS = {"disjointSamples", "independentSystematics", "basis"}
DATASET_KEYS = {
    "id", "sampleId", "source", "version", "provenance", "modelBasis",
    "metadata", "massUnit", "countsKind", "model", "csvFile",
}
CSV_HEADERS = ["bin_low", "bin_high", "count"]


def reject_constant(value):
    raise ValueError(f"Invalid JSON numeric constant: {value}")


def reject_duplicate_keys(pairs):
    result = {}
    for key, value in pairs:
        if key in result:
            raise ValueError(f"Duplicate JSON key: {key}")
        result[key] = value
    return result


def read_counts(csv_path):
    if csv_path.stat().st_size > MAX_FILE_BYTES:
        raise ValueError(f"{csv_path}: CSV file exceeds 2 MiB.")

    edges = []
    counts = []
    previous_high = None
    with csv_path.open("r", encoding="utf-8-sig", newline="") as stream:
        reader = csv.reader(stream)
        try:
            headers = next(reader)
        except StopIteration:
            raise ValueError(f"{csv_path}: CSV is empty.") from None
        if headers != CSV_HEADERS:
            raise ValueError(f"{csv_path}: expected exactly these CSV columns: {', '.join(CSV_HEADERS)}.")

        for line_number, row in enumerate(reader, start=2):
            if not row or all(not cell.strip() for cell in row):
                continue
            if len(row) != 3:
                raise ValueError(f"{csv_path}:{line_number}: expected exactly 3 columns.")
            if len(counts) >= MAX_BINS:
                raise ValueError(f"{csv_path}: maximum supported bin count is {MAX_BINS}.")

            try:
                low = Decimal(row[0].strip())
                high = Decimal(row[1].strip())
            except InvalidOperation as error:
                raise ValueError(f"{csv_path}:{line_number}: bin edges must be finite decimal numbers.") from error
            if not low.is_finite() or not high.is_finite() or high <= low:
                raise ValueError(f"{csv_path}:{line_number}: bin edges must be finite and increasing.")
            if previous_high is not None and low != previous_high:
                raise ValueError(f"{csv_path}:{line_number}: bins must be contiguous and ordered.")
            try:
                low_float, high_float = float(low), float(high)
            except (OverflowError, ValueError) as error:
                raise ValueError(f"{csv_path}:{line_number}: bin edges are outside the supported numeric range.") from error
            if not math.isfinite(low_float) or not math.isfinite(high_float):
                raise ValueError(f"{csv_path}:{line_number}: bin edges are outside the supported numeric range.")
            if high_float <= low_float:
                raise ValueError(f"{csv_path}:{line_number}: adjacent edges collapse at supported precision.")

            count_text = row[2].strip()
            if not re.fullmatch(r"[0-9]+", count_text):
                raise ValueError(
                    f"{csv_path}:{line_number}: count must be an unweighted nonnegative integer, not a weighted or fitted yield."
                )
            count = int(count_text)
            if count >= MAX_COUNT:
                raise ValueError(f"{csv_path}:{line_number}: count must be below 2^53.")

            if not edges:
                edges.append(low_float)
            edges.append(high_float)
            counts.append(count)
            previous_high = high

    if not counts:
        raise ValueError(f"{csv_path}: provide at least one binned count.")
    return edges, counts


def convert(manifest_path):
    if manifest_path.stat().st_size > MAX_FILE_BYTES:
        raise ValueError(f"{manifest_path}: manifest exceeds 2 MiB.")
    with manifest_path.open("r", encoding="utf-8-sig") as stream:
        manifest = json.load(
            stream,
            parse_constant=reject_constant,
            object_pairs_hook=reject_duplicate_keys,
        )

    if not isinstance(manifest, dict) or set(manifest) != ROOT_KEYS:
        raise ValueError("Manifest must contain exactly formatVersion, independence and datasets.")
    if manifest["formatVersion"] not in ("1.0", "1.1"):
        raise ValueError("formatVersion must be 1.0 or 1.1.")
    independence = manifest["independence"]
    if not isinstance(independence, dict) or set(independence) != INDEPENDENCE_KEYS:
        raise ValueError("independence must contain exactly disjointSamples, independentSystematics and basis.")
    if type(independence["disjointSamples"]) is not bool or type(independence["independentSystematics"]) is not bool:
        raise ValueError("Independence declarations must be true or false booleans; the converter does not infer them.")
    if not isinstance(independence["basis"], str) or not independence["basis"].strip():
        raise ValueError("independence.basis must explain the declared sample/systematic relationship.")

    datasets = manifest["datasets"]
    if not isinstance(datasets, list) or not 2 <= len(datasets) <= 8:
        raise ValueError("Provide 2 to 8 datasets, as required by the joint-spectrum workflow.")

    converted = []
    csv_paths = []
    for index, dataset in enumerate(datasets, start=1):
        if not isinstance(dataset, dict) or set(dataset) != DATASET_KEYS:
            raise ValueError(
                f"Dataset {index} must contain the documented dataset fields, model, and csvFile; "
                "omit only binEdges and counts, which come from CSV."
            )
        if dataset["massUnit"] != "MeV/c^2" or dataset["countsKind"] != "unweighted-integer":
            raise ValueError(f"Dataset {index}: massUnit and countsKind must match the joint-spectrum format.")
        csv_name = dataset["csvFile"]
        if not isinstance(csv_name, str) or not csv_name.strip():
            raise ValueError(f"Dataset {index}: csvFile must be a nonblank path.")
        csv_path = Path(csv_name)
        if not csv_path.is_absolute():
            csv_path = manifest_path.parent / csv_path
        csv_path = csv_path.resolve()
        if not csv_path.is_file():
            raise ValueError(f"Dataset {index}: CSV file not found: {csv_path}")
        csv_paths.append(csv_path)

        edges, counts = read_counts(csv_path)
        result = {key: value for key, value in dataset.items() if key != "csvFile"}
        result["binEdges"] = edges
        result["counts"] = counts
        converted.append(result)

    output = {"formatVersion": manifest["formatVersion"], "independence": independence, "datasets": converted}
    encoded = (json.dumps(output, ensure_ascii=False, indent=2, allow_nan=False) + "\n").encode("utf-8")
    if len(encoded) > MAX_FILE_BYTES:
        raise ValueError("Converted JSON exceeds the application's 2 MiB input limit.")
    return encoded, csv_paths


def main():
    parser = argparse.ArgumentParser(
        description="Convert per-bin integer-count CSV files plus a documented JSON manifest to joint-spectrum JSON."
    )
    parser.add_argument("manifest", type=Path, help="JSON manifest; paths in csvFile are relative to it")
    parser.add_argument("output", type=Path, help="destination joint-spectrum JSON file")
    parser.add_argument("--force", action="store_true", help="replace an existing output file")
    args = parser.parse_args()

    try:
        manifest_path = args.manifest.resolve(strict=True)
        output_path = args.output.resolve()
        encoded, csv_paths = convert(manifest_path)
        if output_path == manifest_path or output_path in csv_paths:
            raise ValueError("Output must not overwrite the manifest or any source CSV.")
        if output_path.exists() and not args.force:
            raise ValueError(f"Output already exists (use --force to replace it): {output_path}")
        output_path.parent.mkdir(parents=True, exist_ok=True)
        temporary = None
        try:
            with tempfile.NamedTemporaryFile(dir=output_path.parent, delete=False) as stream:
                temporary = Path(stream.name)
                stream.write(encoded)
            os.replace(temporary, output_path)
        finally:
            if temporary is not None and temporary.exists():
                temporary.unlink()
    except (OSError, UnicodeError, json.JSONDecodeError, csv.Error, InvalidOperation, ValueError) as error:
        print(f"ERROR: {error}", file=sys.stderr)
        return 2

    print(f"Converted {len(json.loads(encoded)['datasets'])} datasets to {output_path}")
    print("Counts were copied as unweighted integers; the application must still validate the full scientific model.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
