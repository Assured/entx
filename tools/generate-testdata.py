#!/usr/bin/env python3
"""Generate reproducible raw byte streams and a manifest for randomness tests."""

import argparse
import hashlib
import json
import shutil
from pathlib import Path


MIB = 1024 * 1024
BLOCK = 4096
CHUNK = 65536
REFERENCE_TAG = b"entx-reference-v1"
CLEAR_HIGH_BIT = bytes(value & 0x7F for value in range(256))


def reference(size):
    """Yield the requested prefix of the SHA-256 counter stream."""
    for offset in range(0, size, CHUNK):
        length = min(CHUNK, size - offset)
        first = offset // 32
        blocks = (length + 31) // 32
        sequence = b"".join(
            hashlib.sha256(REFERENCE_TAG + counter.to_bytes(8, "big")).digest()
            for counter in range(first, first + blocks)
        )
        yield sequence[:length]


def repeat(pattern, size):
    """Repeat a pattern up to the requested byte count."""
    batch = pattern * max(1, CHUNK // len(pattern))
    while size:
        length = min(size, len(batch))
        yield batch[:length]
        size -= length


def byte_histogram(counts):
    """Write all copies of each byte in ascending byte order."""
    return b"".join(bytes([value]) * count for value, count in enumerate(counts))


def size_arg(value):
    """Keep scaled inputs aligned to the periods in the corpus."""
    try:
        size = int(value)
    except ValueError as error:
        raise argparse.ArgumentTypeError("expected an integer byte count") from error
    if size < BLOCK or size % BLOCK != 0 or size > (1 << 64) - 1:
        raise argparse.ArgumentTypeError("expected a positive multiple of 4096 bytes within uint64 range")
    return size


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path, help="directory for the files and manifest.json")
    parser.add_argument("--size", type=size_arg, default=MIB,
                        help="byte count for scalable cases, in 4096-byte multiples (default: 1048576)")
    args = parser.parse_args()
    size = args.size
    short = bytes(range(6))
    runs = bytes([0xFF]) * 100 + bytes(42) + b"U" * 42 + bytes(42) + bytes([0xAA]) * 42
    short_inputs = [
        ("input_01_empty.bin", b"", "input handling", "No samples; Input too short diagnostic."),
        ("input_02_short_1.bin", short[:1], "input handling", "One byte; no Monte Carlo estimate."),
        ("input_03_short_5.bin", short[:5], "input handling", "Five bytes; no Monte Carlo estimate."),
        ("input_04_exact_6.bin", short, "input handling", "Six bytes; Monte Carlo estimate available."),
    ]

    # Each entry describes its primary check, construction, data, and expected result.
    cases = [
        (name, measure, f"Hex bytes: {data.hex(' ') or '(empty)'}", (data,), "exact", expected)
        for name, data, measure, expected in short_inputs
    ]
    cases += [
        ("entropy_01_constant.bin", "entropy", "Repeat 00.", repeat(b"\0", size),
         "exact", "Byte entropy is 0 bits per byte."),
        ("entropy_02_two_values.bin", "entropy", "Repeat 00 FF.", repeat(b"\x00\xff", size),
         "exact", "Byte entropy is 1 bit per byte; all bit positions are balanced."),
        ("entropy_03_uniform_histogram.bin", "entropy", "Repeat 00 through FF.",
         repeat(bytes(range(256)), size), "exact",
         "Byte entropy is 8 bits per byte; histogram size ratio is 1; period is 256 bytes."),
        ("chi_square_01_exact_uniform.bin", "chi-square", "Each byte occurs 32 times, in ascending order.",
         (byte_histogram([32] * 256),), "exact", "Chi-square statistic is 0."),
        ("chi_square_02_near_expected.bin", "chi-square",
         "Ascending bytes: 00–3F occur 40 times each, 40–7F 24 times, and 80–FF 32 times.",
         (byte_histogram([40] * 64 + [24] * 64 + [32] * 128),), "exact",
         "Chi-square statistic is 256 with 255 degrees of freedom."),
        ("chi_square_03_biased.bin", "chi-square",
         "Ascending bytes: 00–7F occur 40 times each and 80–FF 24 times.",
         (byte_histogram([40] * 128 + [24] * 128),), "exact",
         "Chi-square statistic is 512 with 255 degrees of freedom."),
        ("mean_01_balanced.bin", "arithmetic mean", "Repeat 7F 80.",
         repeat(b"\x7f\x80", size), "exact", "Byte mean is 127.5."),
        ("mean_02_high.bin", "arithmetic mean", "Repeat 80 FF.",
         repeat(b"\x80\xff", size), "exact", "Byte mean is 191.5."),
        ("serial_correlation_02_zero.bin", "serial correlation", "Repeat 00 00 FF FF.",
         repeat(b"\x00\x00\xff\xff", size), "exact",
         "Circular lag-one byte correlation is 0."),
        ("serial_correlation_03_positive.bin", "serial correlation", "First half 00, second half FF.",
         (chunk for value in (b"\x00", b"\xff") for chunk in repeat(value, size // 2)), "exact",
         f"Circular lag-one byte correlation is 1 - 4/{size}."),
        ("bit_balance_01_fixed_high_bit.bin", "bit balance", "Clear bit 7 of the reference stream.",
         (chunk.translate(CLEAR_HIGH_BIT) for chunk in reference(size)), "exact",
         "Bit 7 has zero ones; bits 0–6 match the reference stream."),
        ("runs_01_lengths_and_counts.bin", "byte runs",
         "FF × 100, then 00, 55, 00 and AA, each repeated 42 times.", (runs,), "exact",
         "Length 100 occurs once (FF at offset 0). Length 42 occurs four times."),
        ("runs_02_cross_buffer.bin", "byte runs", "Repeat 41 42 4095 times, then FF × 100.",
         (b"AB" * 4095 + bytes([0xFF]) * 100,), "exact",
         "The longest run is 100 FF bytes at offset 8190 and crosses offset 8192."),
        ("runs_03_report_limit.bin", "byte runs", "Alternate 41 and 42 in runs of lengths 1 through 13.",
         (b"".join(bytes([0x41 + (length - 1) % 2]) * length for length in range(1, 14)),),
         "exact", "The default reports lengths 13 through 9, each once; --runs 10 reports 13 through 4."),
        ("zlib_01_repeated_4k_block.bin", "zlib", "Repeat the first 4096 reference bytes.",
         repeat(next(reference(BLOCK)), size), "tendency",
         "zlib should shrink this substantially despite high byte-histogram entropy."),
        ("bwt_01_repeated_64k_block.bin", "bzip2 (BWT)", "Repeat the first 65536 reference bytes eight times.",
         repeat(next(reference(CHUNK)), 8 * CHUNK), "tendency",
         "Compare bzip2 and zlib; the repeated block is beyond the DEFLATE match window."),
        ("compression_01_reference.bin", "compression", "Raw SHA-256 counter stream.", reference(size),
         "tendency", "Little or no size reduction; output may grow due to overhead."),
        ("monte_carlo_pi_01_inside.bin", "Monte Carlo pi", "Six 00 bytes.", (bytes(6),),
         "exact", "One point inside the circle; estimate 4."),
        ("monte_carlo_pi_02_outside.bin", "Monte Carlo pi", "Six FF bytes.", (bytes([0xFF]) * 6,),
         "exact", "One point outside the circle; estimate 0."),
        ("monte_carlo_pi_03_mixed.bin", "Monte Carlo pi", "Six 00 bytes, then six FF bytes.",
         (bytes(6) + bytes([0xFF]) * 6,), "exact", "One point inside and one outside; estimate 2."),
    ]

    # Keep the original generic names as ordinary files with the same bytes.
    aliases = [
        ("empty.bin", "input_01_empty.bin", None, None),
        ("short-1.bin", "input_02_short_1.bin", None, None),
        ("short-5.bin", "input_03_short_5.bin", None, None),
        ("short-6.bin", "input_04_exact_6.bin", None, None),
        ("zeros.bin", "entropy_01_constant.bin", None, None),
        ("alternating.bin", "entropy_02_two_values.bin", None, None),
        ("byte-ramp.bin", "entropy_03_uniform_histogram.bin", None, None),
        ("fixed-high-bit.bin", "bit_balance_01_fixed_high_bit.bin", None, None),
        ("repeated-block.bin", "zlib_01_repeated_4k_block.bin", None, None),
        ("reference.bin", "compression_01_reference.bin", None, None),
        ("run-counts.bin", "runs_01_lengths_and_counts.bin", None, None),
        ("run-crossing.bin", "runs_02_cross_buffer.bin", None, None),
        ("serial_correlation_01_negative.bin", "entropy_02_two_values.bin",
         "serial correlation", "Circular lag-one byte correlation is -1."),
        ("bit_balance_02_balanced.bin", "entropy_02_two_values.bin",
         "bit balance", "Every bit position has exactly 50% ones and z-score 0."),
    ]

    names = [name for name, *_ in cases] + [name for name, *_ in aliases] + ["manifest.json"]
    try:
        args.directory.mkdir(parents=True, exist_ok=True)
        for name in names:
            path = args.directory / name
            if path.exists() or path.is_symlink():
                parser.error(f"output already exists: {path}")

        files = {}
        for name, measure, recipe, chunks, kind, expected in cases:
            digest = hashlib.sha256()
            count = 0
            with (args.directory / name).open("xb") as output:
                for chunk in chunks:
                    output.write(chunk)
                    digest.update(chunk)
                    count += len(chunk)
            files[name] = {
                "file": name, "primary_measure": measure, "construction": recipe,
                "size_bytes": count, "sha256": digest.hexdigest(),
                "expectation_kind": kind, "expected": expected,
            }

        for name, source, measure, expected in aliases:
            with (args.directory / source).open("rb") as original:
                with (args.directory / name).open("xb") as output:
                    shutil.copyfileobj(original, output)
            files[name] = dict(files[source], file=name, same_bytes_as=source)
            if measure is not None:
                files[name].update(primary_measure=measure, expectation_kind="exact",
                                   expected=expected)

        manifest = {
            "format_version": 1,
            "scalable_size_bytes": size,
            "reference_stream": "SHA-256 of ASCII entx-reference-v1 followed by an 8-byte "
                                "big-endian counter starting at zero; concatenate and truncate.",
            "files": [files[name] for name in sorted(files)],
        }
        with (args.directory / "manifest.json").open("x", encoding="utf-8") as output:
            json.dump(manifest, output, ensure_ascii=False, indent=2)
            output.write("\n")
    except OSError as error:
        parser.exit(1, f"{parser.prog}: {error}\n")

    print(f"Generated {len(files)} binary test files and {args.directory / 'manifest.json'}.")


if __name__ == "__main__":
    main()
