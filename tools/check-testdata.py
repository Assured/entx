#!/usr/bin/env python3
"""Run entx on the reference corpus and write a Markdown report with CSV logs."""

import argparse
import csv
import hashlib
import io
import json
import math
import subprocess
from pathlib import Path


# CSV column numbers apply to the type 1 statistics record.
STATISTICS = {
    "entropy": (2, {
        "entropy_01_constant.bin": 0, "entropy_02_two_values.bin": 1,
        "entropy_03_uniform_histogram.bin": 8,
    }),
    "chi-square": (3, {
        "chi_square_01_exact_uniform.bin": 0, "chi_square_02_near_expected.bin": 256,
        "chi_square_03_biased.bin": 512,
    }),
    "arithmetic mean": (4, {"mean_01_balanced.bin": 127.5, "mean_02_high.bin": 191.5}),
    "Monte Carlo pi": (5, {
        "monte_carlo_pi_01_inside.bin": 4, "monte_carlo_pi_02_outside.bin": 0,
        "monte_carlo_pi_03_mixed.bin": 2,
    }),
    "serial correlation": (6, {
        "serial_correlation_01_negative.bin": -1, "serial_correlation_02_zero.bin": 0,
    }),
}
COMPRESSORS = {"zlib", "bzip2 (BWT)", "compression"}


def verify_file(path, entry):
    if path.stat().st_size != entry["size_bytes"]:
        raise ValueError("input size differs from the manifest")
    digest = hashlib.sha256()
    with path.open("rb") as source:
        for chunk in iter(lambda: source.read(65536), b""):
            digest.update(chunk)
    if digest.hexdigest() != entry["sha256"]:
        raise ValueError("SHA-256 differs from the manifest")


def evaluate(entry, stdout, stderr):
    file = entry["file"]
    canonical = entry.get("same_bytes_as", file)
    measure = entry["primary_measure"]
    size = entry["size_bytes"]
    rows = list(csv.reader(io.StringIO(stdout)))
    stats = next(row for row in rows if row[0] == "1")
    if int(stats[1]) != size:
        raise ValueError("entx reported an unexpected byte count")

    if measure in STATISTICS:
        column, values = STATISTICS[measure]
        if file == "serial_correlation_03_positive.bin":
            expected = 1 - 4 / size
        else:
            expected = values[file] if file in values else values[canonical]
        value = float(stats[column])
        return math.isclose(value, expected, rel_tol=0, abs_tol=0.00000051), stats[column]

    if measure in COMPRESSORS:
        sizes = [f"{row[1]}: {row[4]} bytes ({row[6]}%)"
                 for row in rows if row[0] == "5" and row[2] == "measured"]
        if len(sizes) != 2:
            raise ValueError("missing measured compression results")
        return None, "; ".join(sizes)

    if measure == "bit balance":
        bits = [row for row in rows if row[0] == "7"]
        if len(bits) != 8:
            raise ValueError("missing bit balance results")
        counts = [int(row[3]) for row in bits]
        passed = counts[7] == 0 if canonical == "bit_balance_01_fixed_high_bit.bin" else (
            all(count == size // 2 for count in counts))
        return passed, ", ".join(f"b{row[1]}={row[4]}%" for row in bits)

    if measure == "byte runs":
        runs = [row[1:] for row in rows if row[0] == "11"]
        if canonical == "runs_01_lengths_and_counts.bin":
            expected = [["100", "1", "255", "0"], ["42", "4", "NA", "NA"]]
        elif canonical == "runs_02_cross_buffer.bin":
            expected = [["100", "1", "255", "8190"], ["1", "8190", "NA", "NA"]]
        else:
            expected = [[str(length), "1", str(65 + (length - 1) % 2),
                         str(length * (length - 1) // 2)] for length in range(13, 8, -1)]
        return runs == expected, ", ".join(f"{row[0]} bytes × {row[1]}" for row in runs)

    if measure == "input handling":
        warning = "Input too short:" in stderr
        passed = warning == (size < 6) and (stats[5] == "NA") == (size < 6)
        if size == 0:
            passed = passed and stats[2:] == ["NA"] * 5
        observed = f"Read {size} bytes; Monte Carlo pi: {stats[5]}"
        return passed, observed + ("; short-input diagnostic" if warning else "")

    raise ValueError(f"unknown primary measure: {measure}")


def run_case(program, directory, report_dir, output, entry):
    name = entry["file"]
    if Path(name).name != name or not name.endswith(".bin"):
        raise ValueError(f"invalid input filename: {name}")
    path = directory / name
    csv_name = f"{path.stem}.csv"
    stderr_name = f"{path.stem}.stderr.txt"
    (output / csv_name).write_text("", encoding="utf-8")
    (output / stderr_name).write_text("", encoding="utf-8")
    try:
        verify_file(path, entry)
        options = ["--zlib", "--bzip2"] if entry["primary_measure"] in COMPRESSORS else []
        process = subprocess.run([program, "-t", *options, str(path)],
                                 capture_output=True, text=True, encoding="utf-8")
        (output / csv_name).write_text(process.stdout, encoding="utf-8")
        (output / stderr_name).write_text(process.stderr, encoding="utf-8")
        if process.returncode:
            raise ValueError(f"entx exited with status {process.returncode}")
        passed, observed = evaluate(entry, process.stdout, process.stderr)
        outcome = "Measured" if passed is None else "PASS" if passed else "FAIL"
    except (OSError, ValueError, KeyError, IndexError, StopIteration) as error:
        outcome, observed = "FAIL", str(error)

    log_dir = output.relative_to(report_dir).as_posix()
    links = f"[CSV]({log_dir}/{csv_name}) · [stderr]({log_dir}/{stderr_name})"
    cells = (f"`{name}`", str(entry["size_bytes"]), entry["primary_measure"],
             entry["expected"], observed, outcome, links)
    row = "| " + " | ".join(cell.replace("|", r"\|").replace("\n", " ") for cell in cells) + " |"
    return outcome, row


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("program", type=Path)
    parser.add_argument("testdata", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()

    manifest = json.loads((args.testdata / "manifest.json").read_text(encoding="utf-8"))
    log_dir = args.output / "results"
    log_dir.mkdir(parents=True, exist_ok=True)
    program = str(args.program.resolve())
    results = [run_case(program, args.testdata, args.output, log_dir, entry)
               for entry in manifest["files"]]
    outcomes = [outcome for outcome, _ in results]
    summary = (f"{len(results)} cases: {outcomes.count('PASS')} passed, "
               f"{outcomes.count('Measured')} measured, {outcomes.count('FAIL')} failed.")
    report = args.output / "report.md"
    lines = [
        "# entx reference data report", "", summary, "",
        "Each input is checked against its manifest SHA-256 before running entx.",
        "Compression results are measurements without a fixed pass threshold.", "",
        "| File | Bytes | Measure | Expected | Observed | Result | Output |",
        "| --- | ---: | --- | --- | --- | --- | --- |",
        *(row for _, row in results),
    ]
    report.write_text("\n".join(lines) + "\n", encoding="utf-8")
    print(summary)
    print(f"Report: {report}")
    return int("FAIL" in outcomes)


if __name__ == "__main__":
    raise SystemExit(main())
